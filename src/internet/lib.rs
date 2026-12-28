//! Motherland internet play. All public traffic uses authenticated Iroh
//! endpoints. ENet remains the only simulation transport and stays on loopback.
//! The endpoint key, join capability and relay state live for one host session.
mod ticket;
mod wire;

use iroh::{
    Endpoint, EndpointAddr, EndpointId, RelayMode,
    endpoint::{Connection, QuicTransportConfig, presets},
};
use std::{
    collections::HashMap,
    net::{Ipv4Addr, SocketAddr},
    panic::{AssertUnwindSafe, catch_unwind},
    sync::{
        Arc, Mutex, MutexGuard,
        atomic::{AtomicUsize, Ordering},
    },
    time::{Duration, Instant},
};
use subtle::ConstantTimeEq;
use ticket::{Key, LENGTH, Secret, Ticket};
use tokio::{
    net::UdpSocket,
    sync::{Semaphore, oneshot},
    time::{sleep, timeout},
};

const ALPN: &[u8] = b"motherland/play/1";
const PREPARING: u32 = 1;
const READY: u32 = 2;
const RECOVERING: u32 = 3;
const NO_RELAY: u32 = 10;
const NO_HOST: u32 = 11;
const INVALID: u32 = 12;
const UNAVAILABLE: u32 = 13;
const LOST: u32 = 14;
const FULL: u32 = 15;
const LOCAL: Ipv4Addr = Ipv4Addr::LOCALHOST;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Info {
    phase: u32,
    port: u32,
    direct: u32,
    relayed: u32,
    drops: u32,
    received: u32,
    invite: [u8; LENGTH],
    key: Key,
}
impl Default for Info {
    fn default() -> Self {
        Self {
            phase: PREPARING,
            port: 0,
            direct: 0,
            relayed: 0,
            drops: 0,
            received: 0,
            invite: [0; LENGTH],
            key: [0; 8],
        }
    }
}
#[derive(Default)]
struct State {
    info: Mutex<Info>,
    reset: AtomicUsize,
}
impl State {
    fn lock(&self) -> MutexGuard<'_, Info> {
        self.info.lock().unwrap_or_else(|p| p.into_inner())
    }
    fn failed(&self, phase: u32) {
        let mut info = self.lock();
        info.phase = phase;
        info.invite.fill(0);
    }
}
type Shared = Arc<State>;
pub struct Handle {
    state: Shared,
    cancel: oneshot::Sender<()>,
    worker: std::thread::JoinHandle<()>,
}
enum Role {
    Host(u16, Key),
    Guest(Ticket, u16),
}

fn direct(conn: &Connection) -> bool {
    conn.paths().iter().any(|p| p.is_selected() && p.is_ip())
}

// A fixed-size lane per guest. Only an admitted, live connection is in this
// table. Retain a disconnected guest's socket briefly to mask a redial.
struct Lane {
    socket: Arc<UdpSocket>,
    current: Option<Connection>,
    generation: u64,
    used: Instant,
}
type Lanes = Arc<Mutex<HashMap<EndpointId, Lane>>>;
fn release_lane(lanes: &Lanes, id: EndpointId, generation: u64) {
    let mut lanes = lanes.lock().unwrap();
    if let Some(lane) = lanes.get_mut(&id) {
        if generation == lane.generation {
            lane.current = None;
            lane.used = Instant::now();
        }
    }
}

