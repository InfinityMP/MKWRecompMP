//! The 2026-12-14 attacks, against the lobby configured like production (seat tickets required, real Ed25519 keys,
//! MKW's rules): each must stay closed. Nothing opens a socket.

use std::net::SocketAddr;
use std::sync::Arc;
use std::time::Instant;

use lobby::testkit::*;
use lobby::value::{Fields, Value};
use lobby::wire::{self, Msg};
use lobby::{code, CoreConfig, Out, Policy};

const SEND: &str = "/nn.npln.messaging.v1.Messaging/SendMessage";
const RECV: &str = "/nn.npln.messaging.v1.Messaging/RecvMessage";

struct Prod {
    w: World,
    issuer: ticket::Issuer,
    rules: Arc<mkwmp_rules::WorldRules>,
}

fn prod() -> Prod {
    product::install(mkwmp_rules::PRODUCT);
    let issuer = ticket::Issuer::new("k1", ed25519_dalek::SigningKey::from_bytes(&[9; 32]));
    let cfg = CoreConfig { ticket_keys: vec![format!("k1:{}", issuer.public_key_b64())], require_ticket: true, ban_enforce: false, ..CoreConfig::default() };
    let rules = Arc::new(mkwmp_rules::WorldRules::default());
    Prod { w: World::with_rules(cfg, Policy::default(), rules.clone()), issuer, rules }
}

impl Prod {
    fn ticket(&self, name: &str) -> String {
        let now = self.w.clock.load(std::sync::atomic::Ordering::SeqCst) / 1000;
        self.issuer.sign(ticket::Claims { v: 1, iss: "mkwmp".into(), kid: String::new(), sid: format!("{:032x}", name.len()), name: name.into(), iat: now, exp: now + 43200 })
    }
    fn player_from(&self, name: &str, ip: &str) -> Player {
        sign_in_from(&self.w, &self.ticket(name), Some(ip)).expect("signed in")
    }
    /// A connection of nobody, from `ip`.
    fn stranger(&self, ip: &str) -> u64 {
        let conn = self.w.id();
        self.w.peers.lock().unwrap().insert(conn, format!("{ip}:6000").parse::<SocketAddr>().unwrap());
        conn
    }
}

/// Ana (203.0.113.1) and Bia (203.0.113.2) matched in a public lobby, Gamesync sessions open.
fn lobby_of_two(p: &Prod) -> (Player, Player, String) {
    let (mut a, mut b) = (p.player_from("Ana", "203.0.113.1"), p.player_from("Bia", "203.0.113.2"));
    search(&p.w, &mut a, "Normal24");
    search(&p.w, &mut b, "Normal24");
    p.w.advance(11.0);
    let (name, members) = assignment(&mut a).expect("assigned");
    assert_eq!(members.len(), 2);
    assignment(&mut b).expect("assigned");
    join_session(&p.w, &mut a);
    join_session(&p.w, &mut b);
    (a, b, name.rsplit('/').next().unwrap().to_owned())
}

/// The lobby's members, as a signed-in player sees them.
fn members(p: &Prod, x: &Player, lobby: &str) -> usize {
    let body = Msg::new().bytes(1, format!("tenants/current/gameSessions/{lobby}")).into_bytes();
    p.w.unary(x.conn, &format!("{GSS}GetGameSession"), Some(&x.token), &body).map_or(0, |gs| wire::repeated_bytes(&gs, 12).unwrap().len())
}

fn ended(out: &[Out], status: u32) -> bool {
    out.iter().any(|o| matches!(o, Out::End { grpc_status, .. } if *grpc_status == status))
}

