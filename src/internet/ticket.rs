use base64::{Engine, engine::general_purpose::URL_SAFE_NO_PAD};
use iroh::{EndpointAddr, EndpointId, RelayUrl, defaults::prod};

pub const LENGTH: usize = 76;
pub type Key = [u8; 8];
pub type Secret = [u8; 16];

// Stable wire indices. Never interpret pasted text as a relay URL, host,
// file name or IP. The only reachable service is this game's ALPN.
const RELAYS: [&str; 4] = [
    prod::NA_EAST_RELAY_HOSTNAME,
    prod::NA_WEST_RELAY_HOSTNAME,
    prod::EU_RELAY_HOSTNAME,
    prod::AP_RELAY_HOSTNAME,
];
fn relay(index: u8) -> Option<RelayUrl> {
    let host = RELAYS.get(index as usize)?;
    format!("https://{host}").parse().ok()
}
pub fn index(addr: &EndpointAddr) -> Option<u8> {
    addr.relay_urls()
        .find_map(|url| (0..4u8).find(|&i| relay(i).as_ref() == Some(url)))
}

pub struct Ticket {
    pub id: EndpointId,
    pub relay: RelayUrl,
    pub secret: Secret,
    pub key: Key,
}
pub fn valid_key(key: &Key) -> bool {
    key.iter()
        .all(|b| b"ABCDEFGHJKLMNPQRSTUVWXYZ23456789".contains(b))
}
pub fn encode(id: EndpointId, idx: u8, secret: &Secret, key: &Key) -> [u8; LENGTH] {
    let mut raw = [0u8; 57];
    raw[..32].copy_from_slice(id.as_bytes());
    raw[32] = idx;
    raw[33..49].copy_from_slice(secret);
    raw[49..].copy_from_slice(key);
    let mut text = [0u8; LENGTH];
    URL_SAFE_NO_PAD
        .encode_slice(raw, &mut text)
        .expect("ML1 fixed length");
    text
}
pub fn decode(text: &[u8]) -> Option<Ticket> {
    if text.len() != LENGTH {
        return None;
    }
    let mut raw = [0u8; 57];
    if URL_SAFE_NO_PAD.decode_slice(text, &mut raw).ok()? != raw.len() {
        return None;
    }
    let id = EndpointId::from_bytes(raw[..32].try_into().ok()?).ok()?;
    let key = raw[49..].try_into().ok()?;
    if !valid_key(&key) {
        return None;
    }
    Some(Ticket {
        id,
        relay: relay(raw[32])?,
        secret: raw[33..49].try_into().ok()?,
        key,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn private_ticket_has_no_arbitrary_destination() {
        let id = iroh::SecretKey::from_bytes(&[7u8; 32]).public();
        let key = *b"ABCD1234";
        assert!(!valid_key(&key));
        let key = *b"ABCD2345";
        for r in 0..4u8 {
            let text = encode(id, r, &[23; 16], &key);
            assert!(decode(&text[..75]).is_none());
            let t = decode(&text).unwrap();
            assert_eq!(t.id, id);
            assert_eq!(
                index(&EndpointAddr::new(id).with_relay_url(t.relay)),
                Some(r)
            );
            assert_eq!(t.secret, [23; 16]);
            assert_eq!(t.key, key);
        }
        assert!(decode(&encode(id, 7, &[23; 16], &key)).is_none());
        assert!(decode(&[b'/'; LENGTH]).is_none());
    }
}