async fn bridge(
    conn: &Connection,
    socket: &UdpSocket,
    shared: &Shared,
    host: bool,
    pin: &mut Option<SocketAddr>,
    local_generation: &mut usize,
) {
    let mut seq = 0;
    let mut assembly = wire::Assembly::default();
    let mut buf = [0u8; wire::MAX_GAME + 1];
    let mut window = Instant::now();
    let mut got = 0u32;
    let mut clock = tokio::time::interval(Duration::from_millis(350));
    clock.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Skip);
    loop {
        tokio::select! {
            _=clock.tick(), if !host=>{
                let d=direct(conn);
                let mut v=shared.lock();
                v.direct=d as u32; v.relayed=(!d) as u32;
            }
            r=socket.recv_from(&mut buf)=>{
                let (n,src)=match r {
                    Ok(p)=>p,
                    Err(e) if matches!(e.kind(),std::io::ErrorKind::ConnectionReset|std::io::ErrorKind::ConnectionRefused)=>continue,
                    Err(_)=>break
                };
                if n==0 || n>wire::MAX_GAME || src.ip()!=LOCAL {continue;}
                if !host {
                    let new=shared.reset.load(Ordering::Acquire);
                    if new!=*local_generation { *local_generation=new; *pin=None; }
                    if *pin.get_or_insert(src)!=src { continue; }
                }
                if !wire::send(conn,&mut seq,&buf[..n]) {
                    let mut v=shared.lock(); v.drops=v.drops.saturating_add(1);
                }
            }
            r=conn.read_datagram()=>{
                let Ok(p)=r else {break};
                let now=Instant::now();
                if now.duration_since(window)>=Duration::from_secs(1) {got=0;window=now;}
                got+=1;
                if got>640 {conn.close(3u32.into(),b"rate");break;}
                let Some(packet)=assembly.ingest(p,now) else {continue};
                let Some(to)=*pin else {continue};
                let r=if host {socket.send(&packet).await} else {socket.send_to(&packet,to).await};
                let mut v=shared.lock();
                if r.is_ok(){ v.received=v.received.saturating_add(1); }
                else { v.drops=v.drops.saturating_add(1); }
            }
        }
    }
}

async fn admit(
    conn: &Connection,
    secret: &Secret,
    port: u16,
    lanes: &Lanes,
) -> Option<(Arc<UdpSocket>, u64)> {
    let (mut tx, mut rx) = conn.accept_bi().await.ok()?;
    let check = rx.read_to_end(16).await.ok()?;
    if !bool::from(secret.as_slice().ct_eq(&check)) {
        return None;
    }
    // No packets reach the game before the per-lobby capability is proved.
    let id = conn.remote_id();
    let fresh = UdpSocket::bind((LOCAL, 0)).await.ok()?;
    fresh.connect((LOCAL, port)).await.ok()?;
    let selected = {
        let mut table = lanes.lock().unwrap();
        if !table.contains_key(&id) && table.len() >= 6 {
            let victim = table
                .iter()
                .filter(|(_, v)| v.current.is_none())
                .min_by_key(|(_, v)| v.used)
                .map(|(i, _)| *i);
            if let Some(i) = victim {
                table.remove(&i);
            }
        }
        if !table.contains_key(&id) && table.len() >= 6 {
            None
        } else {
            let lane = table.entry(id).or_insert_with(|| Lane {
                socket: Arc::new(fresh),
                current: None,
                generation: 0,
                used: Instant::now(),
            });
            if let Some(old) = lane.current.replace(conn.clone()) {
                old.close(0u32.into(), b"replaced");
            }
            lane.generation += 1;
            Some((lane.socket.clone(), lane.generation))
        }
    };
    // A one-byte acknowledgement is the only reliable application data.
    // It must be queued before a guest issues its first ENet connection.
    if tx.write_all(&[selected.is_some() as u8]).await.is_err() || tx.finish().is_err() {
        if let Some((_, g)) = selected {
            release_lane(lanes, id, g);
        }
        return None;
    }
    selected
}

