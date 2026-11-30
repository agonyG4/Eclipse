//! The index database (SQLite, WAL): one row per item plus two FTS5 tables,
//! `names` (name, title and tags; trigram, so any part of a name matches)
//! and `content` (document text; contentless, so the text is not stored
//! twice). Both use the item id as rowid.
use std::collections::HashMap;
use std::path::Path;

use rusqlite::types::Value;
use rusqlite::{Connection, OpenFlags, OptionalExtension, params, params_from_iter};

use crate::query::Query;

/// Bump to re-extract every document after an extractor improves.
pub const EXTRACTOR_VERSION: i64 = 1;
const SCHEMA_VERSION: i64 = 1;

pub const CONTENT_PENDING: i64 = 0;
pub const CONTENT_DONE: i64 = 1;
pub const CONTENT_NONE: i64 = 2;
pub const CONTENT_FAILED: i64 = 3;

/// What the file system says about an item.
#[derive(Clone, Debug, PartialEq)]
pub struct Item {
    pub path: String,
    pub name: String,
    pub ext: String,
    pub kind: &'static str,
    pub mime: &'static str,
    pub is_dir: bool,
    pub size: i64,
    pub modified: i64,
    pub created: Option<i64>,
    pub tags: Option<String>,
    pub comment: Option<String>,
}

/// What an importer found inside a file.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Extracted {
    pub body: Option<String>,
    pub title: Option<String>,
    pub author: Option<String>,
    pub pages: Option<i64>,
    pub width: Option<i64>,
    pub height: Option<i64>,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Signature {
    pub id: i64,
    pub modified: i64,
    pub size: i64,
}

