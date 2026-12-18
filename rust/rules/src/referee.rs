// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
//! The match referee (live-verified 2026-11-13).
//!
//! - Every member writes `@@RefereeRequest/<ussid>/Request/<key>` (create) once per match, with
//!   the same `<key>`. The first one opens `@@RefereeResult/<uuid>` {request_id = key,
//!   status 0, result []}; the start waiter (0x02127388) needs exactly that within 36 s.
//! - Members report `@@RefereeReport/<uuid>/User/<ussid>` {result: [player index, ...]} (the
//!   cumulative finish/elimination order they saw), only while the result is at status 0. Each member writes only its
//!   own report and request (`WorldRules::may_write`): nobody reports for another seat.
//! - Every pair of players is decided by the reporters' majority ([`pair_score`]): who of the two most reporters saw
//!   ahead. A pair the reporters split on (two players out at almost the same moment, live in knockout tours) is a
//!   tie. The VR comes from those pairs: one device that lies is outvoted; two devices that disagree make a tie of it,
//!   never a win.
//! - The published `result` is append-only. The game ranks a player at its place the first time a result lists it and
//!   never looks at it again (1.9.0 `0x243df40`, 1.8.0 `0x240dd14`), so a place once published never moves. The next
//!   player of the [`consensus`] is published only once more than half of the active players' reports agree on it
//!   ([`Match::publish`]); at the verdict the rest of the consensus follows, then whoever no list named.
//! - Indices are bit positions in the game's race-player mask, which has holes where seats left or joined: any value
//!   of the request's `ussid_map` counts, even one at `total_player_count` or above, and so does any index below
//!   `total_player_count` a report names without a map entry (listed, no seat: a game takes the final only once it
//!   lists every racer of its mask). Later requests of the match add the entries the first one's map lacked.
//! - The result stays open, merging the reported order, until the order is complete AND every
//!   player has reported. With a `ussid_map`, "every player" is its players, whatever `total_player_count` says (it can
//!   still count a seat that left in the intermission). Then status 1 + `ratings` {"<ussid>": number}. Finalizing on
//!   the first complete report breaks a slower device still a second from its own end (0x9b928162).
//! - A complete order whose remaining reporters are gone is finalized after [`GRACE_SECS`].
//! - No result waits on lists that never come (live 2026-12-13, race 225285611: every device listed only the first
//!   four of 14): once the order stops moving for [`idle_secs`], the result is final with the order so far and every
//!   unlisted player placed last. The clock starts at the first listed player, never at an empty report.
//! - Only the match's own players count: the request's `users` / `ussid_map` (else the lobby's members then). A seat
//!   that joined during the match (late joins) is not one of them: its report is ignored (no vote, not a reporter) and
//!   its leaving retires nobody.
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
/// Seconds a race's order may stand still before its result is final anyway. Finishers of a race come seconds apart;
/// one a minute behind the last listed is placed last, which is where they finished.
pub const IDLE_SECS_RACE: f64 = 60.0;
/// The same for battle and knockout (and a request naming no mode): their eliminations come a section or a round
/// apart, so a minute of quiet is no end there.
pub const IDLE_SECS_OTHER: f64 = 150.0;
/// Seconds after a race's order first moved (its first listed racer) by which its result is final at the latest,
/// however it moves after that: a game ends its race with an error 70 s after its first finish (`0xf6378925`) unless
/// it has taken the final by then.
pub const FINAL_SECS_RACE: f64 = 60.0;
/// Seconds after a match opened in which a member's own request still adds it to the match's roster (a member seated
/// at the race's start writes its request within a second or so of the others).
pub const ROSTER_GRACE_SECS: f64 = 5.0;
/// Slots of the game's result list (and of its race-player mask).
const MAX_PLAYERS: i64 = 24;
/// The most players (and race-player indices) one match takes.
const MAX_RACE_PLAYERS: usize = MAX_PLAYERS as usize;
/// The most matches a lobby keeps open at once.
const MAX_OPEN_MATCHES: usize = 8;

/// How long `m`'s order may stand still before the result is final with what it has.
fn idle_secs(m: &Match) -> f64 {
    if m.scope == Some("normal") { IDLE_SECS_RACE } else { IDLE_SECS_OTHER }
}

/// How long after `m`'s order first moved its result is final at the latest: races (scope `normal`, rooms' too)
/// only.
fn final_secs(m: &Match) -> Option<f64> {
    (m.scope == Some("normal")).then_some(FINAL_SECS_RACE)
}

#[derive(Debug)]
struct Match {
    key: String,
    /// Players in the match (`option.total_player_count`).
    total: usize,
    /// Finish / elimination order (0-based race-player indices): the reports' [`consensus`].
    order: Vec<i64>,
    /// The order as published in the open result: append-only, see [`Match::publish`].
    published: Vec<i64>,
    /// ussids that reported.
    reporters: HashSet<u32>,
    /// Each reporter's own list (its longest), with the turn of its first report.
    reports: BTreeMap<u32, (usize, Vec<i64>)>,
    /// Some pair had reporters on both sides (logged once).
    contested: bool,
    /// ussids of the match (request `users` / `ussid_map` values, else the lobby's members).
    players: BTreeSet<u32>,
    /// Race-player index -> ussid, the request's `ussid_map` as sent. Keyed by index: a split-screen seat is one
    /// ussid with two race players, so a ussid may hold more than one index.
    seat_of: BTreeMap<i64, u32>,
    /// Entries of the request's `ussid_map` as sent (before the member and range checks), for the log.
    map_sent: usize,
    /// The lobby's members when the match opened: the racers a later request may map (late joiners come after).
    roster: BTreeSet<u32>,
    /// Indices a later request seated ([`Match::merge_map`]): listed and rated like any seat, never waited for.
    merged: BTreeSet<i64>,
    /// ussids a later request added to the players.
    merged_players: BTreeSet<u32>,
    /// Indices whose later claims collided, and the ussids that held them: never seated again.
    unseated: BTreeSet<i64>,
    unseated_players: BTreeSet<u32>,
    /// Members of the roster who wrote this match's request: racers (the request is written by the race's own rule,
    /// 1.9.0 `0x243e7b0`, a slot of the race rule classes; a member who is not racing writes none). Each holds at least
    /// one index, so the result waits for as many listed and for their reports, bounded by the deadlines.
    writers: BTreeSet<u32>,
    /// When the match opened: a member whose own request comes within [`ROSTER_GRACE_SECS`] joins the roster (seated at
    /// the race's start).
    opened_at: f64,
    /// Map entries a later request sent for another racer: (index, ussid) -> its writer, taken once a second writer
    /// sends the same pair.
    vouched: BTreeMap<(i64, u32), u32>,
    /// When the order first moved (its first listed racer): a race's [`FINAL_SECS_RACE`] counts from here.
    first_moved_at: Option<f64>,
    /// ussids that left mid-match.
    retired: BTreeSet<u32>,
    complete_at: Option<f64>,
    /// When the order last changed (none while nobody is listed): the idle deadline counts from here.
    moved_at: Option<f64>,
    final_: bool,
    create_time: u64,
    /// The request's `mode`, when it names a rating scope.
    scope: Option<&'static str>,
    /// The request's `rating_enabled`.
    rating_enabled: bool,
    /// The course's number ([`course_of`]).
    course: Option<u32>,
    /// ussid -> raw rating, fixed when the result becomes final.
    ratings: Option<BTreeMap<u32, f64>>,
}

