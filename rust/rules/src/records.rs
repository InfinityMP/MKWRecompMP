// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
//! Time-trial records and ghosts, kept by this server (`records.db` and the folder `ghosts/`, beside `vr.db`).
//!
//! The game's flow (research/docs/GHOSTS-1.8.0.md, section 2):
//!
//! ```text
//! upload    Ugcstore IssueUploadUri -> link    HTTPS PUT <link> (the ghost)    Ugcstore CommitDocuments (the ghost's
//!           document users/<id>/publicItems/<x>, fields course, msec, ...)     LeaderboardService RegisterScore
//!           (category TimeAttack, properties with ugc_path)                     LeaderboardService UpdateHolder
//! download  LeaderboardService BrowseLeaderboard / GetScore / FetchRankScore   Ugcstore GetDocument
//!           Ugcstore IssueAttachmentUri -> link    HTTPS GET <link>
//! ```
//!
//! The server's rules: one score per player per leaderboard (its best: a slower one changes nothing), and one ghost per
//! player per course, replaced only by a faster one. The links are this server's own (`/ugc/up/<token>`,
//! `/ugc/dl/<token>` on the ghost port, `mkwmp` crate), random and short-lived; the bytes of an upload wait in memory
//! until the document that names them is committed.
//!
//! The shapes of CommitDocuments, IssueUploadUri's request and FetchRankScore were inferred from the game program and
//! never seen on the wire: [`trace`] (`MKWMP_TRACE_UGC=1`) logs every call of these services whole, request and answer,
//! to settle them. A trace holds player names: never on a public server.

use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

use lobby::code;
use lobby::leaderboard::{self as lb, Browse, Score, Season};
use lobby::value::{Document, Fields, Value};
use lobby::wire::{self, Field, Msg};
use rusqlite::{params, Connection, OptionalExtension};

pub const FETCH_RANK: &str = "/nn.npln.leaderboard.v1.LeaderboardService/FetchRankScore";
pub const ISSUE_UPLOAD: &str = "/nn.npln.ugcstore.v1.Ugcstore/IssueUploadUri";
pub const ISSUE_ATTACHMENT: &str = "/nn.npln.ugcstore.v1.Ugcstore/IssueAttachmentUri";

/// The biggest ghost taken (Nextendo's limit; a ghost is about 200 KB).
pub const MAX_GHOST: usize = 4 << 20;
/// Uploads one player may have open at once, and bytes of open uploads all players together.
const MAX_OPEN_UPLOADS: usize = 3;
const MAX_OPEN_BYTES: usize = 64 << 20;
/// Ghost documents a player may keep (one per course: more than the game has courses).
const MAX_GHOSTS: i64 = 200;
/// How long a link works.
pub const UPLOAD_SECS: u64 = 30 * 60;
pub const DOWNLOAD_SECS: u64 = 15 * 60;
/// Scores one browse returns at most.
const MAX_BROWSE: usize = 100;
/// The one season of every leaderboard: from 2026-01-01 to 2100-01-01.
const SEASON_START: u64 = 1_767_225_600;
const SEASON_END: u64 = 4_102_444_800;

/// Whether the services' calls are logged whole (`MKWMP_TRACE_UGC=1`).
pub fn trace() -> bool {
    std::env::var("MKWMP_TRACE_UGC").is_ok_and(|v| v == "1")
}

/// A protobuf message as text, for the trace: `{1: "text", 2: {3: 7}, 4: 0x0a0b..}`. A field that is printable UTF-8
/// shows as a string, one that reads as a message as one, anything else as hex (the first 64 bytes).
pub fn tree(buf: &[u8]) -> String {
    tree_at(buf, 0).unwrap_or_else(|| hex(buf))
}

fn tree_at(buf: &[u8], depth: usize) -> Option<String> {
    if depth > 12 {
        return None;
    }
    let mut parts = Vec::new();
    for f in wire::fields(buf) {
        let (n, v) = f.ok()?;
        parts.push(match v {
            Field::Varint(v) => format!("{n}: {v}"),
            Field::Fixed64(v) => format!("{n}: {v}u64 ({})", f64::from_bits(v)),
            Field::Fixed32(v) => format!("{n}: {v}u32"),
            Field::Bytes(b) => {
                let text = std::str::from_utf8(b).ok().filter(|s| !s.is_empty() && s.chars().all(|c| !c.is_control()));
                match (text, tree_at(b, depth + 1)) {
                    (Some(s), _) => format!("{n}: {s:?}"),
                    (None, Some(t)) if !b.is_empty() => format!("{n}: {t}"),
                    _ => format!("{n}: {}", hex(b)),
                }
            }
        });
    }
    Some(format!("{{{}}}", parts.join(", ")))
}

fn hex(b: &[u8]) -> String {
    let shown: String = b.iter().take(64).map(|x| format!("{x:02x}")).collect();
    if b.len() > 64 {
        format!("0x{shown}..({} bytes)", b.len())
    } else {
        format!("0x{shown}")
    }
}

/// The part of a leaderboard name that names the board, the same for every way the game writes it:
/// `tenants/<any>/categories/<c>/seasons/<current|1>[/...]` -> `categories/<c>/seasons/1`.
pub fn board_of(name: &str) -> Option<String> {
    let at = name.find("categories/")?;
    let mut parts = name[at..].split('/');
    let (Some("categories"), Some(category), Some("seasons")) = (parts.next(), parts.next(), parts.next()) else {
        // A category without a season (GetCategory).
        let category = name[at + "categories/".len()..].split('/').next().filter(|c| !c.is_empty())?;
        return Some(format!("categories/{category}/seasons/1"));
    };
    (!category.is_empty()).then(|| format!("categories/{category}/seasons/1"))
}

/// A board the server keeps: the time trials'. Every other category (Clutch, ...) is left to the lobby as before.
pub fn kept(board: &str) -> bool {
    board.contains("TimeAttack")
}

/// Lower is better on the time trials' boards (milliseconds); higher on any other.
fn lower_is_better(board: &str) -> bool {
    kept(board)
}

/// The season part of a name (up to `/scoreHolders/` or the end), `current` read as season 1.
fn season_name(name: &str) -> String {
    let season = name.split("/scoreHolders/").next().unwrap_or(name);
    match season.strip_suffix("/current") {
        Some(base) => format!("{base}/1"),
        None => season.to_owned(),
    }
}

/// `users/<id>/publicItems/<x>[/...]`, from wherever it starts in a name.
fn ugc_key(name: &str) -> Option<&str> {
    let at = name.find("users/")?;
    let key = &name[at..];
    key.contains("/publicItems/").then_some(key)
}

/// The owner (user id) of a `users/<id>/...` key.
fn owner_of(key: &str) -> &str {
    key.trim_start_matches("users/").split('/').next().unwrap_or_default()
}

/// The token of a link of ours in any text (`.../ugc/up/<token>` or `/ugc/dl/<token>`).
fn token_in<'a>(text: &'a str, kind: &str) -> Option<&'a str> {
    let at = text.find(&format!("/ugc/{kind}/"))? + 8;
    let t = text[at..].split(['?', '/', '#']).next()?;
    (t.len() == 64 && t.chars().all(|c| c.is_ascii_hexdigit())).then_some(t)
}