#[derive(Clone, Debug, PartialEq)]
pub struct ContentJob {
    pub id: i64,
    pub path: String,
    pub kind: String,
    pub ext: String,
    pub size: i64,
    pub modified: i64,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Match {
    Name,
    Content,
    Filter,
}

impl Match {
    pub fn as_str(self) -> &'static str {
        match self {
            Match::Name => "name",
            Match::Content => "content",
            Match::Filter => "filter",
        }
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct Hit {
    pub id: i64,
    pub path: String,
    pub name: String,
    pub kind: String,
    pub mime: String,
    pub is_dir: bool,
    pub size: i64,
    pub modified: i64,
    pub last_used: Option<i64>,
    pub title: Option<String>,
    pub matched: Match,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Counts {
    pub items: i64,
    pub pending_content: i64,
    pub with_content: i64,
}

pub struct Store {
    db: Connection,
}

/// Lowercase without Latin diacritics, the way names are compared.
pub fn fold(text: &str) -> String {
    text.chars()
        .flat_map(char::to_lowercase)
        .map(|c| match c {
            'á' | 'à' | 'â' | 'ã' | 'ä' | 'å' => 'a',
            'é' | 'è' | 'ê' | 'ë' => 'e',
            'í' | 'ì' | 'î' | 'ï' => 'i',
            'ó' | 'ò' | 'ô' | 'õ' | 'ö' => 'o',
            'ú' | 'ù' | 'û' | 'ü' => 'u',
            'ç' => 'c',
            'ñ' => 'n',
            other => other,
        })
        .collect()
}

/// [low, high) bounds selecting `path` and everything under it as a range
/// scan: '0' sorts right after '/'.
fn subtree_bounds(path: &str) -> (String, String) {
    (format!("{path}/"), format!("{path}0"))
}

fn fts_phrase(text: &str) -> String {
    format!("\"{}\"", text.replace('"', "\"\""))
}

fn like_pattern(text: &str) -> String {
    let escaped = text
        .replace('\\', "\\\\")
        .replace('%', "\\%")
        .replace('_', "\\_");
    format!("%{escaped}%")
}

impl Store {
    pub fn open(path: &Path) -> rusqlite::Result<Self> {
        if let Some(parent) = path.parent() {
            let _ = std::fs::create_dir_all(parent);
        }
        Self::setup(Connection::open(path)?)
    }

    /// A second connection for queries; WAL lets it read while the writer works.
    pub fn open_reader(path: &Path) -> rusqlite::Result<Self> {
        let db = Connection::open_with_flags(
            path,
            OpenFlags::SQLITE_OPEN_READ_ONLY
                | OpenFlags::SQLITE_OPEN_NO_MUTEX
                | OpenFlags::SQLITE_OPEN_URI,
        )?;
        db.busy_timeout(std::time::Duration::from_secs(2))?;
        Ok(Self { db })
    }

    pub fn open_in_memory() -> rusqlite::Result<Self> {
        Self::setup(Connection::open_in_memory()?)
    }

    fn setup(db: Connection) -> rusqlite::Result<Self> {
        db.busy_timeout(std::time::Duration::from_secs(5))?;
        db.pragma_update(None, "journal_mode", "WAL")?;
        db.pragma_update(None, "synchronous", "NORMAL")?;
        let version: i64 = db.pragma_query_value(None, "user_version", |row| row.get(0))?;
        if version != SCHEMA_VERSION {
            // The index is derived data: an old layout is rebuilt, not migrated.
            db.execute_batch(
                "DROP TABLE IF EXISTS items; DROP TABLE IF EXISTS names; DROP TABLE IF EXISTS content;",
            )?;
        }
        db.execute_batch(
            "CREATE TABLE IF NOT EXISTS items(
                id INTEGER PRIMARY KEY,
                path TEXT NOT NULL UNIQUE,
                name TEXT NOT NULL,
                ext TEXT NOT NULL,
                kind TEXT NOT NULL,
                mime TEXT NOT NULL,
                is_dir INTEGER NOT NULL,
                size INTEGER NOT NULL,
                modified INTEGER NOT NULL,
                created INTEGER,
                tags TEXT,
                comment TEXT,
                title TEXT,
                author TEXT,
                pages INTEGER,
                width INTEGER,
                height INTEGER,
                content_state INTEGER NOT NULL,
                content_version INTEGER NOT NULL DEFAULT 0,
                last_used INTEGER
            );
            CREATE INDEX IF NOT EXISTS items_modified ON items(modified);
            CREATE INDEX IF NOT EXISTS items_kind ON items(kind);
            CREATE INDEX IF NOT EXISTS items_pending ON items(id) WHERE content_state = 0;
            CREATE VIRTUAL TABLE IF NOT EXISTS names
                USING fts5(name, title, tags, tokenize = 'trigram remove_diacritics 1');
            CREATE VIRTUAL TABLE IF NOT EXISTS content
                USING fts5(body, content = '', contentless_delete = 1,
                           tokenize = 'unicode61 remove_diacritics 2');",
        )?;
        db.pragma_update(None, "user_version", SCHEMA_VERSION)?;
        // Documents read by an older extractor go back in the queue.
        db.execute(
            "UPDATE items SET content_state = 0 WHERE content_state IN (1, 3) AND content_version < ?1",
            [EXTRACTOR_VERSION],
        )?;
        Ok(Self { db })
    }

    pub fn begin(&self) -> rusqlite::Result<()> {
        self.db.execute_batch("BEGIN")
    }

    pub fn commit(&self) -> rusqlite::Result<()> {
        self.db.execute_batch("COMMIT")
    }

    pub fn in_transaction(&self) -> bool {
        !self.db.is_autocommit()
    }

    fn write_names(&self, id: i64) -> rusqlite::Result<()> {
        self.db
            .prepare_cached("DELETE FROM names WHERE rowid = ?1")?
            .execute([id])?;
        self.db
            .prepare_cached(
                "INSERT INTO names(rowid, name, title, tags)
                 SELECT id, name, title, tags FROM items WHERE id = ?1",
            )?
            .execute([id])?;
        Ok(())
    }

    /// Adds or refreshes an item. A new item, or one whose size or date
    /// changed, gets its content queued (`wants_content`) or marked as
    /// having none. Returns its id and whether its contents changed.
    pub fn upsert(&self, item: &Item, wants_content: bool) -> rusqlite::Result<(i64, bool)> {
        let existing: Option<Signature> = self
            .db
            .prepare_cached("SELECT id, modified, size FROM items WHERE path = ?1")?
            .query_row([&item.path], |row| {
                Ok(Signature {
                    id: row.get(0)?,
                    modified: row.get(1)?,
                    size: row.get(2)?,
                })
            })
            .optional()?;
        let state = if wants_content {
            CONTENT_PENDING
        } else {
            CONTENT_NONE
        };
        let (id, changed) = match existing {
            None => {
                self.db
                    .prepare_cached(
                        "INSERT INTO items(path, name, ext, kind, mime, is_dir, size, modified, created,
                                           tags, comment, content_state)
                         VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)",
                    )?
                    .execute(params![
                        item.path, item.name, item.ext, item.kind, item.mime, item.is_dir, item.size,
                        item.modified, item.created, item.tags, item.comment, state
                    ])?;
                (self.db.last_insert_rowid(), true)
            }
            Some(old) => {
                let changed = old.modified != item.modified || old.size != item.size;
                self.db
                    .prepare_cached(
                        "UPDATE items SET name = ?2, ext = ?3, kind = ?4, mime = ?5, is_dir = ?6, size = ?7,
                                modified = ?8, created = ?9, tags = ?10, comment = ?11,
                                content_state = CASE WHEN ?12 THEN ?13 ELSE content_state END,
                                title = CASE WHEN ?12 THEN NULL ELSE title END,
                                author = CASE WHEN ?12 THEN NULL ELSE author END
                         WHERE id = ?1",
                    )?
                    .execute(params![
                        old.id, item.name, item.ext, item.kind, item.mime, item.is_dir, item.size,
                        item.modified, item.created, item.tags, item.comment, changed, state
                    ])?;
                if changed {
                    self.db
                        .prepare_cached("DELETE FROM content WHERE rowid = ?1")?
                        .execute([old.id])?;
                }
                (old.id, changed)
            }
        };
        self.write_names(id)?;
        Ok((id, changed))
    }

