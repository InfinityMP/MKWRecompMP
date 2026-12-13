//! The match referee (live-verified 2026-11-13).
//!
//! - Every member writes `@@RefereeRequest/<ussid>/Request/<key>` (create) once per match, with
//!   the same `<key>`. The first one opens `@@RefereeResult/<uuid>` {request_id = key,
//!   status 0, result []}; the start waiter (0x02127388) needs exactly that within 36 s.
//! - Members report `@@RefereeReport/<uuid>/User/<ussid>` {result: [player index, ...]} (the
//!   cumulative finish/elimination order they saw), only while the result is at status 0. Each member writes only its
//!   own report and request (`WorldRules::may_write`): nobody reports for another seat.
//! - The order is the reporters' majority, position by position ([`consensus`]): each reporter votes for the first
//!   player of its own list not placed yet, and a reporter whose list is used up does not vote. One device that lies
//!   is outvoted; where no position has a strict majority, the order is disputed and the match changes no VR.
//! - The result stays open, merging the reported order, until the order is complete AND every
//!   player has reported. Then status 1 + `ratings` {"<ussid>": number}. Finalizing on the first
//!   complete report breaks a slower device still a second from its own end (0x9b928162).
//! - A complete order whose remaining reporters are gone is finalized after [`GRACE_SECS`].
//! - A player who leaves the lobby mid-match is retired: no report is expected from them and
//!   their player index is placed after every finisher.
//! - The final `ratings` are every player's raw rating ([`crate::vr`]). A match of a public lobby whose request says
//!   `rating_enabled`, in a rated scope, changes them by its final order (retired players tied last) and keeps them;
//!   any other match (a room's, say) gives everyone the rating they had.

use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet};
use std::sync::Arc;

use uuid::Uuid;

use lobby::value::{Document, Fields, Value};

use crate::vr::{self, Store};

pub const REQUEST: &str = "docs/@@RefereeRequest/";
pub const RESULT: &str = "docs/@@RefereeResult/";
pub const REPORT: &str = "docs/@@RefereeReport/";
/// Seconds a complete result waits for the remaining players' reports.
pub const GRACE_SECS: f64 = 10.0;

#[derive(Debug)]
struct Match {
    key: String,
    /// Players in the match (`option.total_player_count`).
    total: usize,
    /// Finish / elimination order (0-based race-player indices): the reports' [`consensus`].
    order: Vec<i64>,
    /// ussids that reported.
    reporters: HashSet<u32>,
    /// Each reporter's own list (its longest), with the turn of its first report (ties go to the earlier).
    reports: BTreeMap<u32, (usize, Vec<i64>)>,
    /// Some position had no strict majority of the reporters who saw it: no VR changes.
    disputed: bool,
    /// ussids of the match (request `users` / `ussid_map` values, else the lobby's members).
    players: BTreeSet<u32>,
    /// ussid -> race-player index, from the request's `ussid_map`.
    index_of: HashMap<u32, i64>,
    /// ussids that left mid-match.
    retired: BTreeSet<u32>,
    complete_at: Option<f64>,
    final_: bool,
    create_time: u64,
    /// The request's `mode`, when it names a rating scope.
    scope: Option<&'static str>,
    /// The request's `rating_enabled`.
    rating_enabled: bool,
    /// ussid -> raw rating, fixed when the result becomes final.
    ratings: Option<BTreeMap<u32, f64>>,
}

impl Match {
    fn retired_indices(&self) -> Vec<i64> {
        let mut out: Vec<i64> = self.retired.iter().filter_map(|u| self.index_of.get(u).copied()).collect();
        out.sort_unstable();
        out.retain(|i| !self.order.contains(i));
        out
    }

    /// Every player is either in the order or retired (a retired player without a known
    /// index still counts).
    fn complete(&self) -> bool {
        let retired_unplaced = self
            .retired
            .iter()
            .filter(|u| self.index_of.get(u).map_or(true, |i| !self.order.contains(i)))
            .count();
        self.order.len() + retired_unplaced >= self.total
    }