fn new_token() -> String {
    format!("{}{}", uuid::Uuid::new_v4().simple(), uuid::Uuid::new_v4().simple())
}

/// What an HTTP request to the ghost port gets.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct HttpReply {
    pub status: u16,
    pub headers: Vec<(String, String)>,
    pub body: Vec<u8>,
}

impl HttpReply {
    fn plain(status: u16, text: &str) -> Self {
        Self { status, headers: vec![("Content-Type".into(), "text/plain".into())], body: text.as_bytes().to_vec() }
    }
    fn stored(len: usize) -> Self {
        Self { status: 200, headers: vec![("x-goog-stored-content-length".into(), len.to_string())], body: Vec::new() }
    }
    /// 308, "more expected", with the bytes kept so far.
    fn partial(len: usize) -> Self {
        let mut headers = vec![];
        if len > 0 {
            headers.push(("Range".into(), format!("bytes=0-{}", len - 1)));
        }
        Self { status: 308, headers, body: Vec::new() }
    }
}

enum Link {
    /// Bytes on their way in, for `user`; `total` once a Content-Range says it.
    Upload { user: String, data: Vec<u8>, total: Option<usize>, expires: u64 },
    /// A stored ghost.
    Download { blob: String, expires: u64 },
}

impl Link {
    fn expires(&self) -> u64 {
        match self {
            Link::Upload { expires, .. } | Link::Download { expires, .. } => *expires,
        }
    }
}

/// A ghost the server keeps.
#[derive(Clone, Debug, PartialEq)]
pub struct Ghost {
    pub name: String,
    pub user: String,
    pub course: String,
    pub msec: i64,
    pub fields: Fields,
    pub blob: Option<String>,
    pub size: i64,
    pub updated: u64,
}