    /// Stores what an importer found, unless the file changed meanwhile.
    pub fn set_content(
        &self,
        id: i64,
        modified: i64,
        state: i64,
        found: &Extracted,
    ) -> rusqlite::Result<bool> {
        let updated = self
            .db
            .prepare_cached(
                "UPDATE items SET content_state = ?3, content_version = ?4, title = ?5, author = ?6,
                        pages = ?7, width = ?8, height = ?9
                 WHERE id = ?1 AND modified = ?2",
            )?
            .execute(params![
                id, modified, state, EXTRACTOR_VERSION, found.title, found.author, found.pages,
                found.width, found.height
            ])?;
        if updated == 0 {
            return Ok(false);
        }
        self.db
            .prepare_cached("DELETE FROM content WHERE rowid = ?1")?
            .execute([id])?;
        if let Some(body) = found.body.as_deref().filter(|body| !body.trim().is_empty()) {
            self.db
                .prepare_cached("INSERT INTO content(rowid, body) VALUES(?1, ?2)")?
                .execute(params![id, body])?;
        }
        if found.title.is_some() {
            self.write_names(id)?;
        }
        Ok(true)
    }

    fn delete_ids(&self, ids: &[i64]) -> rusqlite::Result<usize> {
        for id in ids {
            self.db
                .prepare_cached("DELETE FROM names WHERE rowid = ?1")?
                .execute([id])?;
            self.db
                .prepare_cached("DELETE FROM content WHERE rowid = ?1")?
                .execute([id])?;
            self.db
                .prepare_cached("DELETE FROM items WHERE id = ?1")?
                .execute([id])?;
        }
        Ok(ids.len())
    }

    pub fn delete_id(&self, id: i64) -> rusqlite::Result<()> {
        self.delete_ids(&[id]).map(|_| ())
    }

    /// Removes `path` and everything under it.
    pub fn delete_subtree(&self, path: &str) -> rusqlite::Result<usize> {
        let (low, high) = subtree_bounds(path);
        let ids: Vec<i64> = self
            .db
            .prepare_cached("SELECT id FROM items WHERE path = ?1 OR (path >= ?2 AND path < ?3)")?
            .query_map(params![path, low, high], |row| row.get(0))?
            .collect::<rusqlite::Result<_>>()?;
        self.delete_ids(&ids)
    }

    /// Moves `from` and everything under it to `to`, keeping ids and
    /// extracted content. Whatever was indexed at `to` is replaced.
    pub fn rename_subtree(&self, from: &str, to: &str) -> rusqlite::Result<usize> {
        self.delete_subtree(to)?;
        let (low, high) = subtree_bounds(from);
        let moved = self
            .db
            .prepare_cached(
                "UPDATE items SET path = ?2 || substr(path, ?4)
                 WHERE path = ?1 OR (path >= ?3 AND path < ?5)",
            )?
            .execute(params![from, to, low, from.len() as i64 + 1, high])?;
        Ok(moved)
    }

    pub fn id_of(&self, path: &str) -> rusqlite::Result<Option<i64>> {
        self.db
            .prepare_cached("SELECT id FROM items WHERE path = ?1")?
            .query_row([path], |row| row.get(0))
            .optional()
    }