#[test]
fn a_gamesync_token_needs_a_player_who_signed_in_from_that_address() {
    let p = prod();
    let (a, _b, lobby) = lobby_of_two(&p);
    // The honest game: its own bearer-less Gamesync connection, from its own address, works.
    let gs = p.w.id();
    p.w.peers.lock().unwrap().insert(gs, "203.0.113.1:7000".parse().unwrap());
    assert!(p.w.unary(gs, ISSUE, None, &Msg::new().bytes(1, format!("userSessions/{}", a.uid)).bytes(2, &a.uid).0).is_ok());
    // Anyone else naming Ana: no token, nothing changes.
    let evil = p.stranger("198.51.100.7");
    assert_eq!(p.w.unary(evil, ISSUE, None, &Msg::new().bytes(2, &a.uid).0), Err(code::UNAUTHENTICATED));
    // A made-up id (the blank-name ghost): no token either.
    let ghost = lobby::users::ticket_user_id("nobody-at-all");
    assert_eq!(p.w.unary(evil, ISSUE, None, &Msg::new().bytes(2, &ghost).0), Err(code::UNAUTHENTICATED));
    assert_eq!(members(&p, &a, &lobby), 2);
}

/// Two players behind one address, the second whose sign-in came from another (a carrier NAT): its bearer-less
/// Gamesync call is refused, and nobody is banned for it.
#[test]
fn a_shared_address_bans_nobody() {
    let p = prod();
    let (a, _b, lobby) = lobby_of_two(&p);
    let cid = p.player_from("Cid", "198.51.100.20");
    let from_ana_ip = p.stranger("203.0.113.1");
    assert_eq!(p.w.unary(from_ana_ip, ISSUE, None, &Msg::new().bytes(2, &cid.uid).0), Err(code::UNAUTHENTICATED));
    assert_eq!(members(&p, &a, &lobby), 2, "Ana stays");
    assert!(sign_in_from(&p.w, &p.ticket("Ana"), Some("203.0.113.1")).is_ok());
    assert!(sign_in_from(&p.w, &p.ticket("Cid"), Some("203.0.113.1")).is_ok());
}

#[test]
fn a_gamesync_token_never_becomes_a_sign_in() {
    let p = prod();
    let (a, _b, _lobby) = lobby_of_two(&p);
    let gs = p.w.id();
    p.w.peers.lock().unwrap().insert(gs, "203.0.113.1:7000".parse().unwrap());
    let reply = p.w.unary(gs, ISSUE, None, &Msg::new().bytes(2, &a.uid).0).unwrap();
    let gs_token = wire::str_field(wire::bytes_field(&reply, 1).unwrap().unwrap(), 2).unwrap().unwrap();
    let elsewhere = p.stranger("198.51.100.7");
    assert_eq!(p.w.unary(elsewhere, REFRESH, None, &Msg::new().bytes(1, &gs_token).0), Err(code::UNAUTHENTICATED));
    // Ana's own refresh token still refreshes.
    assert!(p.w.unary(p.w.id(), REFRESH, None, &Msg::new().bytes(1, &a.token).0).is_ok());
}

#[test]
fn a_signed_in_player_who_names_another_is_banned() {
    let p = prod();
    let (a, b, lobby) = lobby_of_two(&p);
    // Bia's game asks for a Gamesync token naming Ana.
    let from_bia = p.stranger("203.0.113.2");
    assert_eq!(p.w.unary(from_bia, ISSUE, Some(&b.token), &Msg::new().bytes(2, &a.uid).0), Err(code::PERMISSION_DENIED));
    assert_eq!(members(&p, &a, &lobby), 1, "Bia was dropped");
    // Banned for good: her ticket signs in no more, nor does anyone from her address.
    assert!(sign_in_from(&p.w, &p.ticket("Bia"), Some("203.0.113.9")).is_err());
    assert!(sign_in_from(&p.w, &p.ticket("Cid"), Some("203.0.113.2")).is_err());
    // Ana plays on.
    assert!(sign_in_from(&p.w, &p.ticket("Ana"), Some("203.0.113.1")).is_ok());
}