impl Match {
    /// A race-player index of this match: a key of the `ussid_map`, any index below `total`, else (no map) any slot of
    /// the game's 24. The indices are bit positions in the game's race-player mask, which has holes where a seat left
    /// or joined, so a mapped index may be `total` or more (`total` = the mask's popcount; live 2026-12-14: index 6 of
    /// 6 players, dropped from every report by a 0..total check, then placed last). An index below `total` without a
    /// map entry (a racer the map leaves out) is listed like any other: a game takes the final only once it lists every
    /// racer of its race-player mask (1.9.0 `0x243df40`; live 2026-12-15: maps of 2-5 entries in races of 7-12 kept
    /// every device in the race until its 70 s error). It has no seat: no vote of its own and no rating.
    ///
    /// Any slot of the game's 24 is taken: listing an index that is not one of a game's racers is harmless (the
    /// consumer ranks it as player 0, which it skips unless player 0 is eligible and not ranked yet, and player 0's own
    /// entry comes first), and an unmapped index never counts toward [`Match::complete`].
    fn is_index(&self, index: i64) -> bool {
        (0..MAX_PLAYERS).contains(&index)
    }

    /// A later request of this match, written by `writer` (the request's own `<ussid>`, which only that seat may write):
    /// the entries of its `ussid_map` the map lacks join it, and their racers join the players. An entry is taken only
    /// for an index not mapped yet, for a racer of the match's roster (the lobby's members when it opened: a late
    /// joiner, seated after, never) who holds no index yet, and only when it maps the writer itself or a second writer
    /// sent the same pair: one device cannot seat another racer anywhere, and nobody moves or takes a second index.
    fn merge_map(&mut self, fields: &Fields, members: &[u32], writer: Option<u32>, mono: f64) -> usize {
        // a member seated at the race's start whose own request comes just after the first: one of the race
        if let Some(w) = writer {
            let member = members.is_empty() || members.contains(&w);
            if member && !self.roster.is_empty() && !self.roster.contains(&w) && mono - self.opened_at <= ROSTER_GRACE_SECS
                && self.roster.len() < MAX_RACE_PLAYERS * 4
            {
                self.roster.insert(w);
            }
            self.note_writer(w, members);
        }
        let Some(map) = fields.get("ussid_map").and_then(Value::entries) else { return 0 };
        self.map_sent = self.map_sent.max(map.0.len());
        let mut added = 0;
        for (index, ussid) in map.0.iter().take(MAX_RACE_PLAYERS * 2) {
            if self.seat_of.len() >= MAX_RACE_PLAYERS || self.vouched.len() >= MAX_RACE_PLAYERS * 4 {
                break;
            }
            let (Ok(i), Some(u)) = (index.parse::<i64>(), ussid.as_int().and_then(|u| u32::try_from(u).ok())) else {
                continue;
            };
            let in_roster = self.roster.is_empty() || self.roster.contains(&u);
            let member = members.is_empty() || members.contains(&u);
            if !(0..MAX_RACE_PLAYERS as i64).contains(&i) || !in_roster || !member || self.unseated.contains(&i) {
                continue;
            }
            let own = writer == Some(u);
            let seconded = match (writer, self.vouched.get(&(i, u))) {
                (Some(w), Some(&first)) => first != w,
                _ => false,
            };
            if !own && !seconded {
                if let Some(w) = writer {
                    self.vouched.entry((i, u)).or_insert(w);
                }
                continue;
            }
            // a later seat claimed for another racer too (by that racer itself, or by two writers): nobody holds it
            if let Some(&held) = self.seat_of.get(&i) {
                if held != u && self.merged.contains(&i) {
                    self.unseat(i);
                }
                continue;
            }
            if self.seat_of.values().any(|&v| v == u) || self.unseated_players.contains(&u)
                || (!self.players.contains(&u) && self.players.len() >= MAX_RACE_PLAYERS)
            {
                continue;
            }
            self.seat_of.insert(i, u);
            self.merged.insert(i);
            if self.players.insert(u) {
                self.merged_players.insert(u);
            }
            added += 1;
        }
        if added > 0 {
            eprintln!("referee: match {}: a later request mapped {added} more racer(s): {} mapped, {} player(s)", self.key,
                      self.seat_of.len(), self.players.len());
        }
        added
    }
    /// `w` wrote this match's request: one of its racers, when a member of its roster.
    fn note_writer(&mut self, w: u32, members: &[u32]) {
        let member = members.is_empty() || members.contains(&w);
        if member && (self.roster.is_empty() || self.roster.contains(&w)) && self.writers.len() < MAX_RACE_PLAYERS {
            self.writers.insert(w);
        }
    }