async fn serve(ep: &Endpoint, shared: &Shared, port: u16, key: Key) -> u32 {
    let mut secret = [0u8; 16];
    if getrandom::fill(&mut secret).is_err() {
        return UNAVAILABLE;
    }
    if timeout(Duration::from_secs(16), ep.online()).await.is_err() {
        return NO_RELAY;
    }
    let lanes: Lanes = Arc::default();
    let permits = Arc::new(Semaphore::new(8));
    let mut clock = tokio::time::interval(Duration::from_millis(300));
    let mut last_online = Instant::now();
    loop {
        tokio::select! {
            _=clock.tick()=>{
                let relay=ticket::index(&ep.addr());
                let mut table=lanes.lock().unwrap();
                table.retain(|_,l|l.current.is_some() || l.used.elapsed()<Duration::from_secs(55));
                let mut v=shared.lock();
                v.direct=0;v.relayed=0;
                for c in table.values().filter_map(|l|l.current.as_ref()) {
                    if direct(c){v.direct+=1;}else{v.relayed+=1;}
                }
                if let Some(idx)=relay {
                    last_online=Instant::now();
                    v.invite=ticket::encode(ep.id(),idx,&secret,&key);
                    v.phase=READY;
                } else {
                    v.phase=RECOVERING;
                    v.invite.fill(0);
                    if last_online.elapsed()>Duration::from_secs(25) && v.direct+v.relayed==0 {return NO_RELAY;}
                }
            }
            incoming=ep.accept()=>{
                let Some(incoming)=incoming else {return LOST};
                let Ok(permit)=permits.clone().try_acquire_owned() else {incoming.refuse(); continue};
                let lanes=lanes.clone();
                let shared=shared.clone();
                tokio::spawn(async move {
                    let Ok(Ok(conn))=timeout(Duration::from_secs(6),incoming).await else {return};
                    let result=timeout(Duration::from_secs(4),admit(&conn,&secret,port,&lanes)).await;
                    drop(permit);
                    let Ok(Some((socket,generation)))=result else {return};
                    let mut pin=Some(SocketAddr::from((LOCAL,port)));
                    let mut local_generation=0;
                    bridge(&conn,&socket,&shared,true,&mut pin,&mut local_generation).await;
                    release_lane(&lanes,conn.remote_id(),generation);
                });
            }
        }
    }
}

async fn dial(ep: &Endpoint, t: &Ticket) -> Result<Connection, u32> {
    let addr = EndpointAddr::new(t.id).with_relay_url(t.relay.clone());
    let c = ep.connect(addr, ALPN).await.map_err(|_| NO_HOST)?;
    let (mut tx, mut rx) = c.open_bi().await.map_err(|_| NO_HOST)?;
    tx.write_all(&t.secret).await.map_err(|_| NO_HOST)?;
    tx.finish().map_err(|_| NO_HOST)?;
    let reply = rx.read_to_end(1).await.map_err(|_| INVALID)?;
    match reply.as_slice() {
        [1] => Ok(c),
        [0] => Err(FULL),
        _ => Err(INVALID),
    }
}

async fn guest(ep: &Endpoint, shared: &Shared, t: Ticket, preferred: u16) -> u32 {
    // Bind only a port from our own previous successful connection. The
    // invite never supplies a local port. A busy port permits a fresh seat.
    let socket = match UdpSocket::bind((LOCAL, preferred)).await {
        Ok(s) => s,
        Err(_) if preferred != 0 => match UdpSocket::bind((LOCAL, 0)).await {
            Ok(s) => s,
            Err(_) => return UNAVAILABLE,
        },
        Err(_) => return UNAVAILABLE,
    };
    let Ok(local) = socket.local_addr() else {
        return UNAVAILABLE;
    };
    let mut pin = None;
    let mut generation = 0;
    let mut retry = None;
    loop {
        let wait = if retry.is_some() { 6 } else { 20 };
        let result = timeout(Duration::from_secs(wait), dial(ep, &t))
            .await
            .unwrap_or(Err(NO_HOST));
        let c = match result {
            Ok(c) => c,
            Err(code) => {
                if let Some(start) = retry {
                    if Instant::now().duration_since(start) < Duration::from_secs(33)
                        && code == NO_HOST
                    {
                        sleep(Duration::from_millis(650)).await;
                        continue;
                    }
                }
                return code;
            }
        };
        {
            let mut v = shared.lock();
            v.port = local.port() as u32;
            v.phase = READY;
            v.key = t.key;
        }
        bridge(&c, &socket, shared, false, &mut pin, &mut generation).await;
        shared.lock().phase = RECOVERING;
        retry = Some(Instant::now());
        sleep(Duration::from_millis(250)).await;
    }
}

