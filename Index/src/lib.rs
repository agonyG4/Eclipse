//! Astrea's file index: a Spotlight-style metadata and content index of the
//! user's files, kept current as they change.
//!
//! `astrea-indexd` owns the index (engine + D-Bus service
//! `org.astrea.Index`); `astrea-index` is its command-line client (find,
//! info, status, reindex), like mdfind/mdls/mdutil.
pub mod config;
pub mod crawl;
pub mod dbus;
pub mod engine;
pub mod extract;
pub mod kind;
pub mod query;
pub mod store;
pub mod watch;

pub fn now() -> i64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|since| since.as_secs() as i64)
        .unwrap_or(0)
}
