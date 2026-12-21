// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
//! Every player's VR, kept in a SQLite file of this game's own (`vr.db`, next to the lobby's `server.toml`).
//!
//! What the game knows of a rating (1.9.0 code, `0x21333e0` / `0x21334a0`): a raw value (`Rating`, kept between 500
//! and 3500) and a coefficient (`RatingCoefficient`, 0..1); those getters give `floor(raw * coefficient * 3)`, and the
//! VR the game puts on screen is 3000 more ([`shown`]). The server owns the
//! raw value: the final referee result carries it in `ratings`, and the game takes it as is. The coefficient is a
//! newcomer's ramp the game raises by itself after each race while it is below 1; here it is always 1.0, so the game
//! never changes it and both sides show the same number.
//!
//! The rows live in memory: a profile read never waits for the disk. A change goes to the file on a thread of its own.

use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::mpsc::{self, Receiver, Sender};
use std::sync::Mutex;
use std::thread::JoinHandle;

use rusqlite::{params, Connection};

/// A new player's raw rating: the value this server has always answered (VR 7500 as the game shows it).
pub const START: f64 = 1500.0;
/// The game's own bounds of a raw rating (`0x21333e0`: below 500 reads 500, above 3500 reads 3500).
pub const MIN: f64 = 500.0;
pub const MAX: f64 = 3500.0;
/// The coefficient every profile and result carries.
pub const COEFFICIENT: f64 = 1.0;
/// Raw points a player wins against a field of equals by beating all of them (VR 48 as shown).
pub const K: f64 = 32.0;
/// Raw points between two players for which the better one is expected to win 10 times in 11.
pub const SCALE: f64 = 400.0;

/// The rating scopes of the profile documents (`@@drppr_ga_scopes/<scope>/...`), as the game names them (1.9.0 table
/// `0x2d98174`): the same words as a referee request's `mode`.
pub const SCOPES: [&str; 3] = ["normal", "battle", "survival"];
/// The scopes a match changes. A race's result lists the finish order; whether battle and knockout list theirs
/// winner first or (as elimination order) loser first is not known yet, so they are kept but never changed.
pub const RATED_SCOPES: [&str; 1] = ["normal"];

/// What the game puts on screen above the rating getters' value.
pub const SHOWN_BASE: i64 = 3000;

/// The rating getters' value for a raw rating, `floor(raw * coefficient * 3)`: what a profile's `RatingDisplay` says.
pub fn display(rating: f64) -> i64 {
    (rating * COEFFICIENT * 3.0).floor() as i64
}

/// The VR the game shows for a raw rating: [`SHOWN_BASE`] + [`display`]. Seen live on 2026-12-21: in a lobby, 4 of 4
/// players whose rating was known showed exactly this (1471.508 shows 7414), and the online menu, which reads no
/// rating, shows 3000. This is the VR everything outside the game shows (`vr.db`'s `vr` column).
pub fn shown(rating: f64) -> i64 {
    SHOWN_BASE + display(rating)
}

/// One player's rating in one scope.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Rating {
    pub rating: f64,
    pub races: i64,
    pub updated: u64,
}

impl Default for Rating {
    fn default() -> Self {
        Self { rating: START, races: 0, updated: 0 }
    }
}

/// `@@drppr_ga_scopes/<scope>/@@drppr_ga_users/<user>/@@drppr_ga_profiles/Data` (wherever it starts) as its scope and
/// user id. Only the three known scopes and a plain user id are taken.
pub fn profile_of(name: &str) -> Option<(&'static str, &str)> {
    let rest = &name[name.find("@@drppr_ga_scopes/")? + "@@drppr_ga_scopes/".len()..];
    let parts: Vec<&str> = rest.split('/').collect();
    let [scope, "@@drppr_ga_users", user, "@@drppr_ga_profiles", "Data"] = parts[..] else { return None };
    let scope = SCOPES.iter().copied().find(|s| *s == scope)?;
    plain_id(user).then_some((scope, user))
}

fn plain_id(user: &str) -> bool {
    (1..=64).contains(&user.len()) && user.chars().all(|c| c.is_ascii_alphanumeric() || "-_.".contains(c))
}