const SCHEMA: &str = "
CREATE TABLE IF NOT EXISTS scores (
    board      TEXT    NOT NULL,  -- categories/<category>/seasons/1
    user       TEXT    NOT NULL,  -- the holder's user id
    value      INTEGER NOT NULL,  -- milliseconds on the time trials' boards
    properties BLOB    NOT NULL,  -- what the game keeps beside the value (a MapValue: course, driver, ugc_path, ...)
    updated    INTEGER NOT NULL,  -- seconds since 1970
    PRIMARY KEY (board, user)
);
CREATE TABLE IF NOT EXISTS holders (
    user         TEXT PRIMARY KEY,
    display_name TEXT    NOT NULL,
    fields       BLOB    NOT NULL,  -- the holder's MapValue (ugc_slot, ...)
    updated      INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS ghosts (
    name    TEXT PRIMARY KEY,   -- users/<id>/publicItems/<x>, as the game named it
    user    TEXT    NOT NULL,   -- who uploaded it
    course  TEXT    NOT NULL,
    msec    INTEGER NOT NULL,
    fields  BLOB    NOT NULL,   -- the document's MapValue
    blob    TEXT,               -- the file in ghosts/ (NULL: a document without bytes)
    size    INTEGER NOT NULL,
    created INTEGER NOT NULL,
    updated INTEGER NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS ghosts_user_course ON ghosts (user, course);";

/// Every record and ghost of this server, and the links it handed out.
pub struct Records {
    db: Mutex<Connection>,
    /// Where ghost files are; None: in memory ([`Records::memory`]).
    dir: Option<PathBuf>,
    blobs: Mutex<HashMap<String, Vec<u8>>>,
    links: Mutex<HashMap<String, Link>>,
    /// `https://<host>:<port>` of the ghost port; None: no port, so no links (IssueUploadUri stays unanswered).
    base: Mutex<Option<String>>,
    trace: bool,
}

impl std::fmt::Debug for Records {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Records").field("dir", &self.dir).finish_non_exhaustive()
    }
}

type Answer = Option<Result<Vec<u8>, (u32, String)>>;

/// gRPC statuses lobby::code does not name.
const RESOURCE_EXHAUSTED: u32 = 8;
const INTERNAL: u32 = 13;

fn refuse(status: u32, why: impl Into<String>) -> Answer {
    Some(Err((status, why.into())))
}

impl Records {
    /// Kept only while the server runs.
    pub fn memory() -> Self {
        let db = Connection::open_in_memory().expect("sqlite in memory");
        db.execute_batch(SCHEMA).expect("schema");
        Self::with(db, None)
    }

    /// The records in `dir/records.db` and the ghosts in `dir/ghosts/` (made when missing).
    pub fn open(dir: &Path) -> Result<Self, String> {
        let file = dir.join("records.db");
        let go = || -> Result<Self, Box<dyn std::error::Error>> {
            std::fs::create_dir_all(dir.join("ghosts"))?;
            let db = Connection::open(&file)?;
            db.pragma_update(None, "journal_mode", "WAL")?;
            db.pragma_update(None, "synchronous", "NORMAL")?;
            db.execute_batch(SCHEMA)?;
            Ok(Self::with(db, Some(dir.join("ghosts"))))
        };
        go().map_err(|e| format!("{}: {e}", file.display()))
    }

    fn with(db: Connection, dir: Option<PathBuf>) -> Self {
        Self {
            db: Mutex::new(db),
            dir,
            blobs: Mutex::default(),
            links: Mutex::default(),
            base: Mutex::new(None),
            trace: trace(),
        }
    }

    /// The records of `server <args>`: beside its `vr.db` ([`crate::vr::file_for`]), or in memory.
    pub fn for_command(args: &[String]) -> Self {
        let program_dir = std::env::current_exe().ok().and_then(|e| e.parent().map(Path::to_owned));
        let Some(vr) = crate::vr::file_for(args, |k| std::env::var(k).ok(), program_dir.as_deref()) else { return Self::memory() };
        let dir = vr.parent().filter(|d| !d.as_os_str().is_empty()).map_or_else(|| PathBuf::from("."), Path::to_owned);
        match Self::open(&dir) {
            Ok(r) => {
                eprintln!("{} lobby: time-trial records and ghosts in {}", crate::PRODUCT.id, dir.display());
                r
            }
            Err(e) => {
                let level = if std::env::var_os("JOURNAL_STREAM").is_some() { "<3>" } else { "" };
                eprintln!("{level}ERROR records: memory only: {e}; every record and ghost is lost when the server stops");
                Self::memory()
            }
        }
    }

    /// Links are handed out under `base` (`https://<host>:<port>`, the ghost port's).
    pub fn set_base(&self, base: &str) {
        *self.base.lock().unwrap() = Some(base.trim_end_matches('/').to_owned());
    }

    fn base(&self) -> Option<String> {
        self.base.lock().unwrap().clone()
    }

    // ---- the game's calls -------------------------------------------------------------------------------------------

    /// The answer to a call of the leaderboard or Ugcstore services, or None: not this module's (the lobby's own answer).
    pub fn call(&self, path: &str, user: &str, name: Option<&str>, body: &[u8], now: f64) -> Answer {
        let now = now as u64;
        let answer = self.answer(path, user, name, body, now);
        if self.trace && answer.is_some() {
            let shown = match &answer {
                Some(Ok(b)) => format!("OK {}", tree(b)),
                Some(Err((s, why))) => format!("status {s} ({why})"),
                None => String::new(),
            };
            eprintln!("ugc trace: {path} from {user}: request {} -> {shown}", tree(body));
        } else if self.trace && (path.contains(".ugcstore.") || path.contains(".leaderboard.")) {
            eprintln!("ugc trace: {path} from {user}: request {} -> left to the lobby", tree(body));
        }
        answer
    }

    fn answer(&self, path: &str, user: &str, name: Option<&str>, body: &[u8], now: u64) -> Answer {
        let file = path.rsplit('/').next().unwrap_or(path);
        let first = || wire::str_field(body, 1).ok().flatten().unwrap_or_default();
        match path {
            lb::GET_CATEGORY | lb::GET_SEASON => {
                let asked = first();
                let board = board_of(&asked).filter(|b| kept(b))?;
                if path == lb::GET_CATEGORY {
                    return Some(Ok(lb::category(&asked, 1, 1)));
                }
                let _ = board;
                let season = Season { name: season_name(&asked), number: 1, start: SEASON_START, end: SEASON_END };
                Some(Ok(season.encode().into_bytes()))
            }
            lb::REGISTER_SCORE => self.register(user, name, body, now),
            lb::BROWSE => {
                let (season, browse) = lb::parse_browse(body)?;
                let board = board_of(&season).filter(|b| kept(b))?;
                let (scores, total) = self.browse(&board, &browse, user);
                Some(Ok(lb::snapshot(&season_name(&season), &scores, total, now)))
            }
            lb::GET_SCORE => {
                let asked = first();
                let board = board_of(&asked).filter(|b| kept(b))?;
                let holder = asked.split("/scoreHolders/").nth(1).map(|h| lobby::users::tail(h)).unwrap_or("current");
                let holder = if matches!(holder, "current" | "me" | "") { user } else { holder };
                match self.score_of(&board, holder) {
                    Some(s) => Some(Ok(s.encode(&season_name(&asked)).into_bytes())),
                    None => refuse(code::NOT_FOUND, "no score"),
                }
            }
            FETCH_RANK => {
                // Shape unknown: {1 season, then a rank} (I). The trace settles it.
                let asked = first();
                let board = board_of(&asked).filter(|b| kept(b))?;
                let rank = wire::varint_field(body, 2).ok().flatten().or_else(|| wire::varint_field(body, 3).ok().flatten()).unwrap_or(1);
                let (scores, _) = self.browse(&board, &Browse::Range { start: rank.max(1) as usize, count: 1 }, user);
                match scores.into_iter().next() {
                    Some(s) => Some(Ok(s.encode(&season_name(&asked)).into_bytes())),
                    None => refuse(code::NOT_FOUND, "no score at that rank"),
                }
            }
            lb::UPDATE_HOLDER => {
                self.update_holder(user, name, body, now);
                // The lobby always answered an empty OK, which the game takes.
                Some(Ok(Vec::new()))
            }
            lb::GET_STORED => {
                let asked = first();
                let key = ugc_key(&asked)?;
                match self.ghost(key) {
                    Some(g) => Some(Ok(Document { name: asked.clone(), fields: g.fields, create_time: g.updated, update_time: g.updated }.encode().into_bytes())),
                    None => refuse(code::NOT_FOUND, "no such document"),
                }
            }
            lb::COMMIT_STORED => self.commit(user, body, now),
            ISSUE_UPLOAD => self.issue_upload(user, now),
            ISSUE_ATTACHMENT => self.issue_download(body, now, file),
            _ => None,
        }
    }

    fn register(&self, user: &str, name: Option<&str>, body: &[u8], now: u64) -> Answer {
        let score = wire::bytes_field(body, 1).ok().flatten()?;
        let asked = wire::str_field(score, 1).ok().flatten().unwrap_or_default();
        let board = board_of(&asked).filter(|b| kept(b))?;
        let Some(value) = wire::varint_field(score, 3).ok().flatten().map(|v| v as i64) else {
            return refuse(code::INVALID_ARGUMENT, "a score without a value");
        };
        let properties = match wire::bytes_field(score, 5).ok().flatten().map(Fields::decode) {
            Some(Ok(p)) => p,
            Some(Err(_)) => return refuse(code::INVALID_ARGUMENT, "unreadable properties"),
            None => Fields::new(),
        };
        if value <= 0 {
            return refuse(code::INVALID_ARGUMENT, "a time of nothing");
        }
        let old = self.score_of(&board, user);
        let better = old.as_ref().is_none_or(|o| if lower_is_better(&board) { value < o.value } else { value > o.value });
        if better {
            let db = self.db.lock().unwrap();
            let done = db.execute(
                "INSERT INTO scores (board, user, value, properties, updated) VALUES (?1, ?2, ?3, ?4, ?5)
                 ON CONFLICT (board, user) DO UPDATE SET value = ?3, properties = ?4, updated = ?5",
                params![board, user, value, properties.encode().into_bytes(), now as i64],
            );
            if let Err(e) = done {
                eprintln!("records: {user}'s score on {board} not stored: {e}");
                return refuse(INTERNAL, "the score could not be stored");
            }
            drop(db);
            self.note_name(user, name, now);
        }
        eprintln!(
            "records: {user} {} {board}: {value} ms{}",
            if better { "set" } else { "kept" },
            old.as_ref().map(|o| format!(" (was {} ms)", o.value)).unwrap_or_default()
        );
        let s = self.score_of(&board, user)?;
        Some(Ok(s.encode(&season_name(&asked)).into_bytes()))
    }

    /// The holder's own fields (`UpdateHolder {1 Holder {3 display_name, 4 fields}, 2 mask}`).
    fn update_holder(&self, user: &str, name: Option<&str>, body: &[u8], now: u64) {
        let Some(holder) = wire::bytes_field(body, 1).ok().flatten() else { return };
        let display = wire::str_field(holder, 3).ok().flatten().filter(|d| !d.is_empty()).or_else(|| name.map(str::to_owned)).unwrap_or_default();
        let fields = wire::bytes_field(holder, 4).ok().flatten().and_then(|b| Fields::decode(b).ok()).unwrap_or_default();
        let db = self.db.lock().unwrap();
        let _ = db.execute(
            "INSERT INTO holders (user, display_name, fields, updated) VALUES (?1, ?2, ?3, ?4)
             ON CONFLICT (user) DO UPDATE SET display_name = ?2, fields = ?3, updated = ?4",
            params![user, display, fields.encode().into_bytes(), now as i64],
        );
    }

    /// A holder row with the seat's name, when the player has none yet (a score before any UpdateHolder).
    fn note_name(&self, user: &str, name: Option<&str>, now: u64) {
        let Some(name) = name.filter(|n| !n.is_empty()) else { return };
        let db = self.db.lock().unwrap();
        let _ = db.execute(
            "INSERT OR IGNORE INTO holders (user, display_name, fields, updated) VALUES (?1, ?2, ?3, ?4)",
            params![user, name, Fields::new().encode().into_bytes(), now as i64],
        );
    }

    /// Every score of a board, best first, with ranks and places.
    fn ranked(&self, board: &str) -> Vec<Score> {
        let order = if lower_is_better(board) { "s.value ASC" } else { "s.value DESC" };
        let db = self.db.lock().unwrap();
        let mut q = db
            .prepare(&format!(
                "SELECT s.user, s.value, s.properties, s.updated, h.display_name, h.fields FROM scores s
                 LEFT JOIN holders h ON h.user = s.user WHERE s.board = ?1 ORDER BY {order}, s.updated ASC, s.user ASC"
            ))
            .expect("query");
        let rows = q
            .query_map(params![board], |r| {
                Ok((r.get::<_, String>(0)?, r.get::<_, i64>(1)?, r.get::<_, Vec<u8>>(2)?, r.get::<_, i64>(3)?, r.get::<_, Option<String>>(4)?, r.get::<_, Option<Vec<u8>>>(5)?))
            })
            .map(|rows| rows.filter_map(Result::ok).collect::<Vec<_>>())
            .unwrap_or_default();
        let mut out: Vec<Score> = Vec::with_capacity(rows.len());
        for (i, (holder, value, props, updated, display, hfields)) in rows.into_iter().enumerate() {
            let properties = Fields::decode(&props).unwrap_or_default();
            let display_name = display
                .filter(|d| !d.is_empty())
                .or_else(|| properties.get("name").and_then(Value::as_str).map(str::to_owned))
                .unwrap_or_default();
            let rank = match out.last() {
                Some(prev) if prev.value == value => prev.rank,
                _ => i + 1,
            };
            out.push(Score {
                holder,
                display_name,
                value,
                rank,
                place: i + 1,
                updated: updated as u64,
                properties,
                holder_properties: hfields.and_then(|f| Fields::decode(&f).ok()).unwrap_or_default(),
            });
        }
        out
    }

    fn score_of(&self, board: &str, user: &str) -> Option<Score> {
        self.ranked(board).into_iter().find(|s| lobby::users::same_user(&s.holder, user))
    }

    /// The scores a browse asks for, and how many the board has.
    fn browse(&self, board: &str, browse: &Browse, caller: &str) -> (Vec<Score>, usize) {
        let all = self.ranked(board);
        let total = all.len();
        let me = |h: &str| if matches!(h, "current" | "me" | "") { caller.to_owned() } else { h.to_owned() };
        let picked = match browse {
            Browse::Holders(names) => {
                let names: Vec<String> = names.iter().map(|n| me(n)).collect();
                all.into_iter().filter(|s| names.iter().any(|n| lobby::users::same_user(&s.holder, n))).take(MAX_BROWSE).collect()
            }
            Browse::Range { start, count } => all.into_iter().skip(start.saturating_sub(1)).take((*count).clamp(1, MAX_BROWSE)).collect(),
            Browse::Around { holder, count } => {
                let holder = me(holder);
                let count = (*count).clamp(1, MAX_BROWSE);
                match all.iter().position(|s| lobby::users::same_user(&s.holder, &holder)) {
                    Some(at) => {
                        let start = at.saturating_sub(count / 2).min(total.saturating_sub(count));
                        all.into_iter().skip(start).take(count).collect()
                    }
                    None => Vec::new(),
                }
            }
        };
        (picked, total)
    }

    // ---- ghosts --------------------------------------------------------------------------------------------------

    /// The ghost whose document `key` names (or that `key` names a part of: an attachment under it).
    pub fn ghost(&self, key: &str) -> Option<Ghost> {
        let db = self.db.lock().unwrap();
        db.query_row(
            "SELECT name, user, course, msec, fields, blob, size, updated FROM ghosts
             WHERE name = ?1 OR (length(?1) > length(name) AND substr(?1, 1, length(name) + 1) = name || '/')",
            params![key],
            |r| {
                Ok(Ghost {
                    name: r.get(0)?,
                    user: r.get(1)?,
                    course: r.get(2)?,
                    msec: r.get(3)?,
                    fields: Fields::decode(&r.get::<_, Vec<u8>>(4)?).unwrap_or_default(),
                    blob: r.get(5)?,
                    size: r.get(6)?,
                    updated: r.get::<_, i64>(7)? as u64,
                })
            },
        )
        .optional()
        .ok()
        .flatten()
    }

    /// The player's ghost of a course.
    pub fn ghost_of(&self, user: &str, course: &str) -> Option<Ghost> {
        let name: Option<String> = {
            let db = self.db.lock().unwrap();
            db.query_row("SELECT name FROM ghosts WHERE user = ?1 AND course = ?2", params![user, course], |r| r.get(0)).optional().ok().flatten()
        };
        self.ghost(&name?)
    }

    fn issue_upload(&self, user: &str, now: u64) -> Answer {
        let base = self.base()?;
        let mut links = self.links.lock().unwrap();
        links.retain(|_, l| l.expires() > now);
        let open = links.values().filter(|l| matches!(l, Link::Upload { user: u, .. } if u == user)).count();
        let bytes: usize = links.values().map(|l| if let Link::Upload { data, .. } = l { data.len() } else { 0 }).sum();
        if open >= MAX_OPEN_UPLOADS || bytes >= MAX_OPEN_BYTES {
            eprintln!("ghosts: {user} asked for an upload link: refused ({open} open, {bytes} bytes waiting on the server)");
            return refuse(RESOURCE_EXHAUSTED, "too many uploads at once");
        }
        let token = new_token();
        links.insert(token.clone(), Link::Upload { user: user.to_owned(), data: Vec::new(), total: None, expires: now + UPLOAD_SECS });
        eprintln!("ghosts: upload link for {user}");
        Some(Ok(Msg::new().bytes(1, format!("{base}/ugc/up/{token}")).into_bytes()))
    }

    fn issue_download(&self, body: &[u8], now: u64, method: &str) -> Answer {
        let base = self.base()?;
        let asked = wire::str_field(body, 1).ok().flatten().unwrap_or_default();
        let Some(ghost) = ugc_key(&asked).and_then(|k| self.ghost(k)) else {
            eprintln!("ghosts: {method} for a document this server does not have");
            return refuse(code::NOT_FOUND, "no such ghost");
        };
        let Some(blob) = ghost.blob else { return refuse(code::NOT_FOUND, "this document has no ghost") };
        let token = new_token();
        let mut links = self.links.lock().unwrap();
        links.retain(|_, l| l.expires() > now);
        links.insert(token.clone(), Link::Download { blob, expires: now + DOWNLOAD_SECS });
        eprintln!("ghosts: download link for {}'s ghost of course {}", ghost.user, ghost.course);
        Some(Ok(Msg::new().bytes(1, format!("{base}/ugc/dl/{token}")).into_bytes()))
    }

    /// CommitDocuments: the ghost document of an upload. Its shape is inferred (GHOSTS-1.8.0.md 3.3): what is read is
    /// every `{1 name (users/<id>/publicItems/..), 2 MapValue}` in it and the link of the upload it names; a write
    /// `{4 {1 name}}` deletes.
    fn commit(&self, user: &str, body: &[u8], now: u64) -> Answer {
        let mut found = Found::default();
        walk(body, 0, &mut found);
        if found.docs.is_empty() && found.deletes.is_empty() {
            eprintln!("ghosts: {user} committed nothing this server reads ({} bytes)", body.len());
            return None;
        }
        for key in &found.deletes {
            match self.ghost(key) {
                Some(g) if lobby::users::same_user(&g.user, user) => {
                    self.forget(&g);
                    eprintln!("ghosts: {user} deleted their ghost of course {}", g.course);
                }
                Some(_) => return refuse(code::PERMISSION_DENIED, "another player's ghost"),
                None => {}
            }
        }
        for (name, fields) in found.docs {
            let key = ugc_key(&name).unwrap_or(&name).to_owned();
            if !lobby::users::same_user(owner_of(&key), user) {
                eprintln!("ghosts: {user} wrote another player's document ({}): refused", owner_of(&key));
                return refuse(code::PERMISSION_DENIED, "another player's document");
            }
            let course = match fields.get("course") {
                Some(Value::Int(c)) => c.to_string(),
                Some(Value::Str(c)) if !c.is_empty() => c.clone(),
                _ => return refuse(code::INVALID_ARGUMENT, "a ghost without a course"),
            };
            let Some(msec) = fields.get("msec").and_then(Value::as_int).filter(|m| *m > 0) else {
                return refuse(code::INVALID_ARGUMENT, "a ghost without a time");
            };
            let old = self.ghost_of(user, &course);
            if let Some(o) = old.as_ref() {
                if msec >= o.msec {
                    eprintln!("ghosts: {user}'s ghost of course {course} ({msec} ms) is not faster than the stored one ({} ms): refused", o.msec);
                    return refuse(code::FAILED_PRECONDITION, "only a faster ghost replaces yours");
                }
            }
            if old.is_none() && self.count_of(user) >= MAX_GHOSTS {
                return refuse(RESOURCE_EXHAUSTED, "too many ghosts");
            }
            // The bytes: the upload whose link the commit names, else the player's one finished upload.
            let data = match self.take_upload(user, found.tokens.first().map(String::as_str)) {
                Ok(d) => d,
                Err(why) => {
                    eprintln!("ghosts: {user}'s ghost of course {course}: {why}");
                    return refuse(code::FAILED_PRECONDITION, why);
                }
            };
            let blob = uuid::Uuid::new_v4().simple().to_string();
            if let Err(e) = self.put_blob(&blob, &data) {
                eprintln!("ghosts: {user}'s ghost of course {course} not stored: {e}");
                return refuse(INTERNAL, "the ghost could not be stored");
            }
            if let Some(o) = old.as_ref() {
                self.forget(o);
            }
            let db = self.db.lock().unwrap();
            let done = db.execute(
                "INSERT INTO ghosts (name, user, course, msec, fields, blob, size, created, updated) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?8)
                 ON CONFLICT (name) DO UPDATE SET user = ?2, course = ?3, msec = ?4, fields = ?5, blob = ?6, size = ?7, updated = ?8",
                params![key, user, course, msec, fields.encode().into_bytes(), blob, data.len() as i64, now as i64],
            );
            drop(db);
            if let Err(e) = done {
                self.drop_blob(&blob);
                eprintln!("ghosts: {user}'s ghost of course {course} not stored: {e}");
                return refuse(INTERNAL, "the ghost could not be stored");
            }
            eprintln!(
                "ghosts: {user} stored a ghost of course {course}: {msec} ms, {} bytes{}",
                data.len(),
                old.map(|o| format!(" (replaces {} ms)", o.msec)).unwrap_or_default()
            );
        }
        Some(Ok(commit_reply(body, now)))
    }

    fn count_of(&self, user: &str) -> i64 {
        let db = self.db.lock().unwrap();
        db.query_row("SELECT count(*) FROM ghosts WHERE user = ?1", params![user], |r| r.get(0)).unwrap_or(0)
    }

    /// A finished upload of `user`'s: the one `token` names, else their only finished one.
    fn take_upload(&self, user: &str, token: Option<&str>) -> Result<Vec<u8>, &'static str> {
        let mut links = self.links.lock().unwrap();
        let done = |l: &Link| matches!(l, Link::Upload { user: u, data, total, .. } if u == user && !data.is_empty() && total.is_none_or(|t| t == data.len()));
        let token = match token {
            Some(t) => t.to_owned(),
            None => {
                let mut finished = links.iter().filter(|(_, l)| done(l)).map(|(t, _)| t.clone());
                match (finished.next(), finished.next()) {
                    (Some(t), None) => t,
                    (None, _) => return Err("no finished upload"),
                    _ => return Err("the commit names no upload and there are several"),
                }
            }
        };
        match links.get(&token) {
            Some(l) if done(l) => {}
            Some(Link::Upload { user: u, .. }) if u != user => return Err("another player's upload"),
            Some(_) => return Err("the upload is not finished"),
            None => return Err("no such upload (expired?)"),
        }
        match links.remove(&token) {
            Some(Link::Upload { data, .. }) => Ok(data),
            _ => Err("no such upload"),
        }
    }

    fn forget(&self, g: &Ghost) {
        if let Some(b) = &g.blob {
            self.drop_blob(b);
        }
        let db = self.db.lock().unwrap();
        let _ = db.execute("DELETE FROM ghosts WHERE name = ?1", params![g.name]);
    }

    fn blob_path(&self, blob: &str) -> Option<PathBuf> {
        let ok = !blob.is_empty() && blob.chars().all(|c| c.is_ascii_hexdigit());
        self.dir.as_ref().filter(|_| ok).map(|d| d.join(format!("{blob}.ghost")))
    }

    fn put_blob(&self, blob: &str, data: &[u8]) -> std::io::Result<()> {
        match self.blob_path(blob) {
            Some(p) => {
                let tmp = p.with_extension("part");
                std::fs::write(&tmp, data)?;
                std::fs::rename(&tmp, &p)
            }
            None if self.dir.is_some() => Err(std::io::Error::other("bad blob id")),
            None => {
                self.blobs.lock().unwrap().insert(blob.to_owned(), data.to_vec());
                Ok(())
            }
        }
    }

    fn get_blob(&self, blob: &str) -> Option<Vec<u8>> {
        match self.blob_path(blob) {
            Some(p) => std::fs::read(p).ok(),
            None => self.blobs.lock().unwrap().get(blob).cloned(),
        }
    }

    fn drop_blob(&self, blob: &str) {
        match self.blob_path(blob) {
            Some(p) => {
                let _ = std::fs::remove_file(p);
            }
            None => {
                self.blobs.lock().unwrap().remove(blob);
            }
        }
    }

    // ---- the ghost port ------------------------------------------------------------------------------------------

    /// One HTTP request to the ghost port: `GET /ugc/dl/<token>` (a ghost), `PUT /ugc/up/<token>` (an upload: whole, in
    /// parts with `Content-Range: bytes a-b/n`, or `bytes */n` to ask what arrived: 308 with `Range` until it is all
    /// there, then 200).
    pub fn http(&self, method: &str, target: &str, content_range: Option<&str>, body: &[u8], now: u64) -> HttpReply {
        let path = target.split('?').next().unwrap_or(target);
        let reply = match (method, token_in(path, "up"), token_in(path, "dl")) {
            ("PUT" | "POST", Some(t), _) => self.put(t, content_range, body, now),
            ("GET" | "HEAD", _, Some(t)) => self.get(t, now),
            (_, None, None) => HttpReply::plain(404, "not found"),
            _ => HttpReply::plain(405, "method not allowed"),
        };
        if self.trace {
            eprintln!("ugc trace: {method} {} {}{} bytes -> HTTP {}", if path.contains("/up/") { "upload" } else { "download" },
                      content_range.map(|r| format!("Content-Range {r}, ")).unwrap_or_default(), body.len(), reply.status);
        }
        reply
    }

    fn get(&self, token: &str, now: u64) -> HttpReply {
        let blob = match self.links.lock().unwrap().get(token) {
            Some(Link::Download { blob, expires }) if *expires > now => blob.clone(),
            _ => return HttpReply::plain(403, "link expired or unknown"),
        };
        match self.get_blob(&blob) {
            Some(data) => {
                let len = data.len();
                HttpReply {
                    status: 200,
                    headers: vec![("Content-Type".into(), "application/octet-stream".into()), ("x-goog-stored-content-length".into(), len.to_string())],
                    body: data,
                }
            }
            None => HttpReply::plain(404, "the ghost is gone"),
        }
    }

    fn put(&self, token: &str, content_range: Option<&str>, body: &[u8], now: u64) -> HttpReply {
        let mut links = self.links.lock().unwrap();
        let Some(Link::Upload { data, total, expires, .. }) = links.get_mut(token) else { return HttpReply::plain(404, "no such upload") };
        if *expires <= now {
            return HttpReply::plain(410, "upload expired");
        }
        let Some(range) = content_range.map(str::trim) else {
            // the whole ghost at once
            if body.len() > MAX_GHOST || body.is_empty() {
                return HttpReply::plain(413, "a ghost is 1 byte to 4 MiB");
            }
            *data = body.to_vec();
            *total = Some(data.len());
            return HttpReply::stored(data.len());
        };
        let Some(spec) = range.strip_prefix("bytes ") else { return HttpReply::plain(400, "bad Content-Range") };
        let Some((span, size)) = spec.split_once('/') else { return HttpReply::plain(400, "bad Content-Range") };
        let size = match size.trim() {
            "*" => None,
            n => match n.parse::<usize>() {
                Ok(n) if (1..=MAX_GHOST).contains(&n) => Some(n),
                _ => return HttpReply::plain(413, "a ghost is 1 byte to 4 MiB"),
            },
        };
        if size.is_some() {
            *total = size;
        }
        if span.trim() != "*" {
            let Some((a, b)) = span.split_once('-').and_then(|(a, b)| Some((a.trim().parse::<usize>().ok()?, b.trim().parse::<usize>().ok()?))) else {
                return HttpReply::plain(400, "bad Content-Range");
            };
            if b < a || b - a + 1 != body.len() {
                return HttpReply::plain(400, "Content-Range and the body differ");
            }
            if a > data.len() {
                // a gap: say what is here, as the storage protocol does
                return HttpReply::partial(data.len());
            }
            if b + 1 > MAX_GHOST || total.is_some_and(|t| b + 1 > t) {
                return HttpReply::plain(413, "past the ghost's size");
            }
            data.truncate(a);
            data.extend_from_slice(body);
        }
        match *total {
            Some(t) if t == data.len() => HttpReply::stored(t),
            _ => HttpReply::partial(data.len()),
        }
    }
}

