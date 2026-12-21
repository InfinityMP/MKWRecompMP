// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
//! MKW on the shared NPLN engine: MKWMP's identity ([`PRODUCT`]) and the game's rules ([`WorldRules`]).

pub mod records;
pub mod referee;
pub mod vr;

use std::collections::HashMap;
use std::sync::Arc;

use lobby::value::{Document, Fields, Value};
use lobby::wire::{self, Msg};
use lobby::{msgs, GameRules, GroupWrite, SessionRules};

use referee::Referee;

/// MKWMP's names. They are on the wire and on disk since its first release, so they never change: seat tickets start
/// with `mkw1.`, user ids come from `mkwmp-user/<gamertag>`, the server reads `MKWMP_*` and keeps its files in
/// `mkwmp-data`. Only the directory knows the game by another id (`game`), since 2026-12.
pub const PRODUCT: product::Product =
    product::Product { name: "MKWRecompMP", id: "mkwmp", game: "mkwrecompmp", ticket_prefix: "mkw1", env_prefix: "MKWMP", version: env!("CARGO_PKG_VERSION") };

/// The tenant the game signs in to.
pub const TENANT: &str = "tenants/t-e96531c6-lp1";

/// Players in a full lobby.
const PLAYERS: usize = 24;

/// Game versions the lobby keeps apart. 1.0.0 and 1.8.0: Pia's header version byte differs (0x0F vs 0x10) and each
/// drops the other's packets. 1.8.0 and 1.9.0 share Pia's bytes but not the game's: kept apart too, as the game's own
/// matchmaking does (its `batching_key` starts with the rom id).
pub const GAME_100: &str = "1.0.0";
pub const GAME_180: &str = "1.8.0";
pub const GAME_190: &str = "1.9.0";
/// The rom ids ("cv<N>", the Player's `rom_id`) seen live, and their versions.
const ROMS: &[(&str, &str)] = &[("cv1", GAME_100), ("cv13", GAME_180), ("cv14", GAME_190)];
/// Every rom id that is no rom id.
const UNKNOWN_ROM: &str = "unknown-rom";

const PLAYER_STATIC: &str = "docs/PlayerStatic/";

/// The version of a rom id. One with no row in [`ROMS`] is a version of its own: a newer game meets only its own.
fn rom_key(rom: &str) -> &'static str {
    if let Some((_, game)) = ROMS.iter().find(|(r, _)| *r == rom) {
        return game;
    }
    // A dot is refused: "1.8.0" as a rom id must not name the version.
    if rom.contains('.') {
        return UNKNOWN_ROM;
    }
    msgs::build_key(rom).unwrap_or(UNKNOWN_ROM)
}

/// Whether a version has 1.8.0's protocol additions (GameSession size fields, the extra rating keys, user session
/// counts in results): every version but 1.0.0.
pub fn npln_147(game: Option<&str>) -> bool {
    game.is_some_and(|g| g != GAME_100)
}

/// Is `name` the PlayerStatic of this member (by its number, or by its user id)? `None`: no PlayerStatic.
fn own_player_static(name: &str, writer: &str, ussid: u32) -> Option<bool> {
    let id = name.strip_prefix(PLAYER_STATIC)?;
    Some(id == writer || id.parse::<u32>().is_ok_and(|n| n == ussid))
}

/// Is `name` this member's own referee request or report (`@@RefereeRequest/<n>/...`, `@@RefereeReport/<id>/User/<n>`)?
/// `None`: neither. A finish order is only ever reported by the seat it is named after.
fn own_referee_doc(name: &str, ussid: u32) -> Option<bool> {
    let n = if let Some(rest) = name.strip_prefix(referee::REQUEST) {
        rest.split('/').next()?
    } else {
        let rest = name.strip_prefix(referee::REPORT)?;
        match rest.split('/').collect::<Vec<_>>()[..] {
            [_, "User", n] => n,
            _ => return Some(false),
        }
    };
    Some(n.parse::<u32>().is_ok_and(|n| n == ussid))
}

/// MKW's rules, with every player's VR and the time trials' records and ghosts.
#[derive(Debug)]
pub struct WorldRules {
    vr: Arc<vr::Store>,
    records: Arc<records::Records>,
}