#[test]
fn a_session_listen_on_another_player_bans_and_nobody_listens_unsigned() {
    let p = prod();
    let (a, b, lobby) = lobby_of_two(&p);
    // No token: the stream is refused, and the connection is nobody.
    let evil = p.stranger("198.51.100.7");
    let frame = Msg::new().bytes(1, "userSessions/current").msg(3, &listen(1, false, &format!("docs/__us/{}", a.uid)));
    let (_sid, mut rx) = p.w.call(evil, KUS, None, Some(&frame.0), false);
    assert!(ended(&drain(&mut rx), code::UNAUTHENTICATED));
    let ps = Msg::new().bytes(1, "docs/Anything/x").msg(2, &Fields::new().with("k", Value::Int(1)).encode());
    let body = Msg::new().msg(1, &Msg::new().msg(1, &Msg::new().msg(1, &ps))).into_bytes();
    assert_eq!(p.w.unary(evil, WRITE, None, &body), Err(code::UNAUTHENTICATED));
    // Bia, signed in, listens on Ana's session: banned.
    let (_sid, mut rx) = p.w.call(p.w.id(), KUS, Some(&b.token), Some(&frame.0), false);
    assert!(ended(&drain(&mut rx), code::PERMISSION_DENIED));
    assert_eq!(members(&p, &a, &lobby), 1);
}

#[test]
fn nothing_is_answered_to_nobody() {
    let p = prod();
    let (a, _b, lobby) = lobby_of_two(&p);
    let evil = p.stranger("198.51.100.7");
    let session = Msg::new().bytes(2, format!("tenants/current/gameSessions/{lobby}"));
    assert_eq!(p.w.unary(evil, &format!("{GSS}CreateGameSessionShortAlias"), None, &Msg::new().msg(2, &session).0), Err(code::UNAUTHENTICATED));
    let nil = "tenants/current/gameSessionCreationTickets/00000000-0000-0000-0000-000000000000";
    assert_eq!(p.w.unary(evil, &format!("{GSS}CancelGameSessionCreationTicket"), None, &Msg::new().bytes(1, nil).0), Err(code::UNAUTHENTICATED));
    // Nor does a member cancel a matchmade lobby by the nil ticket.
    let _ = p.w.unary(a.conn, &format!("{GSS}CreateGameSessionShortAlias"), Some(&a.token), &Msg::new().msg(2, &session).0);
    let _ = p.w.unary(a.conn, &format!("{GSS}CancelGameSessionCreationTicket"), Some(&a.token), &Msg::new().bytes(1, nil).0);
    assert_eq!(members(&p, &a, &lobby), 2);
}

#[test]
fn a_message_reaches_only_whole_ids_the_sender_may_reach() {
    let p = prod();
    let (a, b, _lobby) = lobby_of_two(&p);
    let c = p.player_from("Cid", "203.0.113.3");
    let (_, mut inbox_a) = p.w.call(a.conn, RECV, Some(&a.token), Some(&[]), true);
    let (_, mut inbox_c) = p.w.call(c.conn, RECV, Some(&c.token), Some(&[]), true);
    drain(&mut inbox_a);
    drain(&mut inbox_c);
    let mut m = Msg::new().bytes(1, "tenants/current/users/whoever");
    for ch in "0123456789abcdef".chars() {
        m = m.bytes(2, format!("tenants/current/users/{ch}"));
    }
    let m = m.msg(3, &Msg::new().bytes(1, "signin")).bytes(4, "req-1");
    // Nobody: dropped. Bia, by prefixes: dropped.
    let _ = p.w.unary(p.stranger("198.51.100.7"), SEND, None, &m.0);
    let _ = p.w.unary(p.w.id(), SEND, Some(&b.token), &m.0);
    assert!(messages(&mut inbox_a).is_empty() && messages(&mut inbox_c).is_empty());
    // Bia to Ana (same lobby) by her whole id: delivered.
    let to_ana = Msg::new().bytes(1, "x").bytes(2, format!("tenants/current/users/{}", a.uid)).msg(3, &Msg::new().bytes(1, "invite")).bytes(4, "req-2");
    let _ = p.w.unary(p.w.id(), SEND, Some(&b.token), &to_ana.0);
    assert_eq!(messages(&mut inbox_a).len(), 1);
}

