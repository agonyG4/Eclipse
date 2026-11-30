//! The session-bus API: `org.astrea.Index` at `/org/astrea/Index`,
//! interface `org.astrea.Index1`.
//!
//! - `Search(query s, limit u) -> aa{sv}`: results best first; each has
//!   path, name, folder, kind, mime, isDir, size, modified, match ("name",
//!   "content" or "filter") and, when known, lastUsed and title.
//! - `Info(path s) -> a{sv}`: every stored attribute of one item.
//! - `Status() -> a{sv}`: state, items, pendingContent, withContent,
//!   revision, watches, crawlSeconds, crawledAt, roots.
//! - `Reindex(path s)`: re-reads the configuration and reconciles `path`
//!   (or everything when empty).
//! - `NoteUsed(path s)`: the user opened `path` (ranks it higher).
//! - signal `Changed(revision t)`: the index changed (coalesced).
use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

use rusqlite::types::Value as SqlValue;
use zbus::fdo;
use zbus::zvariant::{OwnedValue, Str};

use crate::engine::Handle;
use crate::query;
use crate::store::{Hit, Store};

pub const BUS_NAME: &str = "org.astrea.Index";
pub const OBJECT_PATH: &str = "/org/astrea/Index";
pub const INTERFACE: &str = "org.astrea.Index1";
pub const MAXIMUM_LIMIT: u32 = 2_000;

pub type Attributes = HashMap<String, OwnedValue>;

fn text(value: impl Into<String>) -> OwnedValue {
    OwnedValue::from(Str::from(value.into()))
}

/// The parent folder for display, `~` for the home folder.
pub fn display_folder(path: &str, home: &str) -> String {
    let parent = Path::new(path)
        .parent()
        .map(|parent| parent.to_string_lossy().into_owned())
        .unwrap_or_default();
    match parent.strip_prefix(home) {
        Some(rest) if !home.is_empty() && (rest.is_empty() || rest.starts_with('/')) => {
            format!("~{rest}")
        }
        _ => parent,
    }
}

pub fn hit_attributes(hit: &Hit, home: &str) -> Attributes {
    let mut map = Attributes::new();
    map.insert("path".into(), text(hit.path.clone()));
    map.insert("name".into(), text(hit.name.clone()));
    map.insert("folder".into(), text(display_folder(&hit.path, home)));
    map.insert("kind".into(), text(hit.kind.clone()));
    map.insert("mime".into(), text(hit.mime.clone()));
    map.insert("isDir".into(), OwnedValue::from(hit.is_dir));
    map.insert("size".into(), OwnedValue::from(hit.size));
    map.insert("modified".into(), OwnedValue::from(hit.modified));
    map.insert("match".into(), text(hit.matched.as_str()));
    if let Some(last_used) = hit.last_used {
        map.insert("lastUsed".into(), OwnedValue::from(last_used));
    }
    if let Some(title) = &hit.title {
        map.insert("title".into(), text(title.clone()));
    }
    map
}

pub struct Service {
    reader: Mutex<Option<Store>>,
    database: PathBuf,
    engine: Handle,
    roots: Vec<String>,
    home: PathBuf,
}

impl Service {
    pub fn new(database: PathBuf, engine: Handle, roots: Vec<String>, home: PathBuf) -> Self {
        Self {
            reader: Mutex::new(None),
            database,
            engine,
            roots,
            home,
        }
    }

    fn with_reader<T>(&self, work: impl FnOnce(&Store) -> rusqlite::Result<T>) -> fdo::Result<T> {
        let mut reader = self.reader.lock().unwrap();
        if reader.is_none() {
            *reader = Some(
                Store::open_reader(&self.database)
                    .map_err(|error| fdo::Error::Failed(error.to_string()))?,
            );
        }
        work(reader.as_ref().unwrap()).map_err(|error| fdo::Error::Failed(error.to_string()))
    }
}

#[zbus::interface(name = "org.astrea.Index1")]
impl Service {
    fn search(&self, query: &str, limit: u32) -> fdo::Result<Vec<Attributes>> {
        let now = crate::now();
        let parsed = query::parse(query, now, &self.home);
        let limit = limit.clamp(1, MAXIMUM_LIMIT) as usize;
        let hits = self.with_reader(|store| store.search(&parsed, limit, now))?;
        let home = self.home.to_string_lossy();
        Ok(hits.iter().map(|hit| hit_attributes(hit, &home)).collect())
    }

    fn info(&self, path: &str) -> fdo::Result<Attributes> {
        let rows = self.with_reader(|store| store.info(path))?;
        Ok(rows
            .into_iter()
            .filter_map(|(name, value)| {
                let value = match value {
                    SqlValue::Integer(number) => OwnedValue::from(number),
                    SqlValue::Real(number) => OwnedValue::from(number),
                    SqlValue::Text(string) => text(string),
                    SqlValue::Null | SqlValue::Blob(_) => return None,
                };
                Some((name, value))
            })
            .collect())
    }

    fn status(&self) -> fdo::Result<Attributes> {
        let counts = self.with_reader(Store::counts)?;
        let status = self.engine.status();
        let mut map = Attributes::new();
        map.insert("state".into(), text(status.state));
        map.insert("items".into(), OwnedValue::from(counts.items));
        map.insert(
            "pendingContent".into(),
            OwnedValue::from(counts.pending_content),
        );
        map.insert("withContent".into(), OwnedValue::from(counts.with_content));
        map.insert("revision".into(), OwnedValue::from(status.revision));
        map.insert("watches".into(), OwnedValue::from(status.watches as u64));
        map.insert(
            "crawlSeconds".into(),
            OwnedValue::from(status.crawl_seconds),
        );
        map.insert("crawledAt".into(), OwnedValue::from(status.crawled_at));
        map.insert("roots".into(), text(self.roots.join(":")));
        if let Some(error) = status.error {
            map.insert("error".into(), text(error));
        }
        Ok(map)
    }

    fn reindex(&self, path: &str) {
        self.engine
            .reindex((!path.is_empty()).then(|| PathBuf::from(path)));
    }

    fn note_used(&self, path: &str) {
        self.engine.note_used(path);
    }

    #[zbus(signal)]
    async fn changed(
        emitter: &zbus::object_server::SignalEmitter<'_>,
        revision: u64,
    ) -> zbus::Result<()>;
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn folders_under_home_use_a_tilde() {
        assert_eq!(display_folder("/home/a/Docs/x.txt", "/home/a"), "~/Docs");
        assert_eq!(display_folder("/home/a/x.txt", "/home/a"), "~");
        assert_eq!(display_folder("/home/ab/x.txt", "/home/a"), "/home/ab");
        assert_eq!(display_folder("/mnt/x.txt", "/home/a"), "/mnt");
    }
}