impl Default for WorldRules {
    /// Ratings and records kept only while the server runs.
    fn default() -> Self {
        Self::new(vr::Store::memory())
    }
}

impl WorldRules {
    pub fn new(vr: vr::Store) -> Self {
        Self::with_records(vr, records::Records::memory())
    }

    pub fn with_records(vr: vr::Store, records: records::Records) -> Self {
        Self { vr: Arc::new(vr), records: Arc::new(records) }
    }

    /// Where the ratings are.
    pub fn ratings(&self) -> &vr::Store {
        &self.vr
    }

    /// The time trials' records and ghosts (the ghost port serves their bytes).
    pub fn records(&self) -> Arc<records::Records> {
        self.records.clone()
    }

    /// A member's write of its own `PlayerStatic/<n>` in a lobby of `mode`, made to carry the server's VR: every game
    /// fills its player's rating (node `+0x8e0`) from `rating_point_raw_value` there, and a game writes its own local
    /// one, which can be far from `vr.db` (2026-12: games at VR ~10000 as shown, raw ~2333, kept from the days every
    /// result said 3000 raw; the server at 7500 as shown for a new player). The raw value becomes the writer's rating
    /// in the lobby's scope and the coefficient 1.0, as in its profile. Only fields the write carries are changed, and
    /// nobody else's PlayerStatic.
    pub fn server_rating(&self, mode: &str, name: &str, writer: &str, ussid: u32, fields: &mut Fields) {
        if own_player_static(name, writer, ussid) != Some(true) {
            return;
        }
        let rating = self.vr.get(writer, rating_scope(mode)).rating;
        for (key, value) in [(RATING_RAW, rating), (RATING_COEFFICIENT, vr::COEFFICIENT)] {
            if let Some(old) = fields.get(key) {
                let new = same_kind(old, value);
                fields.set(key, new);
            }
        }
    }
}

/// `value` as a number of the kind `old` is: the game writes its floats as Value kind 4 (fixed32, kept as raw bytes
/// here), and gets them back that way; any other kind becomes a double.
fn same_kind(old: &Value, value: f64) -> Value {
    match old {
        Value::Raw(raw) if raw.len() == 5 && raw[0] == FLOAT_TAG => float(value),
        _ => Value::Double(value),
    }
}

/// `value` as the game writes a float: Value kind 4 (fixed32).
fn float(value: f64) -> Value {
    let mut bytes = vec![FLOAT_TAG];
    bytes.extend_from_slice(&(value as f32).to_le_bytes());
    Value::Raw(bytes)
}

/// Value field 4, wire type 5 (fixed32): a float.
const FLOAT_TAG: u8 = (4 << 3) | 5;

const RATING_RAW: &str = "rating_point_raw_value";
const RATING_COEFFICIENT: &str = "rating_point_coefficient";

/// The rating scope a lobby of `mode` shows: its own for battle and knockout lobbies, races' for everything else
/// (rooms too).
fn rating_scope(mode: &str) -> &'static str {
    match mode {
        "Battle24" => "battle",
        "Survival24" => "survival",
        _ => "normal",
    }
}

impl GameRules for WorldRules {
    fn default_tenant(&self) -> &str {
        TENANT
    }

