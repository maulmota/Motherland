//! One bounded, authenticated game route per QUIC connection. ENet already
//! handles retransmission; snapshots must never queue behind reliable data.
use bytes::Bytes;
use iroh::endpoint::Connection;
use std::time::{Duration, Instant};

pub const MAX_GAME: usize = 1400;
pub const PIECE: usize = 1024;
const LIFETIME: Duration = Duration::from_millis(400);

pub fn send(conn: &Connection, number: &mut u32, data: &[u8]) -> bool {
    if data.is_empty() || data.len() > MAX_GAME {
        return false;
    }
    let ceiling = conn.max_datagram_size().unwrap_or(0);
    if ceiling > data.len() {
        let mut packet = Vec::with_capacity(data.len() + 1);
        packet.push(0);
        packet.extend_from_slice(data);
        return conn.send_datagram(Bytes::from(packet)).is_ok();
    }
    if ceiling < PIECE + 5 || data.len() <= PIECE {
        return false;
    }
    // Preserve the exact LAN wire format and snapshot parity. For a path
    // whose MTU shrinks, only the largest ENet packets need a second piece.
    *number = number.wrapping_add(1);
    for (i, piece) in data.chunks(PIECE).enumerate() {
        let mut packet = Vec::with_capacity(piece.len() + 5);
        packet.push(1 + i as u8);
        packet.extend_from_slice(&number.to_le_bytes());
        packet.extend_from_slice(piece);
        if conn.send_datagram(Bytes::from(packet)).is_err() {
            return false;
        }
    }
    true
}

struct Half {
    at: Instant,
    number: u32,
    head: bool,
    bytes: Bytes,
}

#[derive(Default)]
pub struct Assembly {
    // A missing half may occupy one slot for at most a packet window.
    slots: [Option<Half>; 16],
}

impl Assembly {
    pub fn ingest(&mut self, packet: Bytes, now: Instant) -> Option<Bytes> {
        let flag = *packet.first()?;
        if flag == 0 {
            return (2..=MAX_GAME + 1)
                .contains(&packet.len())
                .then(|| packet.slice(1..));
        }
        if (flag != 1 && flag != 2) || packet.len() <= 5 {
            return None;
        }
        let head = flag == 1;
        let number = u32::from_le_bytes(packet[1..5].try_into().ok()?);
        let bytes = packet.slice(5..);
        if (head && bytes.len() != PIECE) || (!head && bytes.len() > MAX_GAME - PIECE) {
            return None;
        }
        let slot = &mut self.slots[number as usize % 16];
        if let Some(part) = slot.take() {
            if part.number == number && part.head != head && now.duration_since(part.at) <= LIFETIME
            {
                let (a, b) = if head {
                    (bytes, part.bytes)
                } else {
                    (part.bytes, bytes)
                };
                let mut v = Vec::with_capacity(a.len() + b.len());
                v.extend_from_slice(&a);
                v.extend_from_slice(&b);
                return Some(v.into());
            }
        }
        *slot = Some(Half {
            at: now,
            number,
            head,
            bytes,
        });
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn packet(flag: u8, n: u32, len: usize) -> Bytes {
        let mut v = vec![flag];
        v.extend_from_slice(&n.to_le_bytes());
        v.resize(len + 5, flag);
        Bytes::from(v)
    }
    #[test]
    fn unordered_split_does_not_stall_other_packets() {
        let now = Instant::now();
        for first in [1, 2] {
            let mut a = Assembly::default();
            let piece = |n| packet(n, u32::MAX, if n == 1 { PIECE } else { MAX_GAME - PIECE });
            assert!(a.ingest(piece(first), now).is_none());
            assert_eq!(a.ingest(Bytes::from_static(&[0, 91]), now).unwrap()[0], 91);
            let out = a.ingest(piece(3 - first), now).unwrap();
            assert_eq!(out.len(), MAX_GAME);
            assert!(out[..PIECE].iter().all(|&b| b == 1));
            assert!(out[PIECE..].iter().all(|&b| b == 2));
        }
    }
    #[test]
    fn stale_duplicate_truncated_and_oversize_are_bounded() {
        let now = Instant::now();
        let mut a = Assembly::default();
        for bad in [
            Bytes::new(),
            Bytes::from_static(&[0]),
            packet(1, 0, PIECE - 1),
            packet(2, 0, MAX_GAME - PIECE + 1),
            packet(3, 0, 8),
            packet(0, 0, MAX_GAME),
        ] {
            assert!(a.ingest(bad, now).is_none());
        }
        for id in [1, 1, 17] {
            assert!(a.ingest(packet(1, id, PIECE), now).is_none());
        }
        assert!(a.ingest(packet(2, 1, 6), now).is_none());
        assert!(
            a.ingest(packet(1, 1, PIECE), now + Duration::from_secs(1))
                .is_none()
        );
    }
}