    fn reported_by_all(&self) -> bool {
        self.players.iter().filter(|u| !self.retired.contains(u)).all(|u| self.reporters.contains(u))
            && self.reporters.len() + self.retired.len() >= self.total
    }

    /// Once final: every player's rating, changed by this match when it is `rated` (a public lobby's) and kept in
    /// `store`. Only players whose user and race-player index are known take part; the rest keep theirs.
    fn conclude(&mut self, store: Option<&Store>, rated: bool, now: u64) {
        if !self.final_ || self.ratings.is_some() {
            return;
        }
        let scope = self.scope.unwrap_or(vr::SCOPES[0]);
        let user = |u: u32| store.and_then(|s| s.user_of(u));
        let current = |user: Option<&str>| match (store, user) {
            (Some(s), Some(user)) => s.get(user, scope),
            _ => vr::Rating::default(),
        };
        let mut out: BTreeMap<u32, f64> = self.players.iter().map(|&u| (u, current(user(u).as_deref()).rating)).collect();
        let mut changes = rated && self.rating_enabled && self.scope.is_some_and(|s| vr::RATED_SCOPES.contains(&s));
        if changes && self.disputed {
            eprintln!("referee: match {}: the reports disagree on the finish order, no VR changes ({})", self.key, self.reports_line());
            changes = false;
        }
        if let (true, Some(store)) = (changes, store) {
            let last = self.order.len();
            let field: Vec<(u32, String, vr::Rating, usize)> = self
                .players
                .iter()
                .filter_map(|&u| {
                    let index = self.index_of.get(&u)?;
                    let user = user(u)?;
                    let place = self.order.iter().position(|i| i == index).unwrap_or(last);
                    let old = current(Some(&user));
                    Some((u, user, old, place))
                })
                .collect();
            if field.len() >= 2 {
                let new = vr::elo(&field.iter().map(|(_, _, r, place)| (r.rating, *place)).collect::<Vec<_>>());
                for ((ussid, user, old, _), rating) in field.iter().zip(new) {
                    store.set(user, scope, vr::Rating { rating, races: old.races + 1, updated: now });
                    out.insert(*ussid, rating);
                }
            }
        }
        self.ratings = Some(out);
    }

    /// "ussid:[i,j,...]" per reporter, for the log.
    fn reports_line(&self) -> String {
        self.reports.iter().map(|(u, (_, l))| format!("{u}:{l:?}")).collect::<Vec<_>>().join(" ")
    }

    fn document(&self, name: &str, now: u64, session_count: bool) -> Document {
        let mut order = self.order.clone();
        if self.final_ {
            order.extend(self.retired_indices());
        }
        let mut fields = Fields::new()
            .with("request_id", Value::str(&self.key))
            .with("status", Value::Int(i64::from(self.final_)))
            .with("result", Value::List(order.into_iter().map(Value::Int).collect()));
        if self.final_ {
            let rating = |u: &u32| self.ratings.as_ref().and_then(|r| r.get(u)).copied().unwrap_or(vr::START);
            let ratings = self.players.iter().fold(Fields::new(), |f, u| f.with(&u.to_string(), Value::Double(rating(u))));
            fields.set("ratings", Value::Map(ratings));
        }
        if session_count && self.final_ {
            // 1.8.0's result reader (0x6f972c) reads it unguarded when status != 0.
            fields.set("user_session_count", Value::Int(self.players.len() as i64));
            // Read (when present) since 1.8.0, beside `ratings`: the coefficient every profile carries too.
            let coefficients = self.players.iter().fold(Fields::new(), |f, u| f.with(&u.to_string(), Value::Double(vr::COEFFICIENT)));
            fields.set("coefficients", Value::Map(coefficients));
        }
        Document { name: name.to_owned(), fields, create_time: self.create_time, update_time: now }
    }
}

