//! Name index of the user's folders, shared by every shell search surface.
//!
//! The index is a flat list of names under a few roots (the XDG user folders),
//! walked a bounded depth deep. Searching is a substring match ranked prefix
//! first, then word starts, then the rest; shorter names first within a rank.
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};

use cxx_qt_lib::{QString, QStringList};

#[cxx::bridge(namespace = "Astrea::System::RustFiles")]
pub(crate) mod ffi {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        #[namespace = ""]
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        #[namespace = ""]
        type QStringList = cxx_qt_lib::QStringList;
    }

    struct FileHit {
        name: QString,
        path: QString,
        /// Parent folder for display, with the home prefix shown as "~".
        folder: QString,
        is_dir: bool,
    }

    extern "Rust" {
        type FileIndex;
        type IndexCancel;

        fn new_index_cancel() -> Box<IndexCancel>;
        fn cancel(self: &IndexCancel);

        fn empty_file_index() -> Box<FileIndex>;
        /// Walks `roots` (blocking: call it off the UI thread).
        fn build_file_index(
            roots: &QStringList,
            max_depth: u32,
            max_entries: u32,
            cancel: &IndexCancel,
        ) -> Box<FileIndex>;
        fn len(self: &FileIndex) -> usize;
        fn search(self: &FileIndex, query: &QString, limit: u32, home: &QString) -> Vec<FileHit>;
    }
}

pub struct IndexCancel(AtomicBool);

impl IndexCancel {
    fn cancel(&self) {
        self.0.store(true, Ordering::Relaxed);
    }

    fn cancelled(&self) -> bool {
        self.0.load(Ordering::Relaxed)
    }
}

fn new_index_cancel() -> Box<IndexCancel> {
    Box::new(IndexCancel(AtomicBool::new(false)))
}

struct Entry {
    name: String,
    folded: String,
    path: PathBuf,
}

#[derive(Default)]
pub struct FileIndex {
    entries: Vec<Entry>,
}

fn empty_file_index() -> Box<FileIndex> {
    Box::default()
}

fn build_file_index(
    roots: &QStringList,
    max_depth: u32,
    max_entries: u32,
    cancel: &IndexCancel,
) -> Box<FileIndex> {
    let roots: Vec<PathBuf> = roots.iter().map(|root| PathBuf::from(root.to_string())).collect();
    Box::new(FileIndex::build(&roots, max_depth, max_entries as usize, cancel))
}

/// Folders a person never looks for by name: caches, VCS data, dependencies.
fn skipped(name: &str) -> bool {
    name.starts_with('.') || name == "node_modules" || name == "__pycache__"
}

impl FileIndex {
    fn build(roots: &[PathBuf], max_depth: u32, max_entries: usize, cancel: &IndexCancel) -> Self {
        let mut entries = Vec::new();
        let mut seen: Vec<&PathBuf> = Vec::new();
        for root in roots {
            if seen.contains(&root) {
                continue;
            }
            seen.push(root);
            // Breadth-first so a hit limit keeps shallow, likely-wanted files.
            let mut level = vec![root.clone()];
            for _ in 0..max_depth {
                let mut next = Vec::new();
                for dir in level {
                    if cancel.cancelled() || entries.len() >= max_entries {
                        return Self { entries };
                    }
                    let Ok(read) = std::fs::read_dir(&dir) else { continue };
                    for item in read.flatten() {
                        let name = item.file_name().to_string_lossy().into_owned();
                        if skipped(&name) {
                            continue;
                        }
                        let path = item.path();
                        // file_type does not follow links: no cycles.
                        if item.file_type().is_ok_and(|kind| kind.is_dir()) {
                            next.push(path.clone());
                        }
                        entries.push(Entry { folded: fold(&name), name, path });
                        if entries.len() >= max_entries {
                            return Self { entries };
                        }
                    }
                }
                level = next;
            }
        }
        Self { entries }
    }

    fn len(&self) -> usize {
        self.entries.len()
    }

    fn ranked(&self, query: &str, limit: usize) -> Vec<&Entry> {
        let needle = fold(query.trim());
        if needle.chars().count() < 2 || limit == 0 {
            return Vec::new();
        }
        let mut scored: Vec<(usize, &Entry)> = self
            .entries
            .iter()
            .filter_map(|entry| {
                let at = entry.folded.find(&needle)?;
                let word_start = at > 0
                    && !entry.folded[..at]
                        .chars()
                        .next_back()
                        .is_some_and(char::is_alphanumeric);
                let rank = if at == 0 { 0 } else if word_start { 1 } else { 2 };
                Some((rank * 1000 + entry.name.chars().count().min(999), entry))
            })
            .collect();
        scored.sort_by_key(|(score, _)| *score);
        scored
            .into_iter()
            .map(|(_, entry)| entry)
            // Files deleted since the last walk drop out here.
            .filter(|entry| entry.path.symlink_metadata().is_ok())
            .take(limit)
            .collect()
    }