    /// Every indexed item under `root`, for reconciling with the disk.
    pub fn signatures_under(&self, root: &str) -> rusqlite::Result<HashMap<String, Signature>> {
        let (low, high) = subtree_bounds(root.trim_end_matches('/'));
        let mut statement = self
            .db
            .prepare("SELECT path, id, modified, size FROM items WHERE path >= ?1 AND path < ?2")?;
        let rows = statement.query_map(params![low, high], |row| {
            Ok((
                row.get(0)?,
                Signature {
                    id: row.get(1)?,
                    modified: row.get(2)?,
                    size: row.get(3)?,
                },
            ))
        })?;
        rows.collect()
    }

    /// Items whose contents still need reading, in id order after `after`.
    pub fn pending_content(&self, after: i64, limit: usize) -> rusqlite::Result<Vec<ContentJob>> {
        self.db
            .prepare_cached(
                "SELECT id, path, kind, ext, size, modified FROM items
                 WHERE content_state = 0 AND id > ?1 ORDER BY id LIMIT ?2",
            )?
            .query_map(params![after, limit as i64], |row| {
                Ok(ContentJob {
                    id: row.get(0)?,
                    path: row.get(1)?,
                    kind: row.get(2)?,
                    ext: row.get(3)?,
                    size: row.get(4)?,
                    modified: row.get(5)?,
                })
            })?
            .collect()
    }

    /// Drops every document's text (content indexing turned off); names,
    /// titles and the other attributes stay.
    pub fn clear_content(&self) -> rusqlite::Result<()> {
        self.db
            .execute_batch("INSERT INTO content(content) VALUES('delete-all');")?;
        self.db.execute(
            "UPDATE items SET content_state = ?1 WHERE content_state <> ?1",
            [CONTENT_NONE],
        )?;
        Ok(())
    }

    /// Queues again the files whose contents were never read and that
    /// `wants(kind, ext, size)` accepts (content indexing turned back on).
    pub fn requeue_content(
        &self,
        wants: impl Fn(&str, &str, i64) -> bool,
    ) -> rusqlite::Result<usize> {
        let ids: Vec<i64> = self
            .db
            .prepare(
                "SELECT id, kind, ext, size FROM items
                 WHERE content_state = ?1 AND is_dir = 0 AND size > 0",
            )?
            .query_map([CONTENT_NONE], |row| {
                Ok((
                    row.get::<_, i64>(0)?,
                    row.get::<_, String>(1)?,
                    row.get::<_, String>(2)?,
                    row.get::<_, i64>(3)?,
                ))
            })?
            .filter_map(Result::ok)
            .filter(|(_, kind, ext, size)| wants(kind, ext, *size))
            .map(|(id, ..)| id)
            .collect();
        let mut update = self
            .db
            .prepare_cached("UPDATE items SET content_state = ?2 WHERE id = ?1")?;
        for id in &ids {
            update.execute(params![id, CONTENT_PENDING])?;
        }
        Ok(ids.len())
    }

    pub fn note_used(&self, path: &str, when: i64) -> rusqlite::Result<bool> {
        Ok(self
            .db
            .prepare_cached("UPDATE items SET last_used = ?2 WHERE path = ?1")?
            .execute(params![path, when])?
            > 0)
    }

    pub fn counts(&self) -> rusqlite::Result<Counts> {
        self.db.query_row(
            "SELECT count(*), coalesce(sum(content_state = 0), 0), coalesce(sum(content_state = 1), 0) FROM items",
            [],
            |row| Ok(Counts { items: row.get(0)?, pending_content: row.get(1)?, with_content: row.get(2)? }),
        )
    }

    /// Every attribute of one item, as (name, value) pairs; empty when unknown.
    pub fn info(&self, path: &str) -> rusqlite::Result<Vec<(String, Value)>> {
        let mut statement = self
            .db
            .prepare_cached("SELECT * FROM items WHERE path = ?1")?;
        let names: Vec<String> = statement.column_names().map(str::to_owned).collect();
        let row = statement
            .query_row([path], |row| {
                (0..names.len())
                    .map(|index| row.get::<_, Value>(index))
                    .collect::<rusqlite::Result<Vec<_>>>()
            })
            .optional()?;
        Ok(row
            .map(|values| {
                names
                    .into_iter()
                    .zip(values)
                    .filter(|(_, value)| *value != Value::Null)
                    .collect()
            })
            .unwrap_or_default())
    }