/// The finish order the reporters agree on, position by position, and whether any position was disputed. At each
/// position every reporter votes for the first player of its own list not placed yet (a list used up abstains); the
/// player with the most votes is placed, ties to the earlier reporter's choice. Disputed: the placed player had no
/// strict majority of that position's votes.
fn consensus(reports: &BTreeMap<u32, (usize, Vec<i64>)>) -> (Vec<i64>, bool) {
    let mut by_turn: Vec<&(usize, Vec<i64>)> = reports.values().collect();
    by_turn.sort_by_key(|(turn, _)| *turn);
    let mut order: Vec<i64> = Vec::new();
    let mut disputed = false;
    loop {
        // (player, votes, the earliest turn that voted for it)
        let mut votes: Vec<(i64, usize, usize)> = Vec::new();
        let mut voters = 0;
        for (turn, list) in &by_turn {
            let Some(&next) = list.iter().find(|i| !order.contains(i)) else { continue };
            voters += 1;
            match votes.iter_mut().find(|v| v.0 == next) {
                Some(v) => v.1 += 1,
                None => votes.push((next, 1, *turn)),
            }
        }
        let Some(&(player, n, _)) = votes.iter().max_by(|a, b| a.1.cmp(&b.1).then(b.2.cmp(&a.2))) else { break };
        disputed |= n * 2 <= voters;
        order.push(player);
    }
    (order, disputed)
}

/// A result document to store and publish.
#[derive(Debug, Clone, PartialEq)]
pub struct Verdict {
    pub doc: Document,
    pub opened: bool,
    pub final_: bool,
}

/// One lobby's referee.
#[derive(Debug)]
pub struct Referee {
    /// Salt for result ids, so two lobbies never share a result document id.
    salt: String,
    /// Final results carry `user_session_count` and `coefficients` (game 1.8.0 lobbies).
    pub session_count: bool,
    /// Matches here change ratings (a public lobby, not a room).
    pub rated: bool,
    /// Where ratings are read and kept (none: everyone at [`vr::START`]).
    pub store: Option<Arc<Store>>,
    matches: HashMap<String, Match>,
    answered: HashSet<String>,
}

impl Referee {
    pub fn new(salt: impl Into<String>) -> Self {
        Self { salt: salt.into(), session_count: false, rated: false, store: None, matches: HashMap::new(), answered: HashSet::new() }
    }

    /// Any result not final yet.
    pub fn in_event(&self) -> bool {
        self.matches.values().any(|m| !m.final_)
    }

    /// A member wrote `name` with `fields`. `members` are the lobby's ussids (fallback for the
    /// player list). Returns the result document to publish, if any.
    pub fn on_write(&mut self, name: &str, fields: &Fields, members: &[u32], now: u64, mono: f64) -> Option<Verdict> {
        if let Some(rest) = name.strip_prefix(REQUEST) {
            return self.open(rest, fields, members, now);
        }
        if let Some(rest) = name.strip_prefix(REPORT) {
            return self.report(rest, fields, now, mono);
        }
        None
    }

    fn open(&mut self, rest: &str, fields: &Fields, members: &[u32], now: u64) -> Option<Verdict> {
        let session_count = self.session_count;
        let parts: Vec<&str> = rest.split('/').collect();
        let [_, "Request", key] = parts[..] else { return None };
        if !self.answered.insert(key.to_owned()) {
            return None;
        }
        let option = fields.get("option").and_then(Value::entries);
        let total = option
            .and_then(|o| o.get("total_player_count"))
            .and_then(Value::as_int)
            .and_then(|n| usize::try_from(n).ok())
            .filter(|&n| n > 0)
            .unwrap_or(members.len().max(2));
        let mut index_of = HashMap::new();
        let mut players: BTreeSet<u32> = fields.get("users").map(Value::int_list).unwrap_or_default()
            .into_iter().filter_map(|u| u32::try_from(u).ok()).collect();
        if let Some(map) = fields.get("ussid_map").and_then(Value::entries) {
            for (index, ussid) in &map.0 {
                if let (Ok(i), Some(u)) = (index.parse::<i64>(), ussid.as_int().and_then(|u| u32::try_from(u).ok())) {
                    index_of.insert(u, i);
                    players.insert(u);
                }
            }
        }
        if players.is_empty() {
            players.extend(members.iter().copied());
        }
        let id = Uuid::new_v5(&Uuid::NAMESPACE_URL, format!("mkwmp-referee/{}/{key}", self.salt).as_bytes());
        let name = format!("{RESULT}{id}");
        let m = Match {
            key: key.to_owned(),
            total,
            order: Vec::new(),
            reporters: HashSet::new(),
            reports: BTreeMap::new(),
            disputed: false,
            players,
            index_of,
            retired: BTreeSet::new(),
            complete_at: None,
            final_: false,
            create_time: now,
            scope: fields.get("mode").and_then(Value::as_str).and_then(|m| vr::SCOPES.iter().copied().find(|s| *s == m)),
            rating_enabled: fields.get("rating_enabled") == Some(&Value::Bool(true)),
            ratings: None,
        };
        let doc = m.document(&name, now, session_count);
        self.matches.insert(name, m);
        Some(Verdict { doc, opened: true, final_: false })
    }