/// New raw ratings after a match: `players` = (rating, place), place 0 the best, equal places a tie. Each pair of
/// players is an Elo game (`SCALE`) the better placed one won; a player's change is `K` times its average result
/// against the others minus its expected one, kept within the game's bounds.
pub fn elo(players: &[(f64, usize)]) -> Vec<f64> {
    let ratings: Vec<f64> = players.iter().map(|p| p.0).collect();
    elo_scores(&ratings, |i, j| match players[i].1.cmp(&players[j].1) {
        std::cmp::Ordering::Less => 1.0,
        std::cmp::Ordering::Equal => 0.5,
        std::cmp::Ordering::Greater => 0.0,
    })
}

/// [`elo`] with each pair's result given: `score(i, j)` = 1 when i beat j, 0.5 a tie, 0 a loss (and
/// `score(j, i) = 1 - score(i, j)`).
pub fn elo_scores(ratings: &[f64], score: impl Fn(usize, usize) -> f64) -> Vec<f64> {
    let n = ratings.len();
    if n < 2 {
        return ratings.to_vec();
    }
    (0..n)
        .map(|i| {
            let r = ratings[i];
            let sum: f64 = (0..n)
                .filter(|&j| j != i)
                .map(|j| score(i, j) - 1.0 / (1.0 + 10f64.powf((ratings[j] - r) / SCALE)))
                .sum();
            (r + K * sum / (n - 1) as f64).clamp(MIN, MAX)
        })
        .collect()
}

/// The ratings file of `server <args>` (`args` without the program): `<PREFIX>_VR_DB` when set, else `vr.db` beside the
/// `server.toml` its lobby reads: `server lobby [config]`'s, or the data folder's (`--data`, `<PREFIX>_DATA`, else
/// `<id>-data` beside the program) for `server host` and no arguments. None: a command without a lobby.
pub fn file_for(args: &[String], env: impl Fn(&str) -> Option<String>, program_dir: Option<&Path>) -> Option<PathBuf> {
    let p = crate::PRODUCT;
    let var = |k: &str| env(&p.env(k)).filter(|v| !v.trim().is_empty());
    let cmd = args.first().map(String::as_str);
    if !matches!(cmd, None | Some("host") | Some("lobby")) {
        return None;
    }
    if let Some(file) = var("VR_DB") {
        return Some(PathBuf::from(file));
    }
    if cmd == Some("lobby") {
        let config = Path::new(args.get(1).map_or("config/server.toml", String::as_str));
        return Some(config.parent().unwrap_or(Path::new("")).join("vr.db"));
    }
    let flag = args.iter().position(|a| a == "--data").and_then(|i| args.get(i + 1)).cloned();
    let data = flag.or_else(|| var("DATA")).map(PathBuf::from).or_else(|| program_dir.map(|d| d.join(format!("{}-data", p.id))))?;
    Some(data.join("vr.db"))
}

/// The ratings of `server <args>`: its file ([`file_for`]), or memory only for a command without a lobby or when the
/// file cannot be opened (said on stderr).
pub fn for_command(args: &[String]) -> Store {
    let program_dir = std::env::current_exe().ok().and_then(|e| e.parent().map(Path::to_owned));
    let Some(file) = file_for(args, |k| std::env::var(k).ok(), program_dir.as_deref()) else { return Store::memory() };
    if let Some(dir) = file.parent().filter(|d| !d.as_os_str().is_empty()) {
        let _ = std::fs::create_dir_all(dir);
    }
    match Store::open(&file) {
        Ok(s) => {
            eprintln!("{} lobby: VR of {} player profile(s) in {}", crate::PRODUCT.id, s.rows.lock().unwrap().len(), file.display());
            s
        }
        Err(e) => {
            // under systemd (JOURNAL_STREAM) "<3>" makes the line an error in the journal, so a check can find it
            let level = if std::env::var_os("JOURNAL_STREAM").is_some() { "<3>" } else { "" };
            eprintln!("{level}ERROR vr store: memory only: {} cannot be opened ({e}); every player's VR is lost when the server stops",
                      file.display());
            Store::memory()
        }
    }
}