    /// Racers known to be in the race and still here: the request writers who did not leave.
    fn writers_here(&self) -> impl Iterator<Item = &u32> + '_ {
        self.writers.iter().filter(|u| !self.retired.contains(u))
    }

    /// A seat a later request gave, claimed for another racer as well: nobody holds index `i` (it is still listed by
    /// the votes, without a seat), and its holder takes no later seat.
    fn unseat(&mut self, i: i64) {
        let Some(u) = self.seat_of.remove(&i) else { return };
        self.merged.remove(&i);
        self.unseated.insert(i);
        self.unseated_players.insert(u);
        if self.merged_players.contains(&u) && self.indices_of(u).next().is_none() {
            self.players.remove(&u);
            self.merged_players.remove(&u);
        }
        eprintln!("referee: match {}: index {i} claimed for two racers: unseated", self.key);
    }

    /// The race-player indices of `ussid`'s seat (two for a split-screen seat), lowest first.
    fn indices_of(&self, ussid: u32) -> impl Iterator<Item = i64> + '_ {
        self.seat_of.iter().filter(move |(_, &u)| u == ussid).map(|(&i, _)| i)
    }

    fn retired_indices(&self) -> Vec<i64> {
        self.seat_of.iter().filter(|(i, u)| self.retired.contains(u) && !self.order.contains(i)).map(|(&i, _)| i).collect()
    }

    /// The final result's tail: the retired players, then the players still here whom no list named (a result made
    /// final by the idle deadline), each by index.
    fn unplaced_indices(&self) -> Vec<i64> {
        let mut out = self.retired_indices();
        out.extend(self.seat_of.iter().filter(|(i, u)| !self.retired.contains(u) && !self.order.contains(i)).map(|(&i, _)| i));
        out
    }

    /// For the log: each unplaced index with its ussid and whether it left or is still here ("2=54 here, 5=20 left"),
    /// so a stuck tail can be matched to the room's mesh host.
    fn unplaced_line(&self) -> String {
        let parts: Vec<String> = self
            .unplaced_indices()
            .into_iter()
            .map(|i| match self.seat_of.get(&i) {
                Some(u) => format!("{i}={u} {}", if self.retired.contains(u) { "left" } else { "here" }),
                None => format!("{i}=?"),
            })
            .collect();
        if parts.is_empty() { "-".to_owned() } else { parts.join(", ") }
    }

    /// Every player is either in the order or retired. With a `ussid_map`, its players are the match: a seat the
    /// request's `total_player_count` counts but no mapped member holds can never be listed (live 2026-12-14, match
    /// 3770564897_1_0_1_ba570: a seat that left in the intermission was still in the count of 7, 6 mapped, and the
    /// result waited for the idle deadline). Every seat of the first map counts, both of a split-screen seat's; seats a
    /// later request gave, unmapped indices, the roster and `total` never do (a member who is not racing would hold the
    /// result until a deadline). Without a map, `total` (a retired player counts, its index unknown).
    ///
    /// Every racer who wrote the request (see `writers`) holds an index: as many must be listed (a first map of 2-5
    /// seats in a public race of 11 would otherwise end seconds after the first finish, its other racers still driving
    /// and placed by index).
    fn complete(&self) -> bool {
        if !self.seat_of.is_empty() {
            return self.first_seats().all(|(i, u)| self.retired.contains(u) || self.order.contains(i))
                && self.order.len() >= self.writers_here().count();
        }
        self.order.len() + self.retired.len() >= self.total
    }

    /// The seats of the first request's map (see [`Match::complete`]).
    fn first_seats(&self) -> impl Iterator<Item = (&i64, &u32)> + '_ {
        self.seat_of.iter().filter(|(i, _)| !self.merged.contains(i))
    }

    /// Every player still here reported; with a `ussid_map`, its first seats (see [`Match::complete`]), one report each.
    fn reported_by_all(&self) -> bool {
        if !self.seat_of.is_empty() {
            return self.first_seats().all(|(_, u)| self.retired.contains(u) || self.reporters.contains(u))
                && self.writers_here().all(|u| self.reporters.contains(u));
        }
        self.players.iter().filter(|u| !self.retired.contains(u)).all(|u| self.reporters.contains(u))
            && self.reporters.len() + self.retired.len() >= self.total
    }

    /// The final result's indices, in order: what [`Match::document`] publishes once final.
    fn final_order(&self) -> Vec<i64> {
        let mut order = self.published.clone();
        order.extend(self.order.iter().filter(|i| !self.published.contains(i)));
        order.extend(self.unplaced_indices());
        // then every slot of the game's 24 still unlisted (CPU racers nobody reported, a seat no request mapped), by
        // index: a game ranks only listed racers and takes the final only once every racer of its race-player mask is
        // ranked, so an index left out holds every device in the race. An index that is not one of its racers is
        // harmless: ranked as player 0, which its own (earlier) entry already ranked or which is not eligible (1.9.0
        // `0x243df40`, 1.8.0 `0x240dda8..0x240ddc4`).
        let tail: Vec<i64> = (0..MAX_PLAYERS).filter(|i| !order.contains(i)).collect();
        order.extend(tail);
        order
    }

    /// The log line of a result published final (counts only): listed indices against the request's
    /// `total_player_count` and its `ussid_map` (kept / sent), reporters, and whether the lists were complete.
    fn final_line(&self) -> String {
        format!(
            "referee: match {}: final ({}), {} listed, total_player_count {}, mapped {} of {} sent, {} reporter(s), {} retired, {}",
            self.key,
            self.scope.unwrap_or("no mode"),
            self.final_order().len(),
            self.total,
            self.seat_of.len(),
            self.map_sent,
            self.reporters.len(),
            self.retired.len(),
            if self.complete() { "full list" } else { "deadline" },
        )
    }

    /// Once final: every player's rating, changed by this match when it is `rated` (a public lobby's) and kept in
    /// `store`. Only players whose user and race-player index are known take part; the rest keep theirs.
    fn conclude(&mut self, store: Option<&Store>, rated: bool, now: u64) {
        if !self.final_ || self.ratings.is_some() {
            return;
        }
        eprintln!("{}", self.final_line());
        let scope = self.scope.unwrap_or(vr::SCOPES[0]);
        let user = |u: u32| store.and_then(|s| s.user_of(u));
        let current = |user: Option<&str>| match (store, user) {
            (Some(s), Some(user)) => s.get(user, scope),
            _ => vr::Rating::default(),
        };
        let mut out: BTreeMap<u32, f64> = self.players.iter().map(|&u| (u, current(user(u).as_deref()).rating)).collect();
        // One device alone never moves anyone's rating: at least two players' reports (2026-12-14, one member's fake
        // matches moved a stranger's VR).
        let changes = rated
            && self.rating_enabled
            && self.reporters.len() >= 2
            && self.scope.is_some_and(|s| vr::RATED_SCOPES.contains(&s));
        if let (true, Some(store)) = (changes, store) {
            // a player nobody listed (one who left) loses to everyone listed, and ties the others like it; a
            // split-screen seat is one account, rated by its lowest index
            let field: Vec<(u32, String, vr::Rating, i64)> = self
                .players
                .iter()
                .filter_map(|&u| {
                    let index = self.indices_of(u).next()?;
                    let user = user(u)?;
                    let old = current(Some(&user));
                    Some((u, user, old, index))
                })
                .collect();
            if field.len() >= 2 {
                let ratings: Vec<f64> = field.iter().map(|f| f.2.rating).collect();
                let new = vr::elo_scores(&ratings, |i, j| pair_score(&self.reports, field[i].3, field[j].3));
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

    /// Extend the published order. The game ranks a player at its place the first time a result lists it and never
    /// looks at it again (1.9.0 `0x243df40`), so a published place must never move, and one device must not fix places
    /// for everyone: the next player of the consensus is published only when more than half of the active (not
    /// retired) players' reports list it and, for every other player not yet published, saw it ahead. The first that
    /// falls short stops it; devices see a finish about a second apart, and the game waits for a rank meanwhile.
    fn publish(&mut self) {
        let active: BTreeMap<u32, (usize, Vec<i64>)> =
            self.reports.iter().filter(|(u, _)| !self.retired.contains(u)).map(|(u, r)| (*u, r.clone())).collect();
        let n = self.players.iter().filter(|u| !self.retired.contains(u)).count().max(1);
        let mut everyone: Vec<i64> = self.seat_of.keys().chain(self.order.iter()).copied().collect();
        everyone.sort_unstable();
        everyone.dedup();
        while let Some(x) = self.order.iter().copied().find(|i| !self.published.contains(i)) {
            let listed = active.values().filter(|(_, l)| l.contains(&x)).count();
            let ahead_of_all = everyone
                .iter()
                .filter(|&&y| y != x && !self.published.contains(&y))
                .all(|&y| ahead(&active, x, y) * 2 > n);
            if listed * 2 <= n || !ahead_of_all {
                break;
            }
            self.published.push(x);
        }
    }

    fn document(&self, name: &str, now: u64, session_count: bool) -> Document {
        // once final: the rest of the consensus, then whoever no list named
        let order = if self.final_ { self.final_order() } else { self.published.clone() };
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

/// How many reporters saw `a` ahead of `b`: a list with both ranks them; a list with only `a` saw `a` out of the race
/// first (lists are cumulative); a list with neither says nothing.
fn ahead(reports: &BTreeMap<u32, (usize, Vec<i64>)>, a: i64, b: i64) -> usize {
    reports
        .values()
        .filter(|(_, l)| match (l.iter().position(|&i| i == a), l.iter().position(|&i| i == b)) {
            (Some(x), Some(y)) => x < y,
            (Some(_), None) => true,
            _ => false,
        })
        .count()
}

/// `a` against `b` by the reporters' majority: 1 won, 0 lost, 0.5 a tie (split reporters, or none saw either).
fn pair_score(reports: &BTreeMap<u32, (usize, Vec<i64>)>, a: i64, b: i64) -> f64 {
    match ahead(reports, a, b).cmp(&ahead(reports, b, a)) {
        std::cmp::Ordering::Greater => 1.0,
        std::cmp::Ordering::Equal => 0.5,
        std::cmp::Ordering::Less => 0.0,
    }
}

/// The finish order: every player any report lists, by pairs won against the others (a tie half), best first; equal
/// scores (a pair the reporters split on) by race-player index, so reporting first wins nothing. And whether some pair
/// had reporters on both sides.
fn consensus(reports: &BTreeMap<u32, (usize, Vec<i64>)>) -> (Vec<i64>, bool) {
    let mut players: Vec<i64> = Vec::new();
    for (_, l) in reports.values() {
        for &i in l {
            if !players.contains(&i) {
                players.push(i);
            }
        }
    }
    let score = |a: i64| players.iter().filter(|&&b| b != a).map(|&b| pair_score(reports, a, b)).sum::<f64>();
    let mut order = players.clone();
    // equal scores (a split pair) by race-player index: neutral, so reporting first wins nothing
    order.sort_by(|&a, &b| score(b).total_cmp(&score(a)).then(a.cmp(&b)));
    let contested = players.iter().enumerate().any(|(k, &a)| {
        players[k + 1..].iter().any(|&b| ahead(reports, a, b) > 0 && ahead(reports, b, a) > 0)
    });
    (order, contested)
}

/// The course a request names: its `course_id` (game 1.8.0 and later; signed or not), else the number its key starts
/// with (live keys: `226602232_1_0_1_bdd82`). The numbers are MurmurHash3 of the game's own course names.
fn course_of(key: &str, fields: &Fields) -> Option<u32> {
    fields
        .get("course_id")
        .and_then(Value::as_int)
        .and_then(|c| u32::try_from(c).ok().or_else(|| i32::try_from(c).ok().map(|c| c as u32)))
        .filter(|&c| c != 0)
        .or_else(|| key.split_once('_')?.0.parse().ok().filter(|&c| c != 0))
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

    /// The course of the match being played: the last opened of those not final yet.
    pub fn course(&self) -> Option<u32> {
        self.matches.values().filter(|m| !m.final_).max_by(|a, b| a.opened_at.total_cmp(&b.opened_at))?.course
    }

    /// A member wrote `name` with `fields`. `members` are the lobby's ussids (fallback for the
    /// player list). Returns the result document to publish, if any.
    pub fn on_write(&mut self, name: &str, fields: &Fields, members: &[u32], now: u64, mono: f64) -> Option<Verdict> {
        if let Some(rest) = name.strip_prefix(REQUEST) {
            return self.open(rest, fields, members, now, mono);
        }
        if let Some(rest) = name.strip_prefix(REPORT) {
            return self.report(rest, fields, now, mono);
        }
        None
    }

    fn open(&mut self, rest: &str, fields: &Fields, members: &[u32], now: u64, mono: f64) -> Option<Verdict> {
        let session_count = self.session_count;
        let parts: Vec<&str> = rest.split('/').collect();
        let [writer, "Request", key] = parts[..] else { return None };
        if self.answered.contains(key) {
            // Every member writes the match's request; the first opened it. A later one may map racers the first left
            // out (live 2026-12-15: 2-5 map entries in races of 7-12): its new entries join the map.
            let id = Uuid::new_v5(&Uuid::NAMESPACE_URL, format!("mkwmp-referee/{}/{key}", self.salt).as_bytes());
            if let Some(m) = self.matches.get_mut(&format!("{RESULT}{id}")).filter(|m| !m.final_) {
                m.merge_map(fields, members, writer.parse::<u32>().ok(), mono);
                Self::settle(m, mono, false);   // never final here: only a report, a leave or the tick publish one
            }
            return None;
        }
        // Bounded: a few open matches per lobby, and the keys answered (a lobby lives for hours, not thousands of races).
        if key.len() > 128 || self.matches.values().filter(|m| !m.final_).count() >= MAX_OPEN_MATCHES {
            return None;
        }
        if self.answered.len() >= 4096 {
            self.answered.clear();
        }
        if self.matches.len() >= 256 {
            self.matches.retain(|_, m| !m.final_);
        }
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
        let mut seat_of = BTreeMap::new();
        let mut players: BTreeSet<u32> = fields.get("users").map(Value::int_list).unwrap_or_default()
            .into_iter().filter_map(|u| u32::try_from(u).ok()).collect();
        // Only the lobby's members are a match's players, at most a full race of them (2026-12-14: a member listed
        // strangers to move their VR, and hundreds of indices held the lobby lock for seconds).
        let member = |u: &u32| members.is_empty() || members.contains(u);
        players.retain(member);
        let mut map_sent = 0;
        if let Some(map) = fields.get("ussid_map").and_then(Value::entries) {
            map_sent = map.0.len();
            for (index, ussid) in &map.0 {
                if seat_of.len() >= MAX_RACE_PLAYERS {
                    break;
                }
                if let (Ok(i), Some(u)) = (index.parse::<i64>(), ussid.as_int().and_then(|u| u32::try_from(u).ok())) {
                    if (0..MAX_RACE_PLAYERS as i64).contains(&i) && member(&u) {
                        seat_of.insert(i, u);
                        players.insert(u);
                    }
                }
            }
        }
        while players.len() > MAX_RACE_PLAYERS {
            let last = *players.iter().next_back().expect("not empty");
            players.remove(&last);
        }
        if players.is_empty() {
            players.extend(members.iter().copied().take(MAX_RACE_PLAYERS));
        }
        let total = total.min(MAX_RACE_PLAYERS);
        let course = match fields.get("course_id") {
            None => "none".to_owned(),
            Some(v) => v.as_int().map_or("not a number".to_owned(), |c| c.to_string()),
        };
        eprintln!("referee: match {key}: opened: users {}, ussid_map {map_sent} ({} kept), {} member(s), total_player_count {total}, \
                   course_id {course}",
                  fields.get("users").map(Value::int_list).map_or(0, |l| l.len()), seat_of.len(), members.len());
        if !seat_of.is_empty() && seat_of.len() != total {
            eprintln!("referee: match {key}: total_player_count {total}, {} mapped; the mapped players are the match", seat_of.len());
        }
        let id = Uuid::new_v5(&Uuid::NAMESPACE_URL, format!("mkwmp-referee/{}/{key}", self.salt).as_bytes());
        let name = format!("{RESULT}{id}");
        let m = Match {
            key: key.to_owned(),
            total,
            order: Vec::new(),
            published: Vec::new(),
            reporters: HashSet::new(),
            reports: BTreeMap::new(),
            contested: false,
            players,
            seat_of,
            map_sent,
            roster: members.iter().copied().take(MAX_RACE_PLAYERS * 4).collect(),
            merged: BTreeSet::new(),
            merged_players: BTreeSet::new(),
            unseated: BTreeSet::new(),
            unseated_players: BTreeSet::new(),
            writers: BTreeSet::new(),
            opened_at: mono,
            vouched: BTreeMap::new(),
            first_moved_at: None,
            retired: BTreeSet::new(),
            complete_at: None,
            moved_at: None,
            final_: false,
            create_time: now,
            scope: fields.get("mode").and_then(Value::as_str).and_then(|m| vr::SCOPES.iter().copied().find(|s| *s == m)),
            rating_enabled: fields.get("rating_enabled") == Some(&Value::Bool(true)),
            course: course_of(key, fields),
            ratings: None,
        };
        let mut m = m;
        if let Ok(w) = writer.parse::<u32>() {
            m.note_writer(w, members);
        }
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
        if !m.players.contains(&u) {
            if !m.writers.contains(&u) || m.reporters.contains(&u) {
                return None;   // joined after the match started: not one of its players
            }
            // a racer no map seats: its report counts as reported (no vote: its index is unknown)
            m.reporters.insert(u);
            Self::settle(m, mono, true);
            m.conclude(self.store.as_deref(), self.rated, now);
            return Some(Verdict { doc: m.document(&name, now, session_count), opened: false, final_: m.final_ });
        }
        let mut list: Vec<i64> = Vec::new();
        for index in fields.get("result").map(Value::int_list).unwrap_or_default() {
            if m.is_index(index) && !list.contains(&index) {
                list.push(index);
            }
        }
        let turn = m.reports.len();
        let entry = m.reports.entry(u).or_insert((turn, Vec::new()));
        if list.len() >= entry.1.len() {
            entry.1 = list;   // cumulative: the longest list a device sent is its latest
        }
        m.reporters.insert(u);
        let (order, contested) = consensus(&m.reports);
        if contested && !m.contested {
            eprintln!("referee: match {}: reports disagree, split pairs are ties ({})", m.key, m.reports_line());
        }
        if order != m.order {
            m.moved_at = Some(mono);
            m.first_moved_at.get_or_insert(mono);
        }
        (m.order, m.contested) = (order, contested);
        m.publish();
        Self::settle(m, mono, true);
        m.conclude(self.store.as_deref(), self.rated, now);
        Some(Verdict { doc: m.document(&name, now, session_count), opened: false, final_: m.final_ })
    }

    fn settle(m: &mut Match, mono: f64, finalize: bool) {
        if m.complete() {
            m.complete_at.get_or_insert(mono);
            if finalize {
                m.final_ = m.reported_by_all();
            }
        } else {
            m.complete_at = None;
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
            m.publish();
            Self::settle(m, mono, true);
            m.conclude(self.store.as_deref(), self.rated, now);
            out.push(Verdict { doc: m.document(name, now, session_count), opened: false, final_: m.final_ });
        }
        out
    }

    /// Finalize complete results whose grace has passed, and results whose order stood still past [`idle_secs`].
    pub fn tick(&mut self, now: u64, mono: f64) -> Vec<Verdict> {
        let session_count = self.session_count;
        let mut out = Vec::new();
        for (name, m) in &mut self.matches {
            if m.final_ {
                continue;
            }
            let graced = m.complete_at.is_some_and(|t| mono - t >= GRACE_SECS);
            let idle = m.moved_at.is_some_and(|t| mono - t >= idle_secs(m));
            let capped = final_secs(m).is_some_and(|cap| m.first_moved_at.is_some_and(|t| mono - t >= cap));
            if idle && !graced {
                eprintln!("referee: match {}: the order stood still {} s, final with {} of {} listed ({}); unplaced: {}",
                          m.key, idle_secs(m), m.order.len(), m.total, m.reports_line(), m.unplaced_line());
            } else if capped && !graced {
                eprintln!("referee: match {}: {} s since the first finish, final with {} of {} listed ({}); unplaced: {}",
                          m.key, FINAL_SECS_RACE, m.order.len(), m.total, m.reports_line(), m.unplaced_line());
            }
            if graced || idle || capped {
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
        // the faster device lists everyone first: still open, and one of two is no majority yet
        let v = r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[1, 0]), &[], 1, 1.0).unwrap();
        assert_eq!(status(&v), 0);
        assert_eq!(v.doc.fields.get("result"), Some(&Value::List(vec![])));
        let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[1]), &[], 2, 2.0).unwrap();
        assert_eq!(status(&v), 1);
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[1, 0]));
        // no store, a battle, no rating_enabled: everyone keeps a new player's rating
        let ratings = v.doc.fields.get("ratings").and_then(Value::entries).unwrap();
        assert_eq!(ratings.get("1"), Some(&Value::Double(vr::START)));
        assert_eq!(ratings.get("2"), Some(&Value::Double(vr::START)));
        // final results take no more reports
        assert!(r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[1, 0]), &[], 3, 3.0).is_none());
    }

    #[test]
    fn the_course_comes_from_the_request_or_its_key() {
        let with = |c: i64| Fields::new().with("course_id", Value::Int(c));
        let key = "226602232_1_0_1_bdd82";
        assert_eq!(course_of(key, &with(2876346275)), Some(2876346275));
        assert_eq!(course_of(key, &with(2876346275 - (1 << 32))), Some(2876346275), "a signed number");
        for none in [with(0), with(1 << 40), Fields::new(), Fields::new().with("course_id", Value::str("x"))] {
            assert_eq!(course_of(key, &none), Some(226602232), "the key's");
        }
        for key in ["k1", "", "x_1", "0_1", "99999999999_1", "12"] {
            assert_eq!(course_of(key, &Fields::new()), None, "{key}");
        }
    }

    /// The last opened match's course while it is played; a final one's never.
    #[test]
    fn the_course_is_the_open_matchs() {
        let mut r = Referee::new("lobby-a");
        assert_eq!(r.course(), None);
        let mut ids = Vec::new();
        for (t, key) in [(0.0, "11_a"), (5.0, "22_b")] {
            let req = request(2, &[(0, 1), (1, 2)]);
            let v = r.on_write(&format!("docs/@@RefereeRequest/1/Request/{key}"), &req, &[1, 2], 0, t).unwrap();
            ids.push(v.doc.name.rsplit('/').next().unwrap().to_owned());
        }
        for (id, before, after) in [(&ids[1], Some(22), Some(11)), (&ids[0], Some(11), None)] {
            assert_eq!(r.course(), before);
            for u in 1..=2 {
                r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&[1, 0]), &[], 9, 9.0);
            }
            assert_eq!(r.course(), after);
        }
        assert!(!r.in_event());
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
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[0, 1]));
    }

    /// Live 2026-12-14, match 3770564897_1_0_1_ba570: ussid 8 left in the intermission, the request still said 7
    /// players, 6 mapped. All six reported the same full list: final at once (the count is never waited for), every
    /// unlisted slot last.
    #[test]
    fn a_seat_counted_but_not_mapped_is_not_waited_for() {
        let mut r = Referee::new("lobby-a");
        let map = [(0, 3), (1, 6), (3, 9), (5, 10), (6, 11), (7, 12)];
        let req = request(7, &map).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/3/Request/k", &req, &[3, 6, 9, 10, 11, 12], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        let list = [7, 1, 5, 3, 6, 0];
        let mut last = None;
        for (k, u) in [3, 6, 9, 10, 11, 12].into_iter().enumerate() {
            last = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&list), &[], k as u64 + 1, k as f64 + 1.0);
        }
        let v = last.unwrap();
        assert_eq!(status(&v), 1);
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[7, 1, 5, 3, 6, 0]));
    }

    /// A split-screen seat: one ussid, two race players. Both indices are listed, waited for and placed; when the seat
    /// leaves, both go last.
    #[test]
    fn a_split_screen_seat_has_two_indices() {
        let map = [(0, 1), (1, 2), (2, 2)];
        let mut r = Referee::new("lobby-a");
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &request(3, &map), &[1, 2], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        // index 1 still racing: not complete, even though both seats reported
        r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[2, 0]), &[], 1, 1.0).unwrap();
        let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[2, 0]), &[], 2, 2.0).unwrap();
        assert_eq!(status(&v), 0);
        let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[2, 0, 1]), &[], 3, 3.0).unwrap();
        assert_eq!(status(&v), 1);
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[2, 0, 1]));

        let mut r = Referee::new("lobby-a");
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &request(3, &map), &[1, 2], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        r.retire(2, 1, 1.0);
        let v = r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[0]), &[], 2, 2.0).unwrap();
        assert_eq!(status(&v), 1);
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[0, 1, 2]));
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
        assert_eq!(order, tail(&[0, 1, 2]));
        let want = vr::elo(&[(1500.0, 0), (1500.0, 1), (1500.0, 2)]);
        assert_eq!((rating(&got, "10"), rating(&got, "20"), rating(&got, "30")), (want[0], want[1], want[2]));
        assert!(rating(&got, "30") < 1500.0, "the liar loses VR");
    }

    /// Live 2026-12-14 (match 2202790597): six players at indices {0,1,2,4,5,6} (a hole at 3). Index 6 is the
    /// popcount or above, and a 0..total check dropped it from every report, so the list never completed and the
    /// deadline put it last. It counts now, at the place it finished.
    #[test]
    fn an_index_past_the_player_count_counts() {
        let map: Vec<(i64, i64)> = [0, 1, 2, 4, 5, 6].iter().map(|&i| (i, (i + 1) * 10)).collect();
        let mut r = Referee::new("lobby-g");
        let req = request(6, &map).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/10/Request/k", &req, &[], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        let list = [2, 6, 0, 1, 5, 4];
        let mut last = None;
        for (t, (_, u)) in map.iter().enumerate() {
            last = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&list), &[], t as u64 + 1, t as f64 + 1.0);
        }
        let v = last.unwrap();
        assert_eq!(status(&v), 1, "complete without the deadline");
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[2, 6, 0, 1, 5, 4, 3]), "the hole 3 last");
        // indices the request does not name: listed where reported (3, a hole: the games skip it; 7), never waited for
        let mut r = Referee::new("lobby-g");
        let id = r.on_write("docs/@@RefereeRequest/10/Request/k", &req, &[], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        r.on_write(&format!("{REPORT}{id}/User/10"), &report(&[3, 2, 7]), &[], 1, 1.0).unwrap();
        let v = r.tick(2, 62.0);
        assert_eq!(v[0].doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[3, 2, 7]));
    }

    /// An open referee of `n` players (ussid 10, 20, ... at index 0, 1, ...) and its result id.
    fn open_n(n: i64) -> (Referee, String) {
        let map: Vec<(i64, i64)> = (0..n).map(|i| (i, (i + 1) * 10)).collect();
        let mut r = Referee::new("lobby-p");
        let req = request(n, &map).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/10/Request/k", &req, &[], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        (r, id)
    }

    fn result(v: &Verdict) -> Vec<i64> {
        v.doc.fields.get("result").map(Value::int_list).unwrap()
    }

    /// The game keeps the first place a result gives a player, so a place is published only once more than half of
    /// the active players' reports put that player there; one device never fixes places for everyone.
    #[test]
    fn a_place_is_published_once_a_majority_agrees() {
        let (mut r, id) = open_n(4);
        let mut put = |u: u32, l: &[i64], t: u64| r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(l), &[], t, t as f64).unwrap();
        // one device saw 1 ahead of 0, two saw 0 ahead of 1: no majority of four for either yet
        assert_eq!(result(&put(10, &[1, 0], 1)), Vec::<i64>::new());
        assert_eq!(result(&put(20, &[0, 1, 2], 2)), Vec::<i64>::new());
        assert_eq!(result(&put(30, &[0, 1, 2, 3], 3)), Vec::<i64>::new());
        // three of four: 0, 1 and 2 are settled; the last device makes it final, and 3 follows
        let v = put(40, &[0, 1, 2, 3], 4);
        assert_eq!(status(&v), 1);
        assert_eq!(result(&v), tail(&[0, 1, 2, 3]));
    }

    /// A published place stays while the rest wait for their majority; a leaver shrinks the majority.
    #[test]
    fn published_places_stay_and_a_leaver_shrinks_the_majority() {
        let (mut r, id) = open_n(3);
        let v = r.on_write(&format!("{REPORT}{id}/User/10"), &report(&[0]), &[], 1, 1.0).unwrap();
        assert_eq!(result(&v), Vec::<i64>::new());
        let v = r.on_write(&format!("{REPORT}{id}/User/20"), &report(&[0, 1]), &[], 2, 2.0).unwrap();
        assert_eq!(result(&v), vec![0], "two of three list 0; only one lists 1");
        // ussid 30 leaves: everyone is listed or retired and the rest reported, so the verdict comes with the rest of
        // the consensus, then the leaver
        let v = r.retire(30, 3, 3.0);
        assert_eq!((status(&v[0]), result(&v[0])), (1, tail(&[0, 1, 2])));
        // the last active player decides alone
        let (mut r, id) = open_n(3);
        r.on_write(&format!("{REPORT}{id}/User/10"), &report(&[0]), &[], 1, 1.0).unwrap();
        r.retire(20, 2, 2.0);
        let v = r.retire(30, 3, 3.0);
        assert_eq!((status(&v[0]), result(&v[0])), (1, tail(&[0, 1, 2])));
    }

    /// Two players who disagree: nobody can tell who lies, so it is a tie (equal ratings: nobody moves); never a win.
    #[test]
    fn two_players_who_disagree_tie() {
        let store = Arc::new(Store::memory());
        let (got, order) = rated_race(&store, &[(20, &[1, 0]), (10, &[0, 1])]);
        assert_eq!((rating(&got, "10"), rating(&got, "20")), (vr::START, vr::START));
        // the screen too: by index, not by who reported first
        assert_eq!(order, tail(&[0, 1]));
        // agreeing devices, one still a place short (cumulative lists), agree
        let (got, order) = rated_race(&Arc::new(Store::memory()), &[(10, &[1, 0]), (20, &[1])]);
        assert_eq!(order, tail(&[1, 0]));
        assert!(rating(&got, "20") > vr::START);
    }

    /// Live 2026-12-13 (a knockout tour): devices agree on the long prefix, two players out at almost the same moment
    /// are listed either way, and the lists differ in length. The match still rates: the split pair is a tie.
    #[test]
    fn a_split_pair_near_the_end_is_a_tie_and_the_rest_rates() {
        let store = Arc::new(Store::memory());
        let a: &[i64] = &[0, 3, 7, 4, 6, 8, 1, 2, 10, 9, 5, 11];
        let b: &[i64] = &[0, 3, 7, 4, 6, 8, 1, 2, 10, 9, 11, 5, 13, 12];
        let mut reports: Vec<(u32, &[i64])> = vec![(10, a), (20, b)];
        let rest: Vec<u32> = (2..14).map(|i| (i + 1) * 10).collect();
        reports.extend(rest.iter().map(|&u| (u, &[][..])));   // the others report nothing (knocked out early, say)
        let (got, order) = rated_race(&store, &reports);
        assert_eq!(&order[..10], &a[..10]);
        assert_eq!(order[12], 13);
        // index 0 won: up; 5 and 11 tie each other
        assert!(rating(&got, "10") > vr::START);
        let (r5, r11) = (rating(&got, "60"), rating(&got, "120"));
        assert!((r5 - r11).abs() < 1e-9, "{r5} {r11}");
    }

    /// Live 2026-12-13, race 225285611 (2.0.7): 14 racers, every device listing only the first few finishers, and six
    /// seats that joined during the race reporting and then leaving. The joiners neither vote nor close the match; the
    /// race's deadline does, 60 s after the order first moved, with the unlisted racers placed last.
    #[test]
    fn late_joiners_are_ignored_and_short_lists_end_at_the_race_deadline() {
        let store = Arc::new(Store::memory());
        let map: Vec<(i64, i64)> = (0..14).map(|i| (i, i + 1)).collect();   // ussids 1..=14 at index 0..=13
        for (i, u) in &map {
            store.note_member(*u as u32, &format!("racer{i}"));
        }
        let mut r = Referee::new("lobby-8a153a60");
        r.rated = true;
        r.store = Some(store.clone());
        let req = request(14, &map).with("mode", Value::str("normal")).with("rating_enabled", Value::Bool(true));
        let members: Vec<u32> = (1..=14).collect();
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &members, 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        let at = |t: f64| (t as u64, t);
        // racers list the first finishers only
        for (u, list, t) in [(3u32, &[9i64, 7][..], 100.0), (9, &[9, 7][..], 101.0), (12, &[9, 7, 8][..], 102.0)] {
            let (now, mono) = at(t);
            let v = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(list), &[], now, mono).unwrap();
            assert_eq!(status(&v), 0);
        }
        // six joiners (ussids 19..=24, in no ussid_map) report a longer list: ignored, no vote for index 4
        for u in 19..=24u32 {
            let (now, mono) = at(103.0);
            assert!(r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&[9, 7, 8, 4]), &[], now, mono).is_none(), "{u}");
        }
        // ...then leave in a burst: nobody of the match is retired, nothing is published, the match stays open
        for u in 19..=24u32 {
            assert!(r.retire(u, 140, 140.0).is_empty(), "{u}");
        }
        assert!(r.in_event());
        // a racer who leaves still retires (index 13, ussid 14)
        let v = r.retire(14, 150, 150.0);
        assert_eq!((v.len(), status(&v[0])), (1, 0));
        // the order first moved at 100: open until 160 (the race's deadline, before the idle one at 102 + 60)
        assert!(r.tick(159, 159.9).is_empty());
        let v = r.tick(160, 160.0);
        assert_eq!((v.len(), status(&v[0])), (1, 1));
        assert!(!r.in_event());
        let order = v[0].doc.fields.get("result").map(Value::int_list).unwrap();
        assert_eq!(order, tail(&[9, 7, 8, 13]), "listed, the one who left, then the unlisted by index");
        let ratings = v[0].doc.fields.get("ratings").and_then(Value::entries).unwrap();
        assert_eq!(ratings.0.len(), 14, "only the racers are rated: {ratings:?}");
        assert!(ratings.get("19").is_none());
        assert!(rating(ratings, "10") > vr::START, "index 9 won");
        assert!(rating(ratings, "5") < vr::START, "index 4, listed only by joiners, is not placed by them");
        // final: later reports and leavers change nothing
        assert!(r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[9, 7, 8, 0]), &[], 170, 170.0).is_none());
        assert!(r.tick(300, 300.0).is_empty());
    }

    /// The idle clock starts at the first listed player: empty reports at the start never end a match, and every new
    /// finisher pushes the deadline back. Knockout and battle wait longer.
    #[test]
    fn the_idle_deadline_counts_from_the_last_move_of_the_order() {
        // a race: 60 s after its first listed racer (600), before 630 + 60; the others: 150 s after the last move
        for (mode, deadline) in [("normal", 600.0 + FINAL_SECS_RACE), ("survival", 630.0 + IDLE_SECS_OTHER),
                                 ("battle", 630.0 + IDLE_SECS_OTHER)] {
            let mut r = Referee::new("lobby-i");
            let req = request(3, &[(0, 1), (1, 2), (2, 3)]).with("mode", Value::str(mode));
            let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &[1, 2, 3], 0, 0.0).unwrap().doc.name;
            let id = id.rsplit('/').next().unwrap().to_owned();
            r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[]), &[], 1, 1.0).unwrap();
            assert!(r.tick(500, 500.0).is_empty(), "{mode}: nobody listed yet");
            r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[2]), &[], 600, 600.0).unwrap();
            r.on_write(&format!("{REPORT}{id}/User/3"), &report(&[2, 0]), &[], 630, 630.0).unwrap();
            // the same list again moves nothing
            r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[2, 0]), &[], 650, 650.0).unwrap();
            assert!(r.tick(629, deadline - 0.5).is_empty(), "{mode}");
            let v = r.tick(700, deadline);
            assert_eq!(status(&v[0]), 1, "{mode}");
            assert_eq!(v[0].doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[2, 0, 1]), "{mode}");
        }
    }

    /// The line of a result published final: counts only, and whether the lists were complete or a deadline ended it.
    #[test]
    fn a_final_result_is_logged_with_its_counts() {
        let mut r = Referee::new("lobby-l");
        // three entries sent, one of them no member of the lobby (dropped)
        let req = request(2, &[(0, 1), (1, 2), (2, 99)]).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &[1, 2], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[1, 0]), &[], 1, 1.0).unwrap();
        let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[1, 0]), &[], 2, 2.0).unwrap();
        assert_eq!(status(&v), 1);
        let m = r.matches.values().next().unwrap();
        assert_eq!(m.final_line(), "referee: match k: final (normal), 24 listed, total_player_count 2, mapped 2 of 3 sent, \
                                    2 reporter(s), 0 retired, full list");
        // a short list ended by the race's deadline: every index below the count listed
        let mut r = Referee::new("lobby-l2");
        let req = request(24, &[(0, 1), (1, 2), (2, 3)]).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k2", &req, &[1, 2, 3], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[2]), &[], 1, 1.0).unwrap();
        assert_eq!(r.tick(61, 61.0).len(), 1);
        let m = r.matches.values().next().unwrap();
        assert!(m.final_line().ends_with("24 listed, total_player_count 24, mapped 3 of 3 sent, 1 reporter(s), 0 retired, deadline"),
                "{}", m.final_line());
    }

    /// The tail of every final: each slot of the game's 24 nobody listed, by index.
    fn tail(listed: &[i64]) -> Vec<i64> {
        let mut want = listed.to_vec();
        want.extend((0..24).filter(|i| !listed.contains(i)));
        want
    }

    /// Live 2026-12-15: the game's `users` and `ussid_map` come from the same table, so a short map has short users
    /// too. A later request maps its writer (a racer of the lobby when the match opened), or another racer once two
    /// writers agree on the pair; that racer is then listed and rated, but never waited for. Never a late joiner, a
    /// moved index, a second index, or one writer's word for another racer.
    #[test]
    fn a_racer_mapped_by_a_later_request_is_listed() {
        let mut r = Referee::new("lobby-m");
        let first = request(4, &[(0, 1), (1, 2)]).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &first, &[1, 2, 3, 4], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        let later = |r: &mut Referee, writer: u32, map: &[(i64, i64)], members: &[u32]| {
            assert!(r.on_write(&format!("docs/@@RefereeRequest/{writer}/Request/k"), &request(4, map), members, 6, 6.0).is_none());
        };
        let now = [1, 2, 3, 4, 9];
        later(&mut r, 9, &[(3, 9)], &now);                     // a late joiner (6 s after the start): not in the roster
        later(&mut r, 2, &[(0, 2), (4, 2)], &now);             // a moved index, a second index
        later(&mut r, 1, &[(3, 4)], &now);                     // one writer's word for racer 4: not yet
        let seats = |r: &Referee| r.matches.values().next().unwrap().seat_of.iter().map(|(&i, &u)| (i, u)).collect::<Vec<_>>();
        assert_eq!(seats(&r), vec![(0, 1), (1, 2)]);
        later(&mut r, 3, &[(0, 1), (1, 2), (2, 3)], &now);     // racer 3's own entry
        later(&mut r, 1, &[(3, 4)], &now);                     // the same writer again: still one word
        assert_eq!(seats(&r), vec![(0, 1), (1, 2), (2, 3)]);
        later(&mut r, 2, &[(3, 4)], &now);                     // a second writer: taken
        assert_eq!(seats(&r), vec![(0, 1), (1, 2), (2, 3), (3, 4)]);
        assert!(!r.matches.values().next().unwrap().final_, "a merge never makes a result final");
        // every racer who wrote the request reports (racer 4 wrote none: listed and rated, not waited for)
        for (u, t) in [(1u32, 10.0), (2, 11.0)] {
            let v = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&[2, 0, 1, 3]), &[], t as u64, t).unwrap();
            assert_eq!(status(&v), 0, "{u}");
        }
        let v = r.on_write(&format!("{REPORT}{id}/User/3"), &report(&[2, 0, 1, 3]), &[], 12, 12.0).unwrap();
        assert_eq!(status(&v), 1);
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[2, 0, 1, 3]));
        let ratings = v.doc.fields.get("ratings").and_then(Value::entries).unwrap();
        assert!(ratings.get("3").is_some() && ratings.get("4").is_some() && ratings.get("9").is_none());
        // a late report of the joiner: none of the match
        assert!(r.on_write(&format!("{REPORT}{id}/User/9"), &report(&[0]), &[], 14, 14.0).is_none());
    }

    /// An index claimed by a later request for two racers (each claiming it, or two writers for another racer) is
    /// nobody's: no seat, no rating, its holder takes no later seat; it is still listed by the votes.
    #[test]
    fn a_later_seat_claimed_twice_is_unseated() {
        for second in ["own", "vouched"] {
            let mut r = Referee::new("lobby-c");
            let first = request(3, &[(0, 1)]).with("mode", Value::str("normal"));
            r.on_write("docs/@@RefereeRequest/1/Request/k", &first, &[1, 2, 3], 0, 0.0).unwrap();
            let later = |r: &mut Referee, writer: u32, map: &[(i64, i64)]| {
                r.on_write(&format!("docs/@@RefereeRequest/{writer}/Request/k"), &request(3, map), &[1, 2, 3], 1, 1.0);
            };
            later(&mut r, 2, &[(1, 2)]);
            assert_eq!(r.matches.values().next().unwrap().seat_of.get(&1), Some(&2));
            if second == "own" {
                later(&mut r, 3, &[(1, 3)]);
            } else {
                later(&mut r, 1, &[(1, 3)]);
                later(&mut r, 3, &[(1, 3)]);   // its own claim, and the second word
            }
            let m = r.matches.values().next().unwrap();
            assert_eq!(m.seat_of.get(&1), None, "{second}");
            assert!(!m.players.contains(&2), "{second}");
            later(&mut r, 2, &[(2, 2)]);
            assert_eq!(r.matches.values().next().unwrap().seat_of.len(), 1, "{second}: no seat again");
        }
    }

    /// A racer the map leaves out (a CPU, or a seat no request mapped) is listed where the votes put it once a report
    /// names it, without a seat (no rating, no vote), and is never waited for.
    #[test]
    fn an_unmapped_reported_racer_is_listed() {
        let mut r = Referee::new("lobby-u2");
        let req = request(5, &[(0, 1), (1, 2)]).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &[1, 2], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        let v = r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[3, 0, 4, 1]), &[], 10, 10.0).unwrap();
        assert_eq!(status(&v), 0);
        let v = r.on_write(&format!("{REPORT}{id}/User/2"), &report(&[3, 0, 4, 1]), &[], 11, 11.0).unwrap();
        assert_eq!(status(&v), 1, "both seats listed and reported");
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[3, 0, 4, 1]));
        assert_eq!(v.doc.fields.get("ratings").and_then(Value::entries).unwrap().0.len(), 2);
    }

    /// Every final lists all 24 slots, public or room: an index left out holds every device whose race-player mask has
    /// it until the game's error, an index that is not one of its racers is harmless.
    #[test]
    fn every_final_lists_all_24() {
        let members: Vec<u32> = (1..=11).collect();
        let map: Vec<(i64, i64)> = (0..11).map(|i| (i, i + 1)).collect();
        for public in [true, false] {
            let mut r = Referee::new("lobby-p");
            r.rated = public;
            let req = request(24, &map[..4]).with("mode", Value::str("normal"));
            let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &members, 0, 0.0).unwrap().doc.name;
            let id = id.rsplit('/').next().unwrap().to_owned();
            r.on_write(&format!("{REPORT}{id}/User/1"), &report(&[2, 0]), &[], 1, 1.0).unwrap();
            assert!(r.tick(60, 60.0).is_empty(), "seats 1 and 3 unlisted");
            let v = r.tick(61, 61.0);
            assert_eq!(v[0].doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[2, 0, 1, 3]), "public {public}");
        }
        // a room of 3 humans: final once they are listed, the CPUs reported in vote order, the rest by index
        let mut r = Referee::new("room-3");
        let req = request(24, &[(0, 1), (1, 2), (2, 3)]).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &[1, 2, 3], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        let mut last = None;
        for u in 1..=3u32 {
            last = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&[5, 1, 0, 9, 2]), &[], 1, 1.0 + f64::from(u));
        }
        let v = last.unwrap();
        assert_eq!(status(&v), 1);
        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&[5, 1, 0, 9, 2]));
        assert_eq!(v.doc.fields.get("ratings").and_then(Value::entries).unwrap().0.len(), 3);
    }

    /// A public match waits only on its seats: a member of the lobby who is not racing, `total_player_count` past
    /// the map, or a full map change nothing; and a battle with a short map ends as soon as its seats reported.
    #[test]
    fn a_public_race_waits_only_on_its_seats() {
        for (mode, total, members, seats) in [("normal", 24, 4u32, 3i64), ("normal", 12, 12, 12), ("battle", 24, 2, 2)] {
            let mut r = Referee::new("lobby-f");
            r.rated = true;
            let map: Vec<(i64, i64)> = (0..seats).map(|i| (i, i + 1)).collect();
            let members: Vec<u32> = (1..=members).collect();
            let req = request(total, &map).with("mode", Value::str(mode));
            let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &members, 0, 0.0).unwrap().doc.name;
            let id = id.rsplit('/').next().unwrap().to_owned();
            let order: Vec<i64> = (0..seats).rev().collect();
            for u in 1..=seats as u32 {
                let v = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&order), &[], 1, 1.0 + f64::from(u)).unwrap();
                assert_eq!(status(&v), i64::from(u == seats as u32), "{mode} {total} {seats}: {u}");
                if u == seats as u32 {
                    assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&order));
                }
            }
        }
    }

    /// A public race of 11 whose first map has 3 seats: every racer writes the request, so the result waits until 11
    /// are listed and every writer reported, or the race's deadline; a member who is not racing writes nothing and
    /// delays nothing.
    #[test]
    fn a_race_waits_for_every_racer_that_wrote_the_request() {
        for full in [true, false] {
            let mut r = Referee::new("lobby-w");
            r.rated = true;
            let members: Vec<u32> = (1..=12).collect();   // 12 is in the lobby, not racing
            let req = request(24, &[(0, 1), (1, 2), (2, 3)]).with("mode", Value::str("normal"));
            let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &members, 0, 0.0).unwrap().doc.name;
            let id = id.rsplit('/').next().unwrap().to_owned();
            for w in 2..=11u32 {
                assert!(r.on_write(&format!("docs/@@RefereeRequest/{w}/Request/k"), &req, &members, 0, 0.5).is_none());
            }
            // the three seats finish first: 3 listed of 11 racers, still open
            for u in 1..=3u32 {
                let v = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&[0, 1, 2]), &[], 10, 10.0).unwrap();
                assert_eq!(status(&v), 0, "{full}: {u}");
            }
            assert!(r.tick(20, 20.0).is_empty(), "{full}: past the grace, 8 racers unlisted");
            if full {
                let all: Vec<i64> = (0..11).collect();
                for u in 1..=11u32 {
                    let v = r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&all), &[], 30, 30.0).unwrap();
                    assert_eq!(status(&v), i64::from(u == 11), "{full}: {u}");
                    if u == 11 {
                        assert_eq!(v.doc.fields.get("result").map(Value::int_list).unwrap(), tail(&all));
                    }
                }
            } else {
                assert!(r.tick(69, 69.9).is_empty());
                let v = r.tick(70, 70.0);
                assert_eq!(status(&v[0]), 1, "the race's deadline");
            }
        }
    }

    /// A member seated at the race's start whose own request comes within seconds of the first is one of the race.
    #[test]
    fn a_racer_seated_at_the_start_joins_the_roster() {
        let mut r = Referee::new("lobby-s");
        r.rated = true;
        let req = request(24, &[(0, 1), (1, 2)]).with("mode", Value::str("normal"));
        let id = r.on_write("docs/@@RefereeRequest/1/Request/k", &req, &[1, 2], 0, 0.0).unwrap().doc.name;
        let id = id.rsplit('/').next().unwrap().to_owned();
        let own = request(24, &[(0, 1), (1, 2), (2, 3)]);
        assert!(r.on_write("docs/@@RefereeRequest/3/Request/k", &own, &[1, 2, 3], 1, 1.0).is_none());
        let m = r.matches.values().next().unwrap();
        assert_eq!((m.seat_of.len(), m.players.len()), (3, 3));
        for u in 1..=3u32 {
            r.on_write(&format!("{REPORT}{id}/User/{u}"), &report(&[2, 1, 0]), &[], 2, 2.0);
        }
        let m = r.matches.values().next().unwrap();
        assert!(m.final_ && m.ratings.as_ref().unwrap().contains_key(&3));
    }
    #[test]
    fn consensus_by_pairs() {
        let r = |lists: &[(u32, usize, &[i64])]| {
            consensus(&lists.iter().map(|(u, t, l)| (*u, (*t, l.to_vec()))).collect())
        };
        assert_eq!(r(&[]), (vec![], false));
        assert_eq!(r(&[(1, 0, &[2, 0, 1])]), (vec![2, 0, 1], false));
        // 2 against 1: the majority wins every pair
        assert_eq!(r(&[(1, 0, &[1, 0, 2]), (2, 1, &[0, 1, 2]), (3, 2, &[0, 1, 2])]), (vec![0, 1, 2], true));
        // 1 against 1: a tie, by race-player index whoever reported first
        assert_eq!(r(&[(1, 0, &[1, 0]), (2, 1, &[0, 1])]), (vec![0, 1], true));
        assert_eq!(r(&[(1, 1, &[1, 0]), (2, 0, &[0, 1])]), (vec![0, 1], true));
        // one inserted earlier on one device (live): everyone else keeps the agreed order around it
        let (order, _) = r(&[(1, 0, &[0, 3, 7, 1, 4, 6, 10]), (2, 1, &[0, 3, 7, 11, 1, 4, 6, 10, 2, 5])]);
        assert_eq!(&order[..3], &[0, 3, 7]);
        assert_eq!(&order[order.len() - 2..], &[2, 5]);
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