/// What [`walk`] finds in a CommitDocuments.
#[derive(Default)]
struct Found {
    docs: Vec<(String, Fields)>,
    deletes: Vec<String>,
    tokens: Vec<String>,
}

/// Bytes that are text and not a message: UTF-8 without control characters (a message's tags and lengths are).
fn printable(b: &[u8]) -> Option<&str> {
    std::str::from_utf8(b).ok().filter(|s| !s.is_empty() && s.chars().all(|c| !c.is_control()))
}

/// Every ghost document, delete and upload link in a message, at any depth.
/// The answer to a CommitDocuments: `{1 repeated WriteResult, 2 Timestamp}`, one plain result `{1 {}}` per write of
/// the request (its repeated field 2), like npln's WriteDocuments answer (lobby msgs.rs `write_response`). The game
/// reads a result for each of its writes: an empty answer crashed it after the upload (live test, 2026-12-19).
fn commit_reply(body: &[u8], now: u64) -> Vec<u8> {
    let writes = wire::repeated_bytes(body, 2).map(|w| w.len()).unwrap_or(0).max(1);
    let out = (0..writes).fold(Msg::new(), |m, _| m.msg(1, &Msg::new().bytes(1, b"")));
    out.msg(2, &wire::seconds(now)).into_bytes()
}