    fn filter_sql(query: &Query, args: &mut Vec<Value>) -> String {
        let mut sql = String::new();
        let list = |sql: &mut String, column: &str, values: Vec<String>, args: &mut Vec<Value>| {
            if values.is_empty() {
                return;
            }
            sql.push_str(&format!(
                " AND i.{column} IN ({})",
                vec!["?"; values.len()].join(",")
            ));
            args.extend(values.into_iter().map(Value::Text));
        };
        list(
            &mut sql,
            "kind",
            query.kinds.iter().map(|kind| (*kind).to_owned()).collect(),
            args,
        );
        list(&mut sql, "ext", query.extensions.clone(), args);
        if !query.folders.is_empty() {
            let parts: Vec<&str> = query
                .folders
                .iter()
                .map(|_| "(i.path >= ? AND i.path < ?)")
                .collect();
            sql.push_str(&format!(" AND ({})", parts.join(" OR ")));
            for folder in &query.folders {
                let (low, high) = subtree_bounds(folder);
                args.push(Value::Text(low));
                args.push(Value::Text(high));
            }
        }
        for tag in &query.tags {
            sql.push_str(
                " AND (',' || lower(replace(coalesce(i.tags, ''), ', ', ',')) || ',') LIKE ?",
            );
            args.push(Value::Text(format!("%,{tag},%")));
        }
        for word in &query.name_words {
            sql.push_str(" AND i.name LIKE ? ESCAPE '\\'");
            args.push(Value::Text(like_pattern(word)));
        }
        for (column, op, bound) in [
            ("modified", ">=", query.modified_after),
            ("modified", "<", query.modified_before),
            ("created", ">=", query.created_after),
            ("created", "<", query.created_before),
            ("size", ">=", query.size_min),
            ("size", "<=", query.size_max),
        ] {
            if let Some(bound) = bound {
                sql.push_str(&format!(" AND i.{column} {op} ?"));
                args.push(Value::Integer(bound));
            }
        }
        sql
    }

    const HIT_COLUMNS: &'static str =
        "i.id, i.path, i.name, i.kind, i.mime, i.is_dir, i.size, i.modified, i.last_used, i.title";

    fn hit(row: &rusqlite::Row<'_>, matched: Match) -> rusqlite::Result<Hit> {
        Ok(Hit {
            id: row.get(0)?,
            path: row.get(1)?,
            name: row.get(2)?,
            kind: row.get(3)?,
            mime: row.get(4)?,
            is_dir: row.get(5)?,
            size: row.get(6)?,
            modified: row.get(7)?,
            last_used: row.get(8)?,
            title: row.get(9)?,
            matched,
        })
    }

    /// Names (and titles and tags) containing every term, best first.
    fn name_hits(&self, query: &Query, terms: &[String], now: i64) -> rusqlite::Result<Vec<Hit>> {
        let mut args = Vec::new();
        let long: Vec<String> = terms
            .iter()
            .filter(|term| term.chars().count() >= 3)
            .map(|term| fts_phrase(term))
            .collect();
        let mut sql = format!(
            "SELECT {} FROM names JOIN items i ON i.id = names.rowid WHERE 1",
            Self::HIT_COLUMNS
        );
        if !long.is_empty() {
            sql.push_str(" AND names MATCH ?");
            args.push(Value::Text(long.join(" AND ")));
        }
        for term in terms.iter().filter(|term| term.chars().count() < 3) {
            sql.push_str(" AND names.name LIKE ? ESCAPE '\\'");
            args.push(Value::Text(like_pattern(term)));
        }
        sql.push_str(&Self::filter_sql(query, &mut args));
        sql.push_str(" LIMIT 5000");
        let mut hits: Vec<(i64, Hit)> = self
            .db
            .prepare_cached(&sql)?
            .query_map(params_from_iter(args), |row| Self::hit(row, Match::Name))?
            .filter_map(Result::ok)
            .map(|hit| (name_score(&hit, terms, now), hit))
            .collect();
        hits.sort_by_key(|(score, _)| *score);
        Ok(hits.into_iter().map(|(_, hit)| hit).collect())
    }

    /// Documents whose text holds every term (words as prefixes), by relevance.
    fn content_hits(&self, query: &Query, limit: usize) -> rusqlite::Result<Vec<Hit>> {
        let mut parts: Vec<String> = query
            .words
            .iter()
            .filter(|word| word.chars().any(char::is_alphanumeric))
            .map(|word| format!("{}*", fts_phrase(word)))
            .collect();
        parts.extend(query.phrases.iter().map(|phrase| fts_phrase(phrase)));
        if parts.is_empty() {
            return Ok(Vec::new());
        }
        let mut args = vec![Value::Text(parts.join(" AND "))];
        let mut sql = format!(
            "SELECT {} FROM content JOIN items i ON i.id = content.rowid WHERE content MATCH ?",
            Self::HIT_COLUMNS
        );
        sql.push_str(&Self::filter_sql(query, &mut args));
        sql.push_str(" ORDER BY bm25(content) LIMIT ?");
        args.push(Value::Integer(limit as i64));
        self.db
            .prepare_cached(&sql)?
            .query_map(params_from_iter(args), |row| Self::hit(row, Match::Content))?
            .collect()
    }