#[test]
fn a_member_writes_neither_others_mesh_entries_nor_results() {
    let p = prod();
    let (a, b, _lobby) = lobby_of_two(&p);
    let pus_b = format!("docs/__pgn/All/__pus/{}", b.uid);
    write(&p.w, &b, &pus_b, Fields::new().with("p2p", Value::Int(1)), None);
    let del = Msg::new().msg(1, &Msg::new().msg(4, &Msg::new().bytes(1, &pus_b))).into_bytes();
    let _ = p.w.unary(a.gs_conn, WRITE, Some(&a.token), &del);
    assert!(get(&p.w, &b, &pus_b).is_some(), "Bia's mesh entry stays");
    let forged = Fields::new().with("request_id", Value::str("k")).with("status", Value::Int(1));
    write(&p.w, &a, "docs/@@RefereeResult/00000000-0000-0000-0000-000000000001", forged, None);
    assert!(get(&p.w, &b, "docs/@@RefereeResult/00000000-0000-0000-0000-000000000001").is_none());
}

fn own_ussid(p: &Prod, x: &mut Player) -> i64 {
    let frame = Msg::new().bytes(1, "userSessions/current").msg(3, &listen(9, false, &format!("docs/__us/{}", x.uid)));
    ussid_of(&send_frame(&p.w, x, frame))
}

#[test]
fn one_reporter_moves_no_rating_and_a_huge_match_costs_nothing() {
    let p = prod();
    let (mut a, mut b, _lobby) = lobby_of_two(&p);
    let (ua, ub) = (own_ussid(&p, &mut a), own_ussid(&p, &mut b));
    write(&p.w, &b, &format!("docs/PlayerStatic/{ub}"), Fields::new().with("name", Value::str("Bia")), None);
    let before = p.rules.ratings().get(&b.uid, "normal");
    for round in 0..3 {
        let key = format!("fake-{round}");
        let req = Fields::new()
            .with("ussid_map", Value::Map(Fields::new().with("0", Value::Int(ua)).with("1", Value::Int(ub))))
            .with("mode", Value::str("normal"))
            .with("rating_enabled", Value::Bool(true))
            .with("option", Value::Map(Fields::new().with("total_player_count", Value::Int(2))));
        send_frame(&p.w, &mut a, Msg::new().bytes(1, "userSessions/current").msg(3, &listen(20 + round, true, "docs/@@RefereeResult")));
        write(&p.w, &a, &format!("docs/@@RefereeRequest/{ua}/Request/{key}"), req, None);
        let c = changes(&pushes(&mut a));
        let id = c.iter().rev().find(|c| c.2.starts_with("docs/@@RefereeResult/") && c.3.get("request_id") == Some(&Value::str(&key))).expect("opened").2.rsplit('/').next().unwrap().to_owned();
        write(&p.w, &a, &format!("docs/@@RefereeReport/{id}/User/{ua}"), Fields::new().with("result", Value::List(vec![Value::Int(0), Value::Int(1)])), None);
        p.w.advance(11.0);
    }
    assert_eq!(p.rules.ratings().get(&b.uid, "normal").rating, before.rating);

    let n = 400i64;
    let map = (0..n).fold(Fields::new(), |f, i| f.with(&i.to_string(), Value::Int(ua)));
    let req = Fields::new().with("ussid_map", Value::Map(map)).with("mode", Value::str("battle")).with("option", Value::Map(Fields::new().with("total_player_count", Value::Int(n))));
    send_frame(&p.w, &mut a, Msg::new().bytes(1, "userSessions/current").msg(3, &listen(40, true, "docs/@@RefereeResult")));
    write(&p.w, &a, &format!("docs/@@RefereeRequest/{ua}/Request/stall"), req, None);
    let c = changes(&pushes(&mut a));
    let id = c.iter().rev().find(|c| c.3.get("request_id") == Some(&Value::str("stall"))).expect("opened").2.rsplit('/').next().unwrap().to_owned();
    let t = Instant::now();
    write(&p.w, &a, &format!("docs/@@RefereeReport/{id}/User/{ua}"), Fields::new().with("result", Value::List((0..n - 1).rev().map(Value::Int).collect())), None);
    assert!(t.elapsed().as_millis() < 100, "{:?}", t.elapsed());
}