fn walk(buf: &[u8], depth: usize, out: &mut Found) {
    if depth > 10 {
        return;
    }
    // A document: {1 name, 2 MapValue that reads}.
    if let (Ok(Some(name)), Ok(Some(map))) = (wire::bytes_field(buf, 1), wire::bytes_field(buf, 2)) {
        let name = printable(name).unwrap_or_default().to_owned();
        if ugc_key(&name).is_some() && !map.is_empty() {
            if let Ok(fields) = Fields::decode(map) {
                if !fields.0.is_empty() && fields.0.iter().all(|(k, _)| !k.is_empty()) {
                    if !out.docs.iter().any(|(n, _)| *n == name) {
                        out.docs.push((name, fields));
                    }
                    return;
                }
            }
        }
    }
    for f in wire::fields(buf) {
        let Ok((n, Field::Bytes(b))) = f else {
            if f.is_err() {
                return;
            }
            continue;
        };
        if let Some(text) = printable(b) {
            if let Some(t) = token_in(text, "up") {
                if !out.tokens.iter().any(|x| x == t) {
                    out.tokens.push(t.to_owned());
                }
                continue;
            }
        }
        // A delete (I): write {4 {1 name}}.
        if n == 4 {
            if let Some(name) = wire::bytes_field(b, 1).ok().flatten().and_then(printable) {
                if let Some(key) = ugc_key(name) {
                    if wire::bytes_field(b, 2).ok().flatten().is_none() {
                        out.deletes.push(key.to_owned());
                        continue;
                    }
                }
            }
        }
        if wire::fields(b).all(|f| f.is_ok()) {
            walk(b, depth + 1, out);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const ME: &str = "a1b2c3d4-0000-5000-8000-00000000000a";
    const YOU: &str = "a1b2c3d4-0000-5000-8000-00000000000b";
    const SEASON: &str = "tenants/t-e96531c6-lp1/categories/TimeAttack_123/seasons/current";

    fn records() -> Records {
        let r = Records::memory();
        r.set_base("https://ugc.test:8908");
        r
    }

    fn ok(a: Answer) -> Vec<u8> {
        match a {
            Some(Ok(b)) => b,
            other => panic!("not answered OK: {other:?}"),
        }
    }

    fn register(r: &Records, user: &str, ms: i64, path: &str) -> Vec<u8> {
        let props = Fields::new().with("course", Value::Int(123)).with("ugc_path", Value::str(path)).with("name", Value::str("Ana"));
        let score = Msg::new().bytes(1, format!("{SEASON}/scoreHolders/{user}")).varint(3, ms as u64).msg(5, &props.encode());
        ok(r.call(lb::REGISTER_SCORE, user, Some("Ana"), &Msg::new().msg(1, &score).into_bytes(), 1000.0))
    }

    #[test]
    fn boards_are_named_one_way() {
        assert_eq!(board_of(SEASON).as_deref(), Some("categories/TimeAttack_123/seasons/1"));
        assert_eq!(board_of("tenants/current/categories/TimeAttack_123/seasons/1/scoreHolders/x").as_deref(), Some("categories/TimeAttack_123/seasons/1"));
        assert_eq!(board_of("tenants/current/categories/TimeAttack").as_deref(), Some("categories/TimeAttack/seasons/1"));
        assert_eq!(board_of("tenants/current/holders/x"), None);
        assert!(kept("categories/TimeAttack/seasons/1") && !kept("categories/Clutch/seasons/1"));
        assert_eq!(season_name(&format!("{SEASON}/scoreHolders/u")), SEASON.replace("/current", "/1"));
    }

    #[test]
    fn only_a_faster_time_replaces_a_record() {
        let r = records();
        register(&r, ME, 90_000, "users/a/publicItems/1");
        let kept = register(&r, ME, 95_000, "users/a/publicItems/2");
        assert_eq!(wire::varint_field(&kept, 3).unwrap(), Some(90_000), "the answer is the score as registered");
        register(&r, ME, 85_000, "users/a/publicItems/3");
        let s = r.score_of("categories/TimeAttack_123/seasons/1", ME).unwrap();
        assert_eq!((s.value, s.properties.get("ugc_path").and_then(Value::as_str)), (85_000, Some("users/a/publicItems/3")));
        // other categories stay the lobby's
        let score = Msg::new().bytes(1, "tenants/current/categories/Clutch/seasons/current/scoreHolders/x").varint(3, 5);
        assert!(r.call(lb::REGISTER_SCORE, ME, None, &Msg::new().msg(1, &score).into_bytes(), 0.0).is_none());
    }

    #[test]
    fn the_fastest_comes_first() {
        let r = records();
        register(&r, ME, 90_000, "p");
        register(&r, YOU, 80_000, "q");
        let body = Msg::new().bytes(1, SEASON).msg(5, &Msg::new().varint(1, 1).varint(2, 10)).into_bytes();
        let snap = ok(r.call(lb::BROWSE, ME, None, &body, 2000.0));
        let list = wire::bytes_field(&snap, 1).unwrap().unwrap();
        assert_eq!(wire::str_field(list, 1).unwrap().as_deref(), Some(SEASON.replace("/current", "/1").as_str()));
        let scores = wire::repeated_bytes(list, 2).unwrap();
        let values: Vec<_> = scores.iter().map(|s| wire::varint_field(s, 3).unwrap().unwrap()).collect();
        assert_eq!(values, [80_000, 90_000]);
        assert_eq!(wire::varint_field(list, 6).unwrap(), Some(2));
        let rank = wire::bytes_field(scores[1], 8).unwrap().unwrap();
        assert_eq!(wire::varint_field(rank, 1).unwrap(), Some(2));
        // the player's own line: Holders [me]
        let body = Msg::new().bytes(1, SEASON).msg(3, &Msg::new().bytes(1, "tenants/current/holders/current")).into_bytes();
        let snap = ok(r.call(lb::BROWSE, ME, None, &body, 2000.0));
        let list = wire::bytes_field(&snap, 1).unwrap().unwrap();
        assert_eq!(wire::repeated_bytes(list, 2).unwrap().len(), 1);
        let mine = ok(r.call(lb::GET_SCORE, ME, None, &Msg::new().bytes(1, format!("{SEASON}/scoreHolders/{ME}")).into_bytes(), 0.0));
        assert_eq!(wire::varint_field(&mine, 3).unwrap(), Some(90_000));
    }

    fn upload(r: &Records, user: &str, bytes: &[u8]) -> String {
        let link = ok(r.call(ISSUE_UPLOAD, user, None, &Msg::new().bytes(1, "x").into_bytes(), 1000.0));
        let uri = wire::str_field(&link, 1).unwrap().unwrap();
        assert!(uri.starts_with("https://ugc.test:8908/ugc/up/"), "{uri}");
        let path = uri.trim_start_matches("https://ugc.test:8908");
        assert_eq!(r.http("PUT", path, None, bytes, 1001).status, 200);
        uri
    }

    #[test]
    fn a_commit_answers_one_result_per_write() {
        // The game's shape (live trace): {1 parent, 2 Write{1 set{1 Document}}, 2 Write{5 attach{1 name, 2 link}}, 3 ""}.
        let doc = Msg::new().bytes(1, "tenants/current/documents/users/u/publicItems/gs_1").msg(2, &Msg::new());
        let body = Msg::new()
            .bytes(1, "tenants/current")
            .msg(2, &Msg::new().msg(1, &Msg::new().msg(1, &doc)))
            .msg(2, &Msg::new().msg(5, &Msg::new().bytes(1, "n").bytes(2, "l")))
            .bytes(3, b"")
            .into_bytes();
        let reply = commit_reply(&body, 1234);
        let results = wire::repeated_bytes(&reply, 1).unwrap();
        assert_eq!(results.len(), 2);
        assert!(results.iter().all(|r| r == &[0x0a, 0x00]));
        assert_eq!(wire::bytes_field(&reply, 2).unwrap(), Some(&[0x08, 0xd2, 0x09][..]));
    }

    /// CommitDocuments as inferred: {1 {1 write {1 {1 Document}, 5 {1 name, 2 key, 3 upload uri}}}}.
    fn commit(r: &Records, user: &str, course: i64, msec: i64, uri: &str) -> Answer {
        let name = format!("users/{user}/publicItems/ghost{course}");
        let fields = Fields::new().with("course", Value::Int(course)).with("msec", Value::Int(msec)).with("name", Value::str("Ana"));
        let doc = Document::new(&name, fields, 0).encode();
        let write = Msg::new().msg(1, &Msg::new().msg(1, &doc)).msg(5, &Msg::new().bytes(1, &name).bytes(2, "ghost").bytes(3, uri));
        r.call(lb::COMMIT_STORED, user, None, &Msg::new().msg(1, &Msg::new().msg(1, &write)).into_bytes(), 1002.0)
    }

    fn download(r: &Records, name: &str) -> HttpReply {
        let link = ok(r.call(ISSUE_ATTACHMENT, YOU, None, &Msg::new().bytes(1, format!("{name}/attachments/ghost")).varint(2, 0).into_bytes(), 1003.0));
        let uri = wire::str_field(&link, 1).unwrap().unwrap();
        r.http("GET", uri.trim_start_matches("https://ugc.test:8908"), None, b"", 1004)
    }

    #[test]
    fn a_ghost_goes_up_and_comes_down() {
        let r = records();
        let uri = upload(&r, ME, b"ghost bytes v1");
        ok(commit(&r, ME, 7, 90_000, &uri));
        let name = format!("users/{ME}/publicItems/ghost7");
        let doc = ok(r.call(lb::GET_STORED, YOU, None, &Msg::new().bytes(1, format!("tenants/current/documents/{name}")).into_bytes(), 0.0));
        let fields = Fields::decode(wire::bytes_field(&doc, 2).unwrap().unwrap()).unwrap();
        assert_eq!(fields.get("msec"), Some(&Value::Int(90_000)));
        let got = download(&r, &name);
        assert_eq!((got.status, got.body.as_slice()), (200, &b"ghost bytes v1"[..]));
        assert!(r.http("GET", "/ugc/dl/0000000000000000000000000000000000000000000000000000000000000000", None, b"", 0).status == 403);
    }

    #[test]
    fn one_ghost_per_course_and_only_a_faster_one() {
        let r = records();
        ok(commit(&r, ME, 7, 90_000, &upload(&r, ME, b"v1")));
        // slower: refused, the first stays
        let slower = commit(&r, ME, 7, 91_000, &upload(&r, ME, b"v2"));
        assert!(matches!(slower, Some(Err((code::FAILED_PRECONDITION, _)))), "{slower:?}");
        assert_eq!(download(&r, &format!("users/{ME}/publicItems/ghost7")).body, b"v1");
        // faster under another document name: replaces it, the old document is gone
        let faster_uri = upload(&r, ME, b"v3");
        let name = format!("users/{ME}/publicItems/new7");
        let fields = Fields::new().with("course", Value::Int(7)).with("msec", Value::Int(80_000));
        let write = Msg::new().msg(1, &Msg::new().msg(1, &Document::new(&name, fields, 0).encode())).msg(5, &Msg::new().bytes(3, &faster_uri));
        ok(r.call(lb::COMMIT_STORED, ME, None, &Msg::new().msg(1, &Msg::new().msg(1, &write)).into_bytes(), 1002.0));
        assert!(r.ghost(&format!("users/{ME}/publicItems/ghost7")).is_none());
        assert_eq!(download(&r, &name).body, b"v3");
        assert_eq!(r.ghost_of(ME, "7").unwrap().msec, 80_000);
        // another course is a ghost of its own
        ok(commit(&r, ME, 8, 99_000, &upload(&r, ME, b"v4")));
        assert_eq!(r.count_of(ME), 2);
    }

    #[test]
    fn nobody_writes_another_player_s_ghost() {
        let r = records();
        let uri = upload(&r, YOU, b"x");
        assert!(matches!(commit(&r, YOU, 7, 1, &uri), Some(Ok(_))), "their own document");
        let mine = upload(&r, ME, b"y");
        let name = format!("users/{YOU}/publicItems/ghost9");
        let write = Msg::new().msg(1, &Msg::new().msg(1, &Document::new(&name, Fields::new().with("course", Value::Int(9)).with("msec", Value::Int(5)), 0).encode())).msg(5, &Msg::new().bytes(3, &mine));
        let a = r.call(lb::COMMIT_STORED, ME, None, &Msg::new().msg(1, &Msg::new().msg(1, &write)).into_bytes(), 0.0);
        assert!(matches!(a, Some(Err((code::PERMISSION_DENIED, _)))), "{a:?}");
        // nor commits another player's upload
        let theirs = upload(&r, YOU, b"z");
        let a = commit(&r, ME, 10, 5, &theirs);
        assert!(matches!(a, Some(Err((code::FAILED_PRECONDITION, _)))), "{a:?}");
    }

    #[test]
    fn an_upload_in_parts() {
        let r = records();
        let link = ok(r.call(ISSUE_UPLOAD, ME, None, b"", 0.0));
        let path = wire::str_field(&link, 1).unwrap().unwrap().trim_start_matches("https://ugc.test:8908").to_owned();
        let first = r.http("PUT", &path, Some("bytes 0-3/10"), b"0123", 1);
        assert_eq!((first.status, first.headers.iter().find(|h| h.0 == "Range").map(|h| h.1.as_str())), (308, Some("bytes=0-3")));
        let ask = r.http("PUT", &path, Some("bytes */10"), b"", 2);
        assert_eq!(ask.status, 308);
        assert_eq!(r.http("PUT", &path, Some("bytes 4-9/10"), b"456789", 3).status, 200);
        assert_eq!(r.http("PUT", &path, Some("bytes */10"), b"", 4).status, 200);
        assert_eq!(r.http("PUT", &path, Some("bytes 0-3/9999999999"), b"0123", 5).status, 413);
        assert_eq!(r.take_upload(ME, None).unwrap(), b"0123456789");
        // expired
        let link = ok(r.call(ISSUE_UPLOAD, ME, None, b"", 0.0));
        let path = wire::str_field(&link, 1).unwrap().unwrap().trim_start_matches("https://ugc.test:8908").to_owned();
        assert_eq!(r.http("PUT", &path, None, b"x", UPLOAD_SECS + 1).status, 410);
    }

    #[test]
    fn no_links_without_a_ghost_port() {
        let r = Records::memory();
        assert!(r.call(ISSUE_UPLOAD, ME, None, b"", 0.0).is_none(), "the lobby's UNIMPLEMENTED, as before");
        let r = records();
        for _ in 0..MAX_OPEN_UPLOADS {
            ok(r.call(ISSUE_UPLOAD, ME, None, b"", 0.0));
        }
        assert!(matches!(r.call(ISSUE_UPLOAD, ME, None, b"", 0.0), Some(Err(_))));
    }

    #[test]
    fn records_and_ghosts_survive_a_restart() {
        let dir = std::env::temp_dir().join(format!("mkwmp-records-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        {
            let r = Records::open(&dir).unwrap();
            r.set_base("https://ugc.test:8908");
            register(&r, ME, 90_000, "p");
            ok(commit(&r, ME, 7, 90_000, &upload(&r, ME, b"kept")));
        }
        let r = Records::open(&dir).unwrap();
        r.set_base("https://ugc.test:8908");
        assert_eq!(r.score_of("categories/TimeAttack_123/seasons/1", ME).unwrap().value, 90_000);
        assert_eq!(download(&r, &format!("users/{ME}/publicItems/ghost7")).body, b"kept");
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn a_trace_shows_a_message_as_text() {
        let m = Msg::new().bytes(1, "users/x").msg(2, &Msg::new().varint(1, 7)).bytes(3, [0u8, 1, 2]).into_bytes();
        assert_eq!(tree(&m), "{1: \"users/x\", 2: {1: 7}, 3: 0x000102}");
    }
}