type Key = (String, &'static str);

enum Job {
    Save(String, &'static str, Rating),
    /// Answered once every change sent before it is on disk.
    Flush(Sender<()>),
}

/// The ratings of every player, and who is who.
pub struct Store {
    rows: Mutex<HashMap<Key, Rating>>,
    /// Member numbers (ussids) of the lobby and the user ids they stand for. A number is a user's for the lobby's life.
    ussids: Mutex<HashMap<u32, String>>,
    writer: Mutex<Option<(Sender<Job>, JoinHandle<()>)>>,
    path: Option<PathBuf>,
}

impl std::fmt::Debug for Store {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Store").field("path", &self.path).finish_non_exhaustive()
    }
}

const SCHEMA: &str = "
CREATE TABLE IF NOT EXISTS vr (
    user       TEXT    NOT NULL,  -- the player's user id, as in its profile documents' names
    scope      TEXT    NOT NULL,  -- normal | battle | survival
    rating     REAL    NOT NULL,  -- the game's raw Rating (500..3500)
    vr         INTEGER NOT NULL,  -- the VR the game shows: 3000 + floor(rating * 3)
    race_count INTEGER NOT NULL,  -- rated matches played in this scope
    updated    INTEGER NOT NULL,  -- seconds since 1970
    PRIMARY KEY (user, scope)
);";

impl Store {
    /// Ratings kept only while the server runs.
    pub fn memory() -> Self {
        Self { rows: Mutex::default(), ussids: Mutex::default(), writer: Mutex::new(None), path: None }
    }

    /// The ratings in the file `path` (made when missing), loaded whole.
    pub fn open(path: &Path) -> Result<Self, String> {
        Self::load(path).map_err(|e| format!("{}: {e}", path.display()))
    }

    fn load(path: &Path) -> Result<Self, Box<dyn std::error::Error>> {
        let db = Connection::open(path)?;
        db.pragma_update(None, "journal_mode", "WAL")?;
        db.pragma_update(None, "synchronous", "NORMAL")?;
        db.execute_batch(SCHEMA)?;
        // Rows written before 2026-12-21 say floor(rating * 3), 3000 below the game: every `vr` becomes shown().
        let fixed = db.execute(
            "UPDATE vr SET vr = ?1 + CAST(rating * 3 AS INTEGER) WHERE vr != ?1 + CAST(rating * 3 AS INTEGER)",
            params![SHOWN_BASE],
        )?;
        if fixed > 0 {
            eprintln!("vr: {fixed} row(s) of {} now show the game's VR (3000 + 3 x rating)", path.display());
        }
        let mut rows = HashMap::new();
        {
            let mut q = db.prepare("SELECT user, scope, rating, race_count, updated FROM vr")?;
            let it = q.query_map([], |r| {
                Ok((r.get::<_, String>(0)?, r.get::<_, String>(1)?, r.get::<_, f64>(2)?, r.get::<_, i64>(3)?, r.get::<_, i64>(4)?))
            })?;
            for row in it {
                let (user, scope, rating, races, updated) = row?;
                if let Some(scope) = SCOPES.iter().copied().find(|s| *s == scope) {
                    rows.insert((user, scope), Rating { rating, races, updated: updated.max(0) as u64 });
                }
            }
        }
        let (tx, rx) = mpsc::channel();
        let handle = std::thread::Builder::new().name("vr-writer".into()).spawn(move || write_loop(db, rx))?;
        Ok(Self { rows: Mutex::new(rows), ussids: Mutex::default(), writer: Mutex::new(Some((tx, handle))), path: Some(path.to_owned()) })
    }

    /// Where the ratings are kept (none: memory only).
    pub fn path(&self) -> Option<&Path> {
        self.path.as_deref()
    }

    /// `user`'s rating in `scope` (a new player's when it has none).
    pub fn get(&self, user: &str, scope: &'static str) -> Rating {
        self.rows.lock().unwrap().get(&(user.to_owned(), scope)).copied().unwrap_or_default()
    }

    /// Whether `user` has a rating of its own in `scope` (not a new player's default).
    pub fn has(&self, user: &str, scope: &'static str) -> bool {
        self.rows.lock().unwrap().contains_key(&(user.to_owned(), scope))
    }

    /// Keep `user`'s new rating in `scope`; it reaches the file soon after.
    pub fn set(&self, user: &str, scope: &'static str, rating: Rating) {
        self.rows.lock().unwrap().insert((user.to_owned(), scope), rating);
        if let Some((tx, _)) = self.writer.lock().unwrap().as_ref() {
            let _ = tx.send(Job::Save(user.to_owned(), scope, rating));
        }
    }

    /// Wait until every change so far is in the file.
    pub fn flush(&self) {
        let (done, wait) = mpsc::channel();
        if let Some((tx, _)) = self.writer.lock().unwrap().as_ref() {
            if tx.send(Job::Flush(done)).is_ok() {
                let _ = wait.recv();
            }
        }
    }

    /// The member number `ussid` stands for the user `user`.
    pub fn note_member(&self, ussid: u32, user: &str) {
        let mut map = self.ussids.lock().unwrap();
        if map.get(&ussid).map(String::as_str) != Some(user) {
            map.insert(ussid, user.to_owned());
        }
    }

    /// The user a member number stands for, when one wrote under it.
    pub fn user_of(&self, ussid: u32) -> Option<String> {
        self.ussids.lock().unwrap().get(&ussid).cloned()
    }
}

impl Drop for Store {
    fn drop(&mut self) {
        if let Some((tx, handle)) = self.writer.get_mut().unwrap().take() {
            drop(tx);
            let _ = handle.join();
        }
    }
}

fn write_loop(mut db: Connection, rx: Receiver<Job>) {
    let save = |db: &mut Connection, rows: &[(String, &'static str, Rating)]| -> rusqlite::Result<()> {
        let tx = db.transaction()?;
        {
            let mut q = tx.prepare_cached(
                "INSERT INTO vr (user, scope, rating, vr, race_count, updated) VALUES (?1, ?2, ?3, ?4, ?5, ?6)
                 ON CONFLICT (user, scope) DO UPDATE SET rating = ?3, vr = ?4, race_count = ?5, updated = ?6",
            )?;
            for (user, scope, r) in rows {
                q.execute(params![user, scope, r.rating, shown(r.rating), r.races, r.updated as i64])?;
            }
        }
        tx.commit()
    };
    // Whatever waits is written in one transaction.
    while let Ok(first) = rx.recv() {
        let (mut rows, mut flushes) = (Vec::new(), Vec::new());
        for job in std::iter::once(first).chain(rx.try_iter()) {
            match job {
                Job::Save(user, scope, r) => rows.push((user, scope, r)),
                Job::Flush(done) => flushes.push(done),
            }
        }
        if !rows.is_empty() {
            if let Err(e) = save(&mut db, &rows) {
                eprintln!("vr: {} rating(s) not saved: {e}", rows.len());
            }
        }
        for done in flushes {
            let _ = done.send(());
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn profile_names() {
        let uid = "0f4c3a3e-5b7e-5d43-9a0c-111111111111";
        let name = format!("@@drppr_ga_scopes/battle/@@drppr_ga_users/{uid}/@@drppr_ga_profiles/Data");
        assert_eq!(profile_of(&name), Some(("battle", uid)));
        assert_eq!(profile_of(&format!("docs/{name}")), Some(("battle", uid)));
        for bad in [
            format!("@@drppr_ga_scopes/clutch/@@drppr_ga_users/{uid}/@@drppr_ga_profiles/Data"),
            format!("@@drppr_ga_scopes/normal/@@drppr_ga_users/{uid}/@@drppr_ga_profiles/x"),
            "@@drppr_ga_scopes/normal/@@drppr_ga_users/a b/@@drppr_ga_profiles/Data".into(),
            "@@drppr_ga_scopes/normal/@@drppr_ga_users//@@drppr_ga_profiles/Data".into(),
            "n".into(),
        ] {
            assert_eq!(profile_of(&bad), None, "{bad}");
        }
    }

    #[test]
    fn elo_moves_the_field() {
        // Equals: the winner of four takes K/2, the last loses as much, the middle two less.
        let out = elo(&[(1500.0, 0), (1500.0, 1), (1500.0, 2), (1500.0, 3)]);
        assert!((out[0] - 1516.0).abs() < 1e-9 && (out[3] - 1484.0).abs() < 1e-9, "{out:?}");
        assert!(out[1] > 1500.0 && out[2] < 1500.0);
        assert!((out.iter().sum::<f64>() - 6000.0).abs() < 1e-9, "zero-sum");
        // An upset pays more than a win that was expected.
        let upset = elo(&[(1200.0, 0), (2000.0, 1)]);
        let expected = elo(&[(2000.0, 0), (1200.0, 1)]);
        assert!(upset[0] - 1200.0 > expected[0] - 2000.0);
        // Ties share; bounds hold; one player alone keeps its rating.
        let tie = elo(&[(1500.0, 1), (1500.0, 1)]);
        assert_eq!(tie, vec![1500.0, 1500.0]);
        assert_eq!(elo(&[(MIN, 1), (MAX, 0)]), vec![MIN, MAX]);
        assert_eq!(elo(&[(1700.0, 0)]), vec![1700.0]);
        assert_eq!((display(START), shown(START)), (4500, 7500));
        assert_eq!((display(1471.508), shown(1471.508)), (4414, 7414), "as seen live");
    }

    /// A file of before 2026-12-21 says floor(rating * 3) in `vr`: opening it makes every row the game's VR.
    #[test]
    fn an_older_file_shows_the_game_s_vr() {
        let dir = std::env::temp_dir().join(format!("mkwmp-vr-test-{}-{}", std::process::id(), line!()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("vr.db");
        let _ = std::fs::remove_file(&path);
        {
            let db = Connection::open(&path).unwrap();
            db.execute_batch(SCHEMA).unwrap();
            db.execute("INSERT INTO vr VALUES ('u1', 'normal', 1471.508, 4414, 25, 1), ('u2', 'battle', 1500.0, 4500, 0, 1)", []).unwrap();
        }
        let s = Store::open(&path).unwrap();
        assert_eq!(s.get("u1", "normal").rating, 1471.508, "the rating itself is unchanged");
        assert!(s.has("u1", "normal") && !s.has("u1", "battle"));
        drop(s);
        let db = Connection::open(&path).unwrap();
        let vrs: Vec<i64> = db.prepare("SELECT vr FROM vr ORDER BY user").unwrap().query_map([], |r| r.get(0)).unwrap().map(Result::unwrap).collect();
        assert_eq!(vrs, vec![7414, 7500]);
        drop(db);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn a_file_keeps_ratings_across_restarts() {
        let dir = std::env::temp_dir().join(format!("mkwmp-vr-test-{}-{}", std::process::id(), line!()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("vr.db");
        let _ = std::fs::remove_file(&path);
        {
            let s = Store::open(&path).unwrap();
            assert_eq!(s.get("u1", "normal"), Rating::default());
            s.set("u1", "normal", Rating { rating: 1516.0, races: 1, updated: 7 });
            s.set("u1", "normal", Rating { rating: 1530.5, races: 2, updated: 8 });
            s.set("u2", "battle", Rating { rating: 1400.0, races: 1, updated: 9 });
            s.flush();
            let db = Connection::open(&path).unwrap();
            let (vr, races): (i64, i64) =
                db.query_row("SELECT vr, race_count FROM vr WHERE user = 'u1' AND scope = 'normal'", [], |r| Ok((r.get(0)?, r.get(1)?))).unwrap();
            assert_eq!((vr, races), (7591, 2));
        }
        let s = Store::open(&path).unwrap();
        assert_eq!(s.get("u1", "normal"), Rating { rating: 1530.5, races: 2, updated: 8 });
        assert_eq!(s.get("u2", "battle").rating, 1400.0);
        assert_eq!(s.get("u2", "normal"), Rating::default());
        drop(s);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn the_file_sits_beside_the_lobby_s_config() {
        let args = |s: &str| s.split_whitespace().map(String::from).collect::<Vec<_>>();
        let none = |_: &str| None;
        let program = Some(Path::new("/opt/x/bin"));
        assert_eq!(file_for(&args("lobby /opt/mkwmp/config/server.toml"), none, program), Some(PathBuf::from("/opt/mkwmp/config/vr.db")));
        assert_eq!(file_for(&args("lobby"), none, program), Some(PathBuf::from("config/vr.db")));
        assert_eq!(file_for(&args(""), none, program), Some(PathBuf::from("/opt/x/bin/mkwmp-data/vr.db")));
        assert_eq!(file_for(&args("host --public-ip 1.2.3.4 --data /d"), none, program), Some(PathBuf::from("/d/vr.db")));
        let data = |k: &str| (k == "MKWMP_DATA").then(|| "/data".to_string());
        assert_eq!(file_for(&args("host"), data, program), Some(PathBuf::from("/data/vr.db")));
        let set = |k: &str| (k == "MKWMP_VR_DB").then(|| "/v/r.db".to_string());
        assert_eq!(file_for(&args("lobby x/server.toml"), set, program), Some(PathBuf::from("/v/r.db")));
        for cmd in ["seat", "identity", "admin list", "keygen"] {
            assert_eq!(file_for(&args(cmd), set, program), None, "{cmd}");
        }
    }

    #[test]
    fn members_stand_for_users() {
        let s = Store::memory();
        assert_eq!(s.user_of(7), None);
        s.note_member(7, "u7");
        assert_eq!(s.user_of(7).as_deref(), Some("u7"));
        s.set("u7", "normal", Rating { rating: 1600.0, races: 1, updated: 1 });
        s.flush(); // no file: nothing to wait for
        assert_eq!(s.get("u7", "normal").rating, 1600.0);
    }
}