    /// Up to `limit` items: name matches first, then content matches (at
    /// least a third of the list when there are enough of them). A query
    /// with filters only lists the matching items, most recent first.
    pub fn search(&self, query: &Query, limit: usize, now: i64) -> rusqlite::Result<Vec<Hit>> {
        if limit == 0 || query.is_empty() {
            return Ok(Vec::new());
        }
        let exists = |hit: &Hit| Path::new(&hit.path).symlink_metadata().is_ok();
        let terms: Vec<String> = query
            .words
            .iter()
            .chain(&query.phrases)
            .map(|term| term.trim().to_owned())
            .filter(|term| !term.is_empty())
            .collect();
        if terms.is_empty() {
            let mut args = Vec::new();
            let mut sql = format!("SELECT {} FROM items i WHERE 1", Self::HIT_COLUMNS);
            sql.push_str(&Self::filter_sql(query, &mut args));
            sql.push_str(" ORDER BY max(i.modified, coalesce(i.last_used, 0)) DESC LIMIT ?");
            args.push(Value::Integer(limit as i64 * 2));
            let hits: Vec<Hit> = self
                .db
                .prepare_cached(&sql)?
                .query_map(params_from_iter(args), |row| Self::hit(row, Match::Filter))?
                .collect::<rusqlite::Result<_>>()?;
            return Ok(hits.into_iter().filter(exists).take(limit).collect());
        }
        let names = self.name_hits(query, &terms, now)?;
        let content: Vec<Hit> = self
            .content_hits(query, limit * 2)?
            .into_iter()
            .filter(|hit| !names.iter().any(|named| named.id == hit.id))
            .filter(exists)
            .take(limit)
            .collect();
        let name_slots = limit - content.len().min(limit / 3);
        let mut out: Vec<Hit> = names.into_iter().filter(exists).take(name_slots).collect();
        let rest = limit - out.len();
        out.extend(content.into_iter().take(rest));
        Ok(out)
    }
}