    fn report(&mut self, rest: &str, fields: &Fields, now: u64, mono: f64) -> Option<Verdict> {
        let session_count = self.session_count;
        let parts: Vec<&str> = rest.split('/').collect();
        let [uuid, "User", ussid] = parts[..] else { return None };
        let name = format!("{RESULT}{uuid}");
        let m = self.matches.get_mut(&name).filter(|m| !m.final_)?;
        let Ok(u) = ussid.parse::<u32>() else { return None };
        let mut list: Vec<i64> = Vec::new();
        for index in fields.get("result").map(Value::int_list).unwrap_or_default() {
            if (0..m.total as i64).contains(&index) && !list.contains(&index) {
                list.push(index);
            }
        }
        let turn = m.reports.len();
        let entry = m.reports.entry(u).or_insert((turn, Vec::new()));
        if list.len() >= entry.1.len() {
            entry.1 = list;   // cumulative: the longest list a device sent is its latest
        }
        m.reporters.insert(u);
        m.players.insert(u);
        let (order, disputed) = consensus(&m.reports);
        if disputed && !m.disputed {
            eprintln!("referee: match {}: reports disagree ({})", m.key, m.reports_line());
        }
        (m.order, m.disputed) = (order, disputed);
        Self::settle(m, mono);
        m.conclude(self.store.as_deref(), self.rated, now);
        Some(Verdict { doc: m.document(&name, now, session_count), opened: false, final_: m.final_ })
    }

    fn settle(m: &mut Match, mono: f64) {
        if m.complete() {
            m.complete_at.get_or_insert(mono);
            m.final_ = m.reported_by_all();
        }
    }

    /// A member left the lobby: retire them from every open match.
    pub fn retire(&mut self, ussid: u32, now: u64, mono: f64) -> Vec<Verdict> {
        let session_count = self.session_count;
        let mut out = Vec::new();
        for (name, m) in &mut self.matches {
            if m.final_ || !m.players.contains(&ussid) {
                continue;
            }
            m.retired.insert(ussid);
            Self::settle(m, mono);
            m.conclude(self.store.as_deref(), self.rated, now);
            out.push(Verdict { doc: m.document(name, now, session_count), opened: false, final_: m.final_ });
        }
        out
    }