    /// Keyed by `rom_id` ("cv<N>"). Without one, 1.8.0's `npln_user_id` still says 1.8.0.
    fn build_of(&self, player: &[u8]) -> Option<&'static str> {
        let attrs = msgs::player_attributes(player)?;
        match attrs.get("rom_id").and_then(Value::as_str) {
            Some(rom) => Some(rom_key(rom)),
            None => attrs.contains("npln_user_id").then_some(GAME_180),
        }
    }

    /// The configs 1.8.0 added (mode 7): their capacity and referee rules are not known yet.
    fn supports_mode(&self, mode: &str) -> bool {
        !mode.starts_with("Clutch")
    }

    fn default_room_mode(&self) -> &str {
        "Private24"
    }

    /// `survival` is a Knockout Tour.
    fn lobby_kind(&self, mode: &str) -> &'static str {
        match mode {
            "Normal24" => "race",
            "Battle24" => "battle",
            "Survival24" => "survival",
            _ => "match",
        }
    }

    /// Every mode of the game holds 24.
    fn capacity(&self, _mode: &str) -> Option<usize> {
        Some(PLAYERS)
    }

    /// Always: players meet in one lobby until it is full, and no server setting changes that.
    fn fills_lobbies(&self, _mode: &str) -> bool {
        true
    }

    /// 15 s after a race's verdict, in every mode (rooms too): a member who appears during the vote or the loading of
    /// the next race can raise `0x8b738f76` / `0x11173fe5` on the others. 15 s is well inside the ~127 s from a verdict
    /// to the next race and the 30 s vote timer; later searches wait in the same lobby until the next race starts, and
    /// join it then (during a race a newcomer is seated at once: the game tells it a race is on). A server's
    /// `rejoin_window_secs` wins.
    fn rejoin_window_secs(&self, _mode: &str) -> Option<f64> {
        Some(15.0)
    }

    /// Diagnostics, off unless `MKWMP_TRACE_ROOM_DOCS=1`: every document written in a room (`Private24`) logged whole
    /// ("document (traced)"), to learn why a room never reaches its second race.
    fn traces_documents(&self, mode: &str) -> bool {
        mode == self.default_room_mode() && std::env::var("MKWMP_TRACE_ROOM_DOCS").is_ok_and(|v| v == "1")
    }

    /// CANCELLED, as every released lobby answers. The game probably takes the engine's own answer (the ticket as cancelled,
    /// and OK) too, but was never seen to.
    fn cancelled_search_status(&self) -> Option<u32> {
        Some(lobby::code::CANCELLED)
    }

    /// The creator's own attributes (`rom_id`, `course_id`, `user_name`) plus the integer `rule` = 3 (a group lobby
    /// with the course vote). The game never writes `rule`; without it a joiner reads rule 0, a public race lobby, and
    /// stalls on its way in. Attributes = `{1: entry{1 key, 2 Value}}`.
    fn room_attributes(&self, _mode: &str, mut attributes: Vec<u8>) -> Vec<u8> {
        let has = wire::repeated_bytes(&attributes, 1)
            .is_ok_and(|es| es.iter().any(|e| wire::str_field(e, 1).ok().flatten().as_deref() == Some("rule")));
        if !has {
            let entry = Msg::new().bytes(1, "rule").msg(2, &Value::Int(3).encode());
            attributes.extend(Msg::new().msg(1, &entry).into_bytes());
        }
        attributes
    }

    /// 1.8.0 fails its per-frame seat check when the size is missing; 1.0.0 never read it and still gets none.
    fn sized_assignment(&self, build: Option<&str>) -> bool {
        npln_147(build)
    }

    /// A room's matches (the game creates every room as `Private24`) never change anyone's VR.
    fn session(&self, lobby: &str, mode: &str, build: Option<&'static str>) -> Box<dyn SessionRules> {
        let mut referee = Referee::new(lobby);
        referee.session_count = npln_147(build);
        referee.rated = mode != self.default_room_mode();
        referee.store = Some(self.vr.clone());
        let mut s = WorldSession::new(referee);
        s.trace = self.traces_documents(mode);
        Box::new(s)
    }

    /// `PlayerStatic/<n>` carries the name others see: only the member it is named after may write it, so nobody puts a
    /// name or a station id on another seat.
    ///
    /// The referee's requests and reports likewise: each seat writes only its own (VR comes from the reports' majority).
    ///
    /// Every write names its writer and member number: that is how the referee learns which user a result's ussid is.
    fn may_write(&self, name: &str, writer: &str, ussid: u32) -> bool {
        self.vr.note_member(ussid, writer);
        // The referee's results are the server's; a member's mesh entry (`__pus/<uid>`) is that member's alone
        // (2026-12-14: one member deleted others' entries and published a forged final result).
        if name.starts_with(referee::RESULT) {
            eprintln!("referee: {writer} (ussid {ussid}) wrote a result {name}: refused");
            return false;
        }
        if let Some(owner) = name.strip_prefix("docs/__pgn/").and_then(|r| r.split_once("/__pus/")).map(|(_, id)| id.split('/').next().unwrap_or(id)) {
            if !lobby::users::same_user(owner, writer) {
                eprintln!("lobby: {writer} (ussid {ussid}) wrote another member's {name}: refused");
                return false;
            }
        }
        let own = own_player_static(name, writer, ussid).or_else(|| own_referee_doc(name, ussid)).unwrap_or(true);
        if !own && name.starts_with("docs/@@Referee") {
            eprintln!("referee: {writer} (ussid {ussid}) wrote another seat's {name}: refused");
        }
        own
    }

    fn name_field(&self, name: &str, writer: &str, ussid: u32) -> Option<&'static str> {
        own_player_static(name, writer, ussid)?.then_some("name")
    }

    /// A member's own PlayerStatic carries the server's VR ([`WorldRules::server_rating`]). A memory lookup: this
    /// runs under the lobby's lock.
    fn rewrite_fields(&self, mode: &str, name: &str, writer: &str, ussid: u32, fields: &mut Fields) {
        self.server_rating(mode, name, writer, ussid, fields);
    }

    /// The `Companion` document: `companion_state` 3 = follower of `leader_user_id`; 0 (none), 1 and 2 (leader) end a
    /// follower's bond.
    fn group_write(&self, name: &str, fields: &Fields) -> Option<GroupWrite> {
        if !name.contains("Companion") {
            return None;
        }
        match fields.get("companion_state").and_then(Value::as_int)? {
            3 => fields.get("leader_user_id").and_then(Value::as_str).filter(|l| !l.is_empty()).map(|l| GroupWrite::Follow(l.to_owned())),
            _ => Some(GroupWrite::Leave),
        }
    }

    /// A rating profile (`@@drppr_ga_scopes/<scope>/@@drppr_ga_users/<user>/@@drppr_ga_profiles/Data`, the player's own or
    /// another's): that user's VR in that scope; any other name, a new player's. 1.8.0 also reads the other fields
    /// unguarded, and a missing RatingCoefficient would read 0.0.
    ///
    /// The game reads its profiles on the way into the online menu, before anything says its version (no ticket yet,
    /// and none at all after a server restart): an unknown version gets every field. Only a known 1.0.0 gets `Rating`
    /// alone, as it always did (its reader looks keys up by name and asks for no other).
    /// The time trials: records (leaderboard `TimeAttack`) and ghosts (Ugcstore documents and their links). Everything
    /// else of these services stays the lobby's.
    fn call(&self, path: &str, user: &str, name: Option<&str>, body: &[u8], now: f64) -> Option<Result<Vec<u8>, (u32, String)>> {
        self.records.call(path, user, name, body, now)
    }

    ///
    /// Since 2026-12-21 `Rating` and `RatingCoefficient` go as floats (Value kind 4), as the game writes its own and as
    /// the PlayerStatic rewrite answers (which the game takes): the online menu shows VR 3000 whatever was sent as a
    /// double, as if it read 0. 1.0.0 keeps its double. Each read is logged without the user: its scope, whether the
    /// user has a rating here, what was sent.
    fn stored_document(&self, name: &str, build: Option<&str>) -> Fields {
        let profile = vr::profile_of(name);
        let r = profile.map(|(scope, user)| self.vr.get(user, scope)).unwrap_or_default();
        let old = build == Some(GAME_100);
        let number = |v: f64| if old { Value::Double(v) } else { float(v) };
        let mut fields = Fields::new().with("Rating", number(r.rating));
        if !old {
            fields = fields
                .with("RaceCount", Value::Int(r.races))
                .with("RatingDisplay", Value::Int(vr::display(r.rating)))
                .with("RatingCoefficient", number(vr::COEFFICIENT))
                .with("DriverId", Value::Int(0))
                .with("StickerId", Value::Int(0));
        }
        eprintln!(
            "vr: profile read scope={} row={} rating={:.3} build={} fields={}",
            profile.map_or("none", |(scope, _)| scope),
            profile.is_some_and(|(scope, user)| self.vr.has(user, scope)),
            r.rating,
            build.unwrap_or("unknown"),
            fields.0.len()
        );
        fields
    }
}