/// Lower is better: where the first term sits in the name (start, word
/// start, inside, only in title/tags), then shorter names, minus a bonus
/// for items used or changed lately.
fn name_score(hit: &Hit, terms: &[String], now: i64) -> i64 {
    let name = fold(&hit.name);
    let first = fold(&terms[0]);
    let whole = fold(&terms.join(" "));
    let position = if name.starts_with(&whole) {
        0
    } else {
        match name.find(&first) {
            Some(0) => 1,
            Some(at)
                if !name[..at]
                    .chars()
                    .next_back()
                    .is_some_and(char::is_alphanumeric) =>
            {
                2
            }
            Some(_) => 3,
            None => 4,
        }
    };
    let length = hit.name.chars().count().min(200) as i64;
    let recency = |when: Option<i64>, weight: i64| match when {
        Some(when) if when <= now => {
            let days = (now - when) / 86_400;
            if days < 30 {
                weight * (30 - days) / 30
            } else {
                0
            }
        }
        _ => 0,
    };
    let bonus = recency(hit.last_used, 1500) + recency(Some(hit.modified), 400);
    position * 10_000 + length * 10 - bonus
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::kind;
    use crate::query::parse;

    const NOW: i64 = 1_790_000_000;

    fn item(path: &str, modified: i64) -> Item {
        let name = Path::new(path)
            .file_name()
            .unwrap()
            .to_string_lossy()
            .into_owned();
        let ext = kind::extension(&name);
        let (kind, mime) = kind::classify(&ext, false, false);
        Item {
            path: path.to_owned(),
            name,
            ext,
            kind,
            mime,
            is_dir: false,
            size: 10,
            modified,
            created: None,
            tags: None,
            comment: None,
        }
    }

    fn names(hits: &[Hit]) -> Vec<String> {
        hits.iter().map(|hit| hit.name.clone()).collect()
    }

    /// Paths under a real folder so the existence check passes.
    struct Tree(std::path::PathBuf);
    impl Tree {
        fn new(tag: &str) -> Self {
            let dir = std::env::temp_dir()
                .join(format!("astrea-index-store-{tag}-{}", std::process::id()));
            let _ = std::fs::remove_dir_all(&dir);
            std::fs::create_dir_all(&dir).unwrap();
            Self(dir)
        }
        fn file(&self, name: &str) -> String {
            let path = self.0.join(name);
            std::fs::create_dir_all(path.parent().unwrap()).unwrap();
            std::fs::write(&path, b"x").unwrap();
            path.to_string_lossy().into_owned()
        }
    }
    impl Drop for Tree {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    #[test]
    fn name_search_ranks_prefix_word_start_substring_and_folds_accents() {
        let tree = Tree::new("rank");
        let store = Store::open_in_memory().unwrap();
        for name in [
            "myreport.txt",
            "Annual report.pdf",
            "report.odt",
            "Relatório final.odt",
        ] {
            store.upsert(&item(&tree.file(name), 0), false).unwrap();
        }
        let hits = store
            .search(&parse("report", NOW, Path::new("/")), 10, NOW)
            .unwrap();
        assert_eq!(
            names(&hits),
            ["report.odt", "Annual report.pdf", "myreport.txt"]
        );
        let accent = store
            .search(&parse("relatorio", NOW, Path::new("/")), 10, NOW)
            .unwrap();
        assert_eq!(names(&accent), ["Relatório final.odt"]);
        let short = store
            .search(&parse("an", NOW, Path::new("/")), 10, NOW)
            .unwrap();
        assert_eq!(names(&short), ["Annual report.pdf"]);
    }

    #[test]
    fn recently_used_items_rise_within_their_rank() {
        let tree = Tree::new("recent");
        let store = Store::open_in_memory().unwrap();
        let old = tree.file("notes-a.md");
        store.upsert(&item(&old, 0), false).unwrap();
        store
            .upsert(&item(&tree.file("notes.md"), 0), false)
            .unwrap();
        assert_eq!(
            names(
                &store
                    .search(&parse("notes", NOW, Path::new("/")), 5, NOW)
                    .unwrap()
            )[0],
            "notes.md"
        );
        store.note_used(&old, NOW - 3600).unwrap();
        assert_eq!(
            names(
                &store
                    .search(&parse("notes", NOW, Path::new("/")), 5, NOW)
                    .unwrap()
            )[0],
            "notes-a.md"
        );
    }

    #[test]
    fn content_matches_follow_name_matches_and_keep_slots() {
        let tree = Tree::new("content");
        let store = Store::open_in_memory().unwrap();
        let (doc, _) = store
            .upsert(&item(&tree.file("minutes.txt"), 5), true)
            .unwrap();
        for index in 0..10 {
            store
                .upsert(&item(&tree.file(&format!("budget-{index}.txt")), 0), false)
                .unwrap();
        }
        let found = Extracted {
            body: Some("The budget for the Astrea launch".into()),
            ..Default::default()
        };
        assert!(store.set_content(doc, 5, CONTENT_DONE, &found).unwrap());
        let hits = store
            .search(&parse("budget", NOW, Path::new("/")), 6, NOW)
            .unwrap();
        assert_eq!(hits.len(), 6);
        assert_eq!(hits.last().unwrap().name, "minutes.txt");
        assert_eq!(hits.last().unwrap().matched, Match::Content);
        // Prefix words and phrases.
        assert_eq!(
            names(
                &store
                    .search(&parse("astr", NOW, Path::new("/")), 6, NOW)
                    .unwrap()
            ),
            ["minutes.txt"]
        );
        assert_eq!(
            names(
                &store
                    .search(&parse("\"astrea launch\"", NOW, Path::new("/")), 6, NOW)
                    .unwrap()
            ),
            ["minutes.txt"]
        );
        assert!(
            store
                .search(&parse("\"launch astrea\"", NOW, Path::new("/")), 6, NOW)
                .unwrap()
                .is_empty()
        );
    }

    #[test]
    fn content_can_be_cleared_and_queued_again() {
        let tree = Tree::new("toggle");
        let store = Store::open_in_memory().unwrap();
        let (doc, _) = store
            .upsert(&item(&tree.file("minutes.txt"), 5), true)
            .unwrap();
        store
            .upsert(&item(&tree.file("photo.bin"), 5), false)
            .unwrap();
        let found = Extracted {
            body: Some("quarterly budget".into()),
            ..Default::default()
        };
        assert!(store.set_content(doc, 5, CONTENT_DONE, &found).unwrap());
        let budget = || {
            store
                .search(&parse("budget", NOW, Path::new("/")), 5, NOW)
                .unwrap()
                .len()
        };
        assert_eq!(budget(), 1);

        store.clear_content().unwrap();
        assert_eq!(budget(), 0);
        assert!(store.pending_content(0, 10).unwrap().is_empty());

        let queued = store
            .requeue_content(|kind, ext, _| kind::has_content(kind, ext))
            .unwrap();
        assert_eq!(queued, 1);
        let pending = store.pending_content(0, 10).unwrap();
        assert_eq!(pending.len(), 1);
        assert_eq!(pending[0].id, doc);
    }

    #[test]
    fn stale_content_results_are_dropped_and_changes_requeue() {
        let tree = Tree::new("stale");
        let store = Store::open_in_memory().unwrap();
        let path = tree.file("a.txt");
        let (id, _) = store.upsert(&item(&path, 1), true).unwrap();
        // The file changed before the importer finished.
        store.upsert(&item(&path, 2), true).unwrap();
        assert!(
            !store
                .set_content(id, 1, CONTENT_DONE, &Extracted::default())
                .unwrap()
        );
        assert_eq!(store.pending_content(0, 10).unwrap().len(), 1);
        assert!(
            store
                .set_content(id, 2, CONTENT_DONE, &Extracted::default())
                .unwrap()
        );
        assert!(store.pending_content(0, 10).unwrap().is_empty());
        let (_, changed) = store.upsert(&item(&path, 2), true).unwrap();
        assert!(!changed);
        assert!(store.pending_content(0, 10).unwrap().is_empty());
    }

    #[test]
    fn filters_select_kind_folder_date_size_and_tags() {
        let tree = Tree::new("filters");
        let store = Store::open_in_memory().unwrap();
        let mut photo = item(&tree.file("Pictures/beach.png"), NOW - 10);
        photo.size = 5 * 1024 * 1024;
        photo.tags = Some("Red, Holiday".into());
        store.upsert(&photo, false).unwrap();
        store
            .upsert(
                &item(&tree.file("Docs/beach.pdf"), NOW - 400 * 86_400),
                false,
            )
            .unwrap();
        let home = Path::new("/");
        let search = |text: &str| names(&store.search(&parse(text, NOW, home), 10, NOW).unwrap());
        assert_eq!(search("beach kind:image"), ["beach.png"]);
        assert_eq!(search("kind:pdf"), ["beach.pdf"]);
        assert_eq!(
            search(&format!("beach in:{}", tree.0.join("Docs").display())),
            ["beach.pdf"]
        );
        assert_eq!(search("date:today"), ["beach.png"]);
        assert_eq!(search("size:>1mb"), ["beach.png"]);
        assert_eq!(search("tag:holiday"), ["beach.png"]);
        assert_eq!(search("beach ext:pdf"), ["beach.pdf"]);
    }

    #[test]
    fn subtree_rename_keeps_ids_and_delete_removes_everything_below() {
        let tree = Tree::new("subtree");
        let store = Store::open_in_memory().unwrap();
        let root = tree.0.to_string_lossy().into_owned();
        let (id, _) = store
            .upsert(&item(&tree.file("Old/inner/a.txt"), 0), false)
            .unwrap();
        store
            .upsert(&item(&tree.file("Older/b.txt"), 0), false)
            .unwrap();
        assert_eq!(
            store
                .rename_subtree(&format!("{root}/Old"), &format!("{root}/New"))
                .unwrap(),
            1
        );
        assert_eq!(
            store.id_of(&format!("{root}/New/inner/a.txt")).unwrap(),
            Some(id)
        );
        assert!(
            store
                .id_of(&format!("{root}/Older/b.txt"))
                .unwrap()
                .is_some(),
            "sibling prefix untouched"
        );
        assert_eq!(store.delete_subtree(&format!("{root}/New")).unwrap(), 1);
        assert_eq!(store.counts().unwrap().items, 1);
        assert_eq!(store.signatures_under(&root).unwrap().len(), 1);
    }

    #[test]
    fn info_lists_known_attributes() {
        let store = Store::open_in_memory().unwrap();
        store.upsert(&item("/x/a.pdf", 3), true).unwrap();
        let info = store.info("/x/a.pdf").unwrap();
        assert!(info.contains(&("kind".to_owned(), Value::Text("pdf".into()))));
        assert!(
            !info.iter().any(|(name, _)| name == "title"),
            "nulls are left out"
        );
        assert!(store.info("/nope").unwrap().is_empty());
    }
}