    /// Finalize complete results whose grace has passed.
    pub fn tick(&mut self, now: u64, mono: f64) -> Vec<Verdict> {
        let session_count = self.session_count;
        let mut out = Vec::new();
        for (name, m) in &mut self.matches {
            if !m.final_ && m.complete_at.is_some_and(|t| mono - t >= GRACE_SECS) {
                m.final_ = true;
                m.conclude(self.store.as_deref(), self.rated, now);
                out.push(Verdict { doc: m.document(name, now, session_count), opened: false, final_: true });
            }
        }
        out
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn request(total: i64, map: &[(i64, i64)]) -> Fields {
        Fields::new()
            .with("users", Value::List(map.iter().map(|(_, u)| Value::Int(*u)).collect()))
            .with("ussid_map", Value::Map(map.iter().fold(Fields::new(), |f, (i, u)| f.with(&i.to_string(), Value::Int(*u)))))
            .with("mode", Value::str("battle"))
            .with("option", Value::Map(Fields::new().with("total_player_count", Value::Int(total)).with("dropout_rank", Value::Int(-1))))
    }

    fn report(order: &[i64]) -> Fields {
        Fields::new().with("result", Value::List(order.iter().map(|i| Value::Int(*i)).collect()))
    }

    fn status(v: &Verdict) -> i64 {
        v.doc.fields.get("status").and_then(Value::as_int).unwrap()
    }

    fn open(r: &mut Referee) -> String {
        let v = r.on_write("docs/@@RefereeRequest/1/Request/k1", &request(2, &[(0, 1), (1, 2)]), &[1, 2], 0, 0.0).unwrap();
        assert!(v.opened);
        assert_eq!(status(&v), 0);
        assert_eq!(v.doc.fields.get("result"), Some(&Value::List(vec![])));
        // the second member's identical request is not answered again
        assert!(r.on_write("docs/@@RefereeRequest/2/Request/k1", &request(2, &[(0, 1), (1, 2)]), &[1, 2], 0, 0.0).is_none());
        v.doc.name.rsplit('/').next().unwrap().to_owned()
    }

    #[test]
    fn final_only_after_every_player_reported() {
        let mut r = Referee::new("lobby-a");
        let id = open(&mut r);
        // the faster device lists everyone first: still open
        let v = r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[1, 0]), &[], 1, 1.0).unwrap();
        assert_eq!(status(&v), 0);
        assert_eq!(v.doc.fields.get("result"), Some(&Value::List(vec![Value::Int(1), Value::Int(0)])));
        let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[1]), &[], 2, 2.0).unwrap();
        assert_eq!(status(&v), 1);
        // no store, a battle, no rating_enabled: everyone keeps a new player's rating
        let ratings = v.doc.fields.get("ratings").and_then(Value::entries).unwrap();
        assert_eq!(ratings.get("1"), Some(&Value::Double(vr::START)));
        assert_eq!(ratings.get("2"), Some(&Value::Double(vr::START)));
        // final results take no more reports
        assert!(r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[1, 0]), &[], 3, 3.0).is_none());
    }

    #[test]
    fn grace_finalizes_when_a_reporter_is_gone() {
        let mut r = Referee::new("lobby-a");
        let id = open(&mut r);
        r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[1, 0]), &[], 1, 100.0).unwrap();
        assert!(r.tick(2, 105.0).is_empty());
        let v = r.tick(3, 110.5);
        assert_eq!(v.len(), 1);
        assert_eq!(status(&v[0]), 1);
        assert!(!r.in_event());
    }

    #[test]
    fn a_leaver_is_retired_and_placed_last() {
        let mut r = Referee::new("lobby-a");
        let id = open(&mut r);
        // player index 1 (ussid 2) leaves mid-race; ussid 1 finished first
        let v = r.retire(2, 1, 1.0);
        assert_eq!(status(&v[0]), 0);
        let v = r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[0]), &[], 2, 2.0).unwrap();
        assert_eq!(status(&v), 1);
        assert_eq!(v.doc.fields.get("result"), Some(&Value::List(vec![Value::Int(0), Value::Int(1)])));
    }

    #[test]
    fn result_ids_differ_per_lobby() {
        let (mut a, mut b) = (Referee::new("a"), Referee::new("b"));
        let f = request(2, &[(0, 1), (1, 2)]);
        let na = a.on_write("docs/@@RefereeRequest/1/Request/k", &f, &[], 0, 0.0).unwrap().doc.name;
        let nb = b.on_write("docs/@@RefereeRequest/1/Request/k", &f, &[], 0, 0.0).unwrap().doc.name;
        assert_ne!(na, nb);
    }

    #[test]
    fn game_180_final_results_count_user_sessions() {
        for on in [false, true] {
            let mut r = Referee::new("lobby-a");
            r.session_count = on;
            let id = open(&mut r);
            r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[1, 0]), &[], 1, 1.0).unwrap();
            let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[1, 0]), &[], 2, 2.0).unwrap();
            assert_eq!(status(&v), 1);
            assert_eq!(v.doc.fields.get("user_session_count"), on.then_some(&Value::Int(2)), "on = {on}");
            let coefficients = v.doc.fields.get("coefficients").and_then(Value::entries);
            assert_eq!(coefficients.map(|c| c.get("2")), on.then_some(Some(&Value::Double(1.0))), "on = {on}");
        }
    }

    /// A race of three in a public lobby: ussid 10 (index 0) first, 30 (index 2) second, 20 (index 1) retired.
    fn race(store: &Arc<Store>, rated: bool, mode: &str, rating_enabled: bool) -> Fields {
        for (u, user) in [(10, "ua"), (20, "ub"), (30, "uc")] {
            store.note_member(u, user);
        }
        let mut r = Referee::new("lobby-r");
        r.rated = rated;
        r.store = Some(store.clone());
        let req = request(3, &[(0, 10), (1, 20), (2, 30)]).with("mode", Value::str(mode)).with("rating_enabled", Value::Bool(rating_enabled));
        let id = r.on_write("docs/@@RefereeRequest/10/Request/k", &req, &[10, 20, 30], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap();
        r.retire(20, 5, 1.0);
        r.on_write(&format!("{REPORT}{id}/User/10"), &report(&[0]), &[], 6, 2.0).unwrap();
        let v = r.on_write(&format!("{REPORT}{id}/User/30"), &report(&[0, 2]), &[], 7, 3.0).unwrap();
        assert_eq!(status(&v), 1);
        // no second change from anything after the verdict
        assert!(r.tick(9, 100.0).is_empty() && r.retire(10, 9, 100.0).is_empty());
        v.doc.fields.get("ratings").and_then(Value::entries).unwrap().clone()
    }

    fn rating(f: &Fields, ussid: &str) -> f64 {
        match f.get(ussid) {
            Some(Value::Double(d)) => *d,
            other => panic!("{ussid}: {other:?}"),
        }
    }

    #[test]
    fn a_rated_race_moves_and_keeps_ratings() {
        let store = Arc::new(Store::memory());
        store.set("uc", "normal", vr::Rating { rating: 1600.0, races: 4, updated: 1 });
        let got = race(&store, true, "normal", true);
        let want = vr::elo(&[(1500.0, 0), (1500.0, 2), (1600.0, 1)]);
        for (ussid, user, w) in [("10", "ua", want[0]), ("20", "ub", want[1]), ("30", "uc", want[2])] {
            assert_eq!(rating(&got, ussid), w, "{ussid}");
            assert_eq!(store.get(user, "normal").rating, w, "{user}");
            assert_eq!(store.get(user, "normal").updated, 7);
        }
        assert!(want[0] > 1500.0 && want[1] < 1500.0, "the winner gains, the one who left loses: {want:?}");
        assert_eq!((store.get("ua", "normal").races, store.get("uc", "normal").races), (1, 5));
        // the next race starts from there
        let again = race(&store, true, "normal", true);
        assert!(rating(&again, "10") > want[0]);
        assert_eq!(store.get("ua", "normal").races, 2);
    }

    #[test]
    fn rooms_and_unrated_matches_change_nothing() {
        for (rated, mode, enabled) in [(false, "normal", true), (true, "normal", false), (true, "battle", true), (true, "survival", true)] {
            let store = Arc::new(Store::memory());
            store.set("uc", mode, vr::Rating { rating: 1600.0, races: 4, updated: 1 });
            let got = race(&store, rated, mode, enabled);
            assert_eq!((rating(&got, "10"), rating(&got, "30")), (vr::START, 1600.0), "{rated} {mode} {enabled}");
            assert_eq!(store.get("ua", mode), vr::Rating::default(), "{rated} {mode} {enabled}");
            assert_eq!(store.get("uc", mode).races, 4);
        }
    }

    /// A rated race of `n` players (ussid 10, 20, ... at index 0, 1, ...), everyone at 1500, each reporting its list.
    fn rated_race(store: &Arc<Store>, reports: &[(u32, &[i64])]) -> (Fields, Vec<i64>) {
        let n = reports.len() as i64;
        let map: Vec<(i64, i64)> = (0..n).map(|i| (i, (i + 1) * 10)).collect();
        for (i, u) in &map {
            store.note_member(*u as u32, &format!("u{i}"));
        }
        let mut r = Referee::new("lobby-t");
        r.rated = true;
        r.store = Some(store.clone());
        let req = request(n, &map).with("mode", Value::str("normal")).with("rating_enabled", Value::Bool(true));
        let id = r.on_write("docs/@@RefereeRequest/10/Request/k", &req, &[], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap();
        let mut last = None;
        for (t, (u, list)) in reports.iter().enumerate() {
            last = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(list), &[], t as u64 + 1, t as f64 + 1.0);
        }
        let v = last.unwrap();
        assert_eq!(status(&v), 1);
        let order = v.doc.fields.get("result").map(Value::int_list).unwrap();
        (v.doc.fields.get("ratings").and_then(Value::entries).unwrap().clone(), order)
    }

    /// The first to report used to decide: a device that lists itself first, before the others report, is outvoted.
    #[test]
    fn a_device_that_lies_about_the_order_is_outvoted() {
        let store = Arc::new(Store::memory());
        // ussid 30 (index 2) came last, reports itself first, and reports before anyone else
        let (got, order) = rated_race(&store, &[(30, &[2, 0, 1]), (10, &[0, 1, 2]), (20, &[0, 1, 2])]);
        assert_eq!(order, vec![0, 1, 2]);
        let want = vr::elo(&[(1500.0, 0), (1500.0, 1), (1500.0, 2)]);
        assert_eq!((rating(&got, "10"), rating(&got, "20"), rating(&got, "30")), (want[0], want[1], want[2]));
        assert!(rating(&got, "30") < 1500.0, "the liar loses VR");
    }

    /// Two players who disagree: nobody can tell who lies, so the race changes nobody's VR.
    #[test]
    fn a_disputed_order_changes_no_vr() {
        let store = Arc::new(Store::memory());
        let (got, _) = rated_race(&store, &[(20, &[1, 0]), (10, &[0, 1])]);
        assert_eq!((rating(&got, "10"), rating(&got, "20")), (vr::START, vr::START));
        assert_eq!((store.get("u0", "normal").races, store.get("u1", "normal").races), (0, 0));
        // agreeing devices, one still a place short (cumulative lists), are no dispute
        let (got, order) = rated_race(&Arc::new(Store::memory()), &[(10, &[1, 0]), (20, &[1])]);
        assert_eq!(order, vec![1, 0]);
        assert!(rating(&got, "20") > vr::START);
    }

    #[test]
    fn consensus_by_position() {
        let r = |lists: &[(u32, usize, &[i64])]| {
            consensus(&lists.iter().map(|(u, t, l)| (*u, (*t, l.to_vec()))).collect())
        };
        assert_eq!(r(&[]), (vec![], false));
        assert_eq!(r(&[(1, 0, &[2, 0, 1])]), (vec![2, 0, 1], false));
        // 2 against 1 at every position: the majority, no dispute
        assert_eq!(r(&[(1, 0, &[1, 0, 2]), (2, 1, &[0, 1, 2]), (3, 2, &[0, 1, 2])]), (vec![0, 1, 2], false));
        // 1 against 1: the earlier reporter's choice, disputed
        assert_eq!(r(&[(1, 1, &[1, 0]), (2, 0, &[0, 1])]), (vec![0, 1], true));
    }

    #[test]
    fn unknown_players_keep_their_rating() {
        let store = Arc::new(Store::memory());
        let mut r = Referee::new("lobby-u");
        r.rated = true;
        r.store = Some(store.clone());
        store.note_member(1, "known");
        // ussid 2 never wrote (no user), so only one player is known: nothing changes
        let req = request(2, &[(0, 1), (1, 2)]).with("mode", Value::str("normal")).with("rating_enabled", Value::Bool(true));
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &[1, 2], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap();
        r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[0, 1]), &[], 1, 1.0).unwrap();
        let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[0, 1]), &[], 2, 2.0).unwrap();
        let got = v.doc.fields.get("ratings").and_then(Value::entries).unwrap();
        assert_eq!((rating(got, "1"), rating(got, "2")), (vr::START, vr::START));
        assert_eq!(store.get("known", "normal"), vr::Rating::default());
    }
}