/// One lobby's referee as the engine's session rules.
#[derive(Debug)]
struct WorldSession {
    referee: Referee,
    /// Each result document's fields as last published.
    sent: HashMap<String, Fields>,
    /// Log each published result whole (`MKWMP_TRACE_ROOM_DOCS=1`, rooms only).
    trace: bool,
}

impl WorldSession {
    fn new(referee: Referee) -> Self {
        Self { referee, sent: HashMap::new(), trace: false }
    }

    /// Only the results whose content changed. Every report used to republish its result to every member, about p²
    /// updates each in a full race (a 22-player race: ~380 per member within seconds); the games stalled after the
    /// race and all dropped a minute later (2026-12-15). Most reports change nothing.
    fn changed(&mut self, verdicts: impl IntoIterator<Item = referee::Verdict>) -> Vec<Document> {
        if self.sent.len() >= 512 {
            self.sent.clear();
        }
        verdicts
            .into_iter()
            .filter_map(|v| {
                if self.sent.get(&v.doc.name) == Some(&v.doc.fields) {
                    return None;
                }
                self.sent.insert(v.doc.name.clone(), v.doc.fields.clone());
                if self.trace {
                    let shown: Vec<String> = v.doc.fields.0.iter().map(|(k, f)| format!("{k}={:.160}", format!("{f:?}"))).collect();
                    eprintln!("referee: result published (traced) {} final={} {}", v.doc.name, v.final_, shown.join(" "));
                }
                Some(v.doc)
            })
            .collect()
    }
}