    fn search(&self, query: &QString, limit: u32, home: &QString) -> Vec<ffi::FileHit> {
        let home = home.to_string();
        self.ranked(&query.to_string(), limit as usize)
            .into_iter()
            .map(|entry| {
                let parent = entry.path.parent().unwrap_or(Path::new("/"));
                ffi::FileHit {
                    name: QString::from(entry.name.as_str()),
                    path: QString::from(entry.path.to_string_lossy().as_ref()),
                    folder: QString::from(display_folder(parent, &home).as_str()),
                    is_dir: entry.path.is_dir(),
                }
            })
            .collect()
    }
}

fn fold(text: &str) -> String {
    text.to_lowercase()
}

fn display_folder(folder: &Path, home: &str) -> String {
    let folder = folder.to_string_lossy();
    if !home.is_empty() {
        if let Some(rest) = folder.strip_prefix(home) {
            if rest.is_empty() || rest.starts_with('/') {
                return format!("~{rest}");
            }
        }
    }
    folder.into_owned()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;

    fn scratch(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("astrea-file-index-{name}-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn names(index: &FileIndex, query: &str) -> Vec<String> {
        index.ranked(query, 10).into_iter().map(|entry| entry.name.clone()).collect()
    }

    #[test]
    fn ranks_prefix_then_word_start_then_substring() {
        let root = scratch("rank");
        for name in ["myreport.txt", "annual report.pdf", "report.odt", "reports-2026"] {
            fs::write(root.join(name), b"").unwrap();
        }
        let index = FileIndex::build(&[root.clone()], 4, 100, &IndexCancel(AtomicBool::new(false)));
        assert_eq!(
            names(&index, "Report"),
            ["report.odt", "reports-2026", "annual report.pdf", "myreport.txt"]
        );
        assert!(names(&index, "r").is_empty(), "one letter is too broad");
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn skips_hidden_and_dependency_folders_and_respects_depth() {
        let root = scratch("skip");
        fs::create_dir_all(root.join(".git/notes")).unwrap();
        fs::create_dir_all(root.join("node_modules/notes")).unwrap();
        fs::create_dir_all(root.join("a/b/c/d")).unwrap();
        fs::write(root.join("a/notes.md"), b"").unwrap();
        fs::write(root.join("a/b/c/d/notes-deep.md"), b"").unwrap();
        let index = FileIndex::build(&[root.clone()], 4, 100, &IndexCancel(AtomicBool::new(false)));
        assert_eq!(names(&index, "notes"), ["notes.md"]);
        let deeper = FileIndex::build(&[root.clone()], 5, 100, &IndexCancel(AtomicBool::new(false)));
        assert_eq!(names(&deeper, "notes"), ["notes.md", "notes-deep.md"]);
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn stops_at_the_entry_limit_and_when_cancelled() {
        let root = scratch("limit");
        for i in 0..20 {
            fs::write(root.join(format!("file{i}")), b"").unwrap();
        }
        let index = FileIndex::build(&[root.clone()], 4, 5, &IndexCancel(AtomicBool::new(false)));
        assert_eq!(index.len(), 5);
        let cancelled = FileIndex::build(&[root.clone()], 4, 100, &IndexCancel(AtomicBool::new(true)));
        assert_eq!(cancelled.len(), 0);
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn deleted_files_drop_out_of_results() {
        let root = scratch("deleted");
        fs::write(root.join("gone.txt"), b"").unwrap();
        let index = FileIndex::build(&[root.clone()], 4, 100, &IndexCancel(AtomicBool::new(false)));
        fs::remove_file(root.join("gone.txt")).unwrap();
        assert!(names(&index, "gone").is_empty());
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn folders_under_home_display_with_a_tilde() {
        assert_eq!(display_folder(Path::new("/home/a/Documents"), "/home/a"), "~/Documents");
        assert_eq!(display_folder(Path::new("/home/a"), "/home/a"), "~");
        assert_eq!(display_folder(Path::new("/home/ab/x"), "/home/a"), "/home/ab/x");
        assert_eq!(display_folder(Path::new("/mnt/x"), ""), "/mnt/x");
    }
}