async fn run(role: Role, shared: Shared, relay_only: bool) -> u32 {
    let cfg = QuicTransportConfig::builder()
        .datagram_send_buffer_size(24 * 1024)
        .datagram_receive_buffer_size(Some(64 * 1024))
        .max_concurrent_bidi_streams(1u32.into())
        .max_concurrent_uni_streams(0u32.into())
        .build();
    // No DNS publication or lookup, port mapping, persistent identity, or
    // arbitrary relay URL from clipboard data. The public pool is for tests.
    let mut builder = Endpoint::builder(presets::Minimal)
        .relay_mode(RelayMode::Default)
        .transport_config(cfg);
    if relay_only {
        builder = builder.clear_ip_transports();
    }
    if matches!(role, Role::Host(_, _)) {
        builder = builder.alpns(vec![ALPN.to_vec()]);
    }
    let Ok(Ok(ep)) = timeout(Duration::from_secs(12), builder.bind()).await else {
        return UNAVAILABLE;
    };
    match role {
        Role::Host(port, key) => serve(&ep, &shared, port, key).await,
        Role::Guest(t, preferred) => guest(&ep, &shared, t, preferred).await,
    }
}
fn start(role: Role, relay_only: bool) -> Option<Handle> {
    let state = Arc::new(State::default());
    let shared = state.clone();
    let (cancel, stopped) = oneshot::channel();
    let worker = std::thread::Builder::new()
        .name("Motherland link".into())
        .spawn(move || {
            let result = catch_unwind(AssertUnwindSafe(|| {
                let Ok(rt) = tokio::runtime::Builder::new_current_thread()
                    .enable_all()
                    .build()
                else {
                    return UNAVAILABLE;
                };
                let code = rt.block_on(async {
                    let session = run(role, shared.clone(), relay_only);
                    tokio::pin!(session);
                    tokio::select! {
                        biased;
                        _=stopped=>{
                            // Give ENet's final departure datagram a chance to leave
                            // before tearing down the QUIC endpoint.
                            if shared.lock().phase==READY {
                                let _=timeout(Duration::from_millis(55),session).await;
                            }
                            0
                        }
                        code=&mut session=>code
                    }
                });
                rt.shutdown_background();
                code
            }))
            .unwrap_or(UNAVAILABLE);
            if result != 0 {
                shared.failed(result);
            }
        })
        .ok()?;
    Some(Handle {
        state,
        cancel,
        worker,
    })
}

// C++ exclusively owns every handle, calls these functions from one thread,
// and never retains pointers into the worker. Failures never unwind into C++.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ml_link_start(
    port: u16,
    ptr: *const u8,
    len: usize,
    force_relay: u8,
    preferred: u16,
) -> *mut Handle {
    catch_unwind(|| {
        if ptr.is_null() || (len != 8 && len != LENGTH) {
            return None;
        }
        let arg = unsafe { std::slice::from_raw_parts(ptr, len) };
        let role = if port != 0 {
            let key = arg.try_into().ok()?;
            if !ticket::valid_key(&key) {
                return None;
            }
            Role::Host(port, key)
        } else {
            Role::Guest(ticket::decode(arg)?, preferred)
        };
        start(role, force_relay != 0).map(|h| Box::into_raw(Box::new(h)))
    })
    .ok()
    .flatten()
    .unwrap_or(std::ptr::null_mut())
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ml_link_poll(h: *const Handle, out: *mut Info) {
    if h.is_null() || out.is_null() {
        return;
    }
    let _ = catch_unwind(AssertUnwindSafe(|| unsafe {
        out.write(*(*h).state.lock())
    }));
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ml_link_repin(h: *const Handle) {
    if h.is_null() {
        return;
    }
    unsafe {
        (&(*h).state).reset.fetch_add(1, Ordering::Release);
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ml_link_stop(h: *mut Handle) {
    if h.is_null() {
        return;
    }
    let _ = catch_unwind(AssertUnwindSafe(|| {
        let handle = unsafe { Box::from_raw(h) };
        let _ = handle.cancel.send(());
        let _ = handle.worker.join();
    }));
}