impl SessionRules for WorldSession {
    fn on_write(&mut self, name: &str, fields: &Fields, members: &[u32], now: f64) -> Vec<Document> {
        let v = self.referee.on_write(name, fields, members, now as u64, now);
        self.changed(v)
    }
    fn on_leave(&mut self, ussid: u32, now: f64) -> Vec<Document> {
        let v = self.referee.retire(ussid, now as u64, now);
        self.changed(v)
    }
    fn tick(&mut self, now: f64) -> Vec<Document> {
        let v = self.referee.tick(now as u64, now);
        self.changed(v)
    }
    fn in_event(&self) -> bool {
        self.referee.in_event()
    }
    fn course(&self) -> Option<u32> {
        self.referee.course()
    }
    fn keeps(&self, name: &str) -> bool {
        name.starts_with("docs/@@Referee")
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_names_players_and_servers_depend_on() {
        assert_eq!((PRODUCT.id, PRODUCT.ticket_prefix, PRODUCT.env_prefix), ("mkwmp", "mkw1", "MKWMP"));
        assert_eq!(PRODUCT.game, "mkwrecompmp");
        product::install(PRODUCT);
        // uuid5(URL, "mkwmp-user/" + lowercase name): what the mod computes too (native/probe/src/uuid5.h).
        let want = uuid::Uuid::new_v5(&uuid::Uuid::NAMESPACE_URL, b"mkwmp-user/alex").to_string();
        assert_eq!(lobby::users::ticket_user_id("Alex"), want);
        assert_eq!(WorldRules::default().user_id(TENANT, &want), want, "whole, as always");
        assert_eq!(lobby::users::second_local_token(), "eyJhbGciOiJub25lIn0.eyJzdWIiOiJta3dtcC1sb2NhbC0yIiwiaXNzIjoibWt3bXAifQ.");
    }

    #[test]
    fn a_lobby_is_listed_by_our_word_for_its_mode() {
        let kinds = ["Normal24", "Battle24", "Survival24", "Other24"].map(|m| WorldRules::default().lobby_kind(m));
        assert_eq!(kinds, ["race", "battle", "survival", "match"]);
    }

    /// A 22-player race: every device reports each finish it sees (cumulative lists), 484 reports. Only the ones that
    /// change the result reach the members, and the final result still does.
    #[test]
    fn only_a_changed_result_reaches_the_members() {
        let p = 22i64;
        let mut s = WorldSession::new(Referee::new("lobby-a"));
        let members: Vec<u32> = (1..=p as u32).collect();
        let map = (0..p).fold(Fields::new(), |f, i| f.with(&i.to_string(), Value::Int(i + 1)));
        let request = Fields::new()
            .with("users", Value::List((1..=p).map(Value::Int).collect()))
            .with("ussid_map", Value::Map(map))
            .with("mode", Value::str("battle"))
            .with("option", Value::Map(Fields::new().with("total_player_count", Value::Int(p))));
        let opened = s.on_write("docs/@@RefereeRequest/1/Request/k", &request, &members, 0.0);
        assert_eq!(opened.len(), 1);
        let id = opened[0].name.rsplit('/').next().unwrap().to_owned();
        let (mut published, mut last) = (0, None);
        for seen in 1..=p {
            for u in 1..=p {
                let report = Fields::new().with("result", Value::List((0..seen).map(Value::Int).collect()));
                let out = s.on_write(&format!("{}{id}/User/{u}", referee::REPORT), &report, &members, seen as f64);
                published += out.len();
                last = out.into_iter().last().or(last);
            }
        }
        assert!(published <= p as usize + 1, "{published} publishes for {} reports", p * p);
        let last = last.unwrap();
        assert_eq!(last.fields.get("status").and_then(Value::as_int), Some(1), "the final result is published");
        assert_eq!(last.fields.get("result").map(|v| v.int_list().len()), Some(24), "every slot of the game's 24");
        assert!(s.tick(1000.0).is_empty(), "nothing more once final");
    }

    #[test]
    fn versions_from_attributes() {
        let p = |attrs: Fields| Msg::new().bytes(1, "u").msg(2, &attrs.encode()).into_bytes();
        let of = |attrs: &Fields| WorldRules::default().build_of(&p(attrs.clone()));
        let v100 = Fields::new().with("rom_id", Value::str("cv1")).with("batching_key", Value::str("cv1_world0")).with("course_id", Value::Int(3));
        assert_eq!(of(&v100), Some(GAME_100));
        let v180 = v100.with("rom_id", Value::str("cv13")).with("npln_user_id", Value::str("abc")).with("clutch_id", Value::str(""));
        assert_eq!(of(&v180), Some(GAME_180));
        assert_eq!(of(&v180.clone().with("rom_id", Value::str("cv14"))), Some(GAME_190));
        // A rom id with no row is a version of its own: never 1.8.0's, the same key every time.
        assert_eq!(of(&v180.clone().with("rom_id", Value::str("cv99"))), Some("cv99"));
        for bad in ["bad id!", "1.8.0", ""] {
            assert_eq!(of(&v180.clone().with("rom_id", Value::str(bad))), Some(UNKNOWN_ROM), "{bad:?}");
        }
        assert!(npln_147(Some("cv99")) && npln_147(Some(GAME_180)) && !npln_147(Some(GAME_100)) && !npln_147(None));
        // No rom id: npln_user_id still says 1.8.0.
        let mut no_rom = v180;
        no_rom.remove("rom_id");
        assert_eq!(of(&no_rom), Some(GAME_180));
        assert_eq!(WorldRules::default().build_of(&Msg::new().bytes(1, "u").into_bytes()), None);
        assert_eq!(WorldRules::default().build_of(b""), None);
    }

    /// Released mods (1.9.x) keep a ticket in 520 bytes and cut a longer one without a word.
    #[test]
    fn the_longest_ticket_fits_released_mods() {
        product::install(PRODUCT);
        let key = ticket::Issuer::new("infinity-k99", ed25519_dalek::SigningKey::from_bytes(&[7; 32]));
        let ticket = key.sign(ticket::Claims {
            v: 1,
            iss: "S".repeat(64),
            kid: String::new(),
            sid: "0123456789abcdef0123456789abcdef".into(),
            name: "Player_One-16chr".into(),
            iat: 1_800_000_000,
            exp: 1_800_043_200,
        });
        assert!(ticket.starts_with("mkw1.") && ticket.len() <= 512, "{} bytes", ticket.len());
    }

    /// A game's own PlayerStatic carries the server's VR, whatever its game kept locally.
    #[test]
    fn a_player_static_carries_the_server_s_rating() {
        let rules = WorldRules::default();
        rules.ratings().set("ua", "normal", vr::Rating { rating: 1520.0, races: 3, updated: 1 });
        rules.ratings().set("ua", "battle", vr::Rating { rating: 1480.0, races: 1, updated: 1 });
        let float = |v: f32| Value::Raw([&[FLOAT_TAG][..], &v.to_le_bytes()].concat());
        let local = Fields::new().with(RATING_COEFFICIENT, float(0.8)).with(RATING_RAW, float(3333.0));
        let write = |mode: &str, name: &str, writer: &str, ussid: u32| {
            let mut f = local.clone();
            rules.server_rating(mode, name, writer, ussid, &mut f);
            f
        };
        // its own document, by number or by user id: the lobby's scope, as the float kind the game wrote
        let want = |r: f32| Fields::new().with(RATING_COEFFICIENT, float(1.0)).with(RATING_RAW, float(r));
        assert_eq!(write("Normal24", "docs/PlayerStatic/7", "ua", 7), want(1520.0));
        assert_eq!(write("Private24", "docs/PlayerStatic/ua", "ua", 7), want(1520.0));
        assert_eq!(write("Battle24", "docs/PlayerStatic/7", "ua", 7), want(1480.0));
        // no row yet: a new player's
        assert_eq!(write("Survival24", "docs/PlayerStatic/7", "ua", 7), want(vr::START as f32));
        // another's document, or another document, stays as written
        assert_eq!(write("Normal24", "docs/PlayerStatic/8", "ua", 7), local);
        assert_eq!(write("Normal24", "docs/Companion/7", "ua", 7), local);
        // a write without the rating (name, vehicle...) gets none; a double stays a double
        let mut name = Fields::new().with("name", Value::str("A"));
        rules.server_rating("Normal24", "docs/PlayerStatic/7", "ua", 7, &mut name);
        assert_eq!(name, Fields::new().with("name", Value::str("A")));
        let mut double = Fields::new().with(RATING_RAW, Value::Double(3333.0));
        rules.server_rating("Normal24", "docs/PlayerStatic/7", "ua", 7, &mut double);
        assert_eq!(double.get(RATING_RAW), Some(&Value::Double(1520.0)));
    }

    #[test]
    fn modes_and_rating_documents() {
        assert!(!WorldRules::default().supports_mode("Clutch24") && !WorldRules::default().supports_mode("ClutchSurvival24") && WorldRules::default().supports_mode("Normal24"));
        let doc = |g| WorldRules::default().stored_document("n", g);
        assert_eq!(doc(Some(GAME_100)), Fields::new().with("Rating", Value::Double(1500.0)));
        // An unknown version (the menu's first read, before any ticket) gets every field, as 1.8.0 and 1.9.0 do.
        assert_eq!(doc(None), doc(Some(GAME_190)));
        assert_eq!(doc(None), doc(Some(GAME_180)));
        assert_eq!(
            doc(None),
            Fields::new()
                .with("Rating", float(1500.0))
                .with("RaceCount", Value::Int(0))
                .with("RatingDisplay", Value::Int(4500))
                .with("RatingCoefficient", float(1.0))
                .with("DriverId", Value::Int(0))
                .with("StickerId", Value::Int(0))
        );
    }

    #[test]
    fn each_profile_is_its_user_s_own() {
        let rules = WorldRules::default();
        let (a, b) = ("a1b2c3d4-0000-5000-8000-00000000000a", "a1b2c3d4-0000-5000-8000-00000000000b");
        let name = |scope: &str, uid: &str| format!("@@drppr_ga_scopes/{scope}/@@drppr_ga_users/{uid}/@@drppr_ga_profiles/Data");
        rules.ratings().set(a, "normal", vr::Rating { rating: 1612.4, races: 3, updated: 1 });
        rules.ratings().set(b, "survival", vr::Rating { rating: 990.0, races: 9, updated: 1 });
        let get = |n: &str, f: &str| rules.stored_document(n, None).get(f).cloned();
        assert_eq!(get(&name("normal", a), "Rating"), Some(float(1612.4)));
        assert_eq!(get(&name("normal", a), "RatingDisplay"), Some(Value::Int(4837)));
        assert_eq!(get(&name("normal", a), "RaceCount"), Some(Value::Int(3)));
        // the same user's other scopes, and another user's profile (the lobby's rating list), are their own
        assert_eq!(get(&name("battle", a), "Rating"), Some(float(1500.0)));
        assert_eq!(get(&name("normal", b), "Rating"), Some(float(1500.0)));
        assert_eq!(get(&name("survival", b), "RaceCount"), Some(Value::Int(9)));
        assert_eq!(rules.stored_document(&name("normal", a), Some(GAME_100)), Fields::new().with("Rating", Value::Double(1612.4)));
    }

    /// Two players race (index 0 = ussid 1 first) in a lobby of `mode`: the final ratings.
    fn race_in(rules: &WorldRules, mode: &str) -> Fields {
        let mut s = rules.session("lobby", mode, Some(GAME_190));
        let request = Fields::new()
            .with("ussid_map", Value::Map(Fields::new().with("0", Value::Int(1)).with("1", Value::Int(2))))
            .with("mode", Value::str("normal"))
            .with("rating_enabled", Value::Bool(true))
            .with("option", Value::Map(Fields::new().with("total_player_count", Value::Int(2))));
        for (u, user) in [(1, "ua"), (2, "ub")] {
            assert!(rules.may_write(&format!("docs/@@RefereeRequest/{u}/Request/k"), user, u));
            assert!(rules.may_write(&format!("docs/@@RefereeReport/x/User/{u}"), user, u));
        }
        // nobody writes another seat's request or report
        assert!(!rules.may_write("docs/@@RefereeRequest/2/Request/k", "ua", 1));
        assert!(!rules.may_write("docs/@@RefereeReport/x/User/2", "ua", 1));
        assert!(!rules.may_write("docs/@@RefereeReport/x/Other/1", "ua", 1));
        assert!(rules.may_write("docs/@@RefereeResultCache/x", "ua", 1), "other names: as before");
        let id = s.on_write("docs/@@RefereeRequest/1/Request/k", &request, &[1, 2], 0.0)[0].name.rsplit('/').next().unwrap().to_owned();
        let order = Fields::new().with("result", Value::List(vec![Value::Int(0), Value::Int(1)]));
        s.on_write(&format!("docs/@@RefereeReport/{id}/User/1"), &order, &[1, 2], 1.0);
        let done = s.on_write(&format!("docs/@@RefereeReport/{id}/User/2"), &order, &[1, 2], 2.0);
        assert_eq!(done[0].fields.get("status"), Some(&Value::Int(1)));
        done[0].fields.get("ratings").and_then(Value::entries).unwrap().clone()
    }

    #[test]
    fn public_races_rate_and_rooms_do_not() {
        let rules = WorldRules::default();
        let room = race_in(&rules, "Private24");
        assert_eq!((room.get("1"), room.get("2")), (Some(&Value::Double(1500.0)), Some(&Value::Double(1500.0))));
        assert_eq!(rules.ratings().get("ua", "normal"), vr::Rating::default());
        let public = race_in(&rules, "Normal24");
        assert_eq!((public.get("1"), public.get("2")), (Some(&Value::Double(1516.0)), Some(&Value::Double(1484.0))));
        assert_eq!(rules.ratings().get("ua", "normal").races, 1);
        // a room after that shows the players their ratings, unchanged
        let room = race_in(&rules, "Private24");
        assert_eq!(room.get("1"), Some(&Value::Double(1516.0)));
        assert_eq!(rules.ratings().get("ua", "normal").races, 1);
    }

    #[test]
    fn writes_tell_which_user_a_member_number_is() {
        let rules = WorldRules::default();
        assert!(rules.may_write("docs/@@RefereeRequest/7/Request/k", "uid-7", 7));
        assert_eq!(rules.ratings().user_of(7).as_deref(), Some("uid-7"));
        assert_eq!(rules.ratings().user_of(8), None);
    }

    #[test]
    fn a_player_static_is_its_own_member_s() {
        for (name, own) in [("docs/PlayerStatic/7", true), ("docs/PlayerStatic/uid", true), ("docs/PlayerStatic/8", false)] {
            assert_eq!(WorldRules::default().may_write(name, "uid", 7), own, "{name}");
            assert_eq!(WorldRules::default().name_field(name, "uid", 7), own.then_some("name"), "{name}");
        }
        assert!(WorldRules::default().may_write("docs/Companion/7", "uid", 8));
        assert_eq!(WorldRules::default().name_field("docs/Companion/7", "uid", 7), None);
    }

    #[test]
    fn a_room_gets_the_group_rule_once() {
        let once = WorldRules::default().room_attributes("Private24", Fields::new().with("rom_id", Value::str("cv13")).encode().into_bytes());
        assert_eq!(Fields::decode(&once).unwrap().get("rule"), Some(&Value::Int(3)));
        assert_eq!(WorldRules::default().room_attributes("Private24", once.clone()), once);
    }
}
