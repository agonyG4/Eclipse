//! The indexing engine: one writer thread owns the database and applies
//! crawls, file-system changes and importer results in batched
//! transactions; an inotify thread feeds it changes; an importer thread at
//! idle priority reads document contents.
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::mpsc::{self, Receiver, RecvTimeoutError, Sender};
use std::sync::{Arc, Condvar, Mutex};
use std::thread::JoinHandle;
use std::time::{Duration, Instant};

use crate::config::Config;
use crate::crawl;
use crate::extract::{self, Limits, Outcome};
use crate::store::{self, ContentJob, Extracted, Item, Store};
use crate::watch::{Change, Watcher};

/// Writes per transaction before a commit makes them visible.
const BATCH: usize = 2000;
const BATCH_TIME: Duration = Duration::from_millis(150);
/// Change notifications are coalesced to at most one per this interval.
const NOTIFY_INTERVAL: Duration = Duration::from_millis(500);
/// Importer batches waiting for the writer at most.
const MAXIMUM_IN_FLIGHT: usize = 4;
/// Memory is handed back to the system at most this often after bursts.
const TRIM_INTERVAL: Duration = Duration::from_secs(10);

#[derive(Clone, Debug, Default)]
pub struct Status {
    /// "starting", "crawling" or "ready".
    pub state: &'static str,
    pub revision: u64,
    pub watches: usize,
    /// Wall time of the last full crawl, and when it finished.
    pub crawl_seconds: f64,
    pub crawled_at: i64,
    pub error: Option<String>,
    /// The folders indexed by the current configuration.
    pub roots: Vec<PathBuf>,
}

enum Message {
    Changes(Vec<Change>),
    Content(Vec<(ContentJob, Outcome)>),
    Reindex(Option<PathBuf>),
    NoteUsed(String),
    Shutdown,
}

pub struct Options {
    pub config: Config,
    /// Re-read on Reindex when set.
    pub config_path: Option<PathBuf>,
    pub database: PathBuf,
    /// Called (on the writer thread) with the new revision after changes commit.
    pub on_change: Box<dyn Fn(u64) + Send>,
}

/// Wakes the importer when new documents are queued.
#[derive(Default)]
struct Wake {
    pending: Mutex<bool>,
    signal: Condvar,
}

impl Wake {
    fn notify(&self) {
        *self.pending.lock().unwrap() = true;
        self.signal.notify_all();
    }

    fn wait(&self, timeout: Duration) {
        let guard = self.pending.lock().unwrap();
        let (mut guard, _) = self
            .signal
            .wait_timeout_while(guard, timeout, |pending| !*pending)
            .unwrap();
        *guard = false;
    }
}

#[derive(Clone)]
pub struct Handle {
    tx: Sender<Message>,
    pub status: Arc<Mutex<Status>>,
    stop: Arc<AtomicBool>,
    wake: Arc<Wake>,
    writer: Arc<Mutex<Option<JoinHandle<()>>>>,
}

impl Handle {
    pub fn reindex(&self, path: Option<PathBuf>) {
        let _ = self.tx.send(Message::Reindex(path));
    }

    pub fn note_used(&self, path: &str) {
        let _ = self.tx.send(Message::NoteUsed(path.to_owned()));
    }

    pub fn status(&self) -> Status {
        self.status.lock().unwrap().clone()
    }

    /// Stops the writer and importer (the inotify reader dies with the process).
    pub fn shutdown(&self) {
        self.stop.store(true, Ordering::Relaxed);
        let _ = self.tx.send(Message::Shutdown);
        self.wake.notify();
        if let Some(writer) = self.writer.lock().unwrap().take() {
            let _ = writer.join();
        }
    }
}

/// Lowers the calling thread to idle CPU and I/O priority.
fn become_background() {
    // SAFETY: plain syscalls on the calling thread.
    unsafe {
        let thread = libc::syscall(libc::SYS_gettid) as libc::id_t;
        libc::setpriority(libc::PRIO_PROCESS, thread, 19);
        const IOPRIO_WHO_PROCESS: libc::c_long = 1;
        const IOPRIO_CLASS_IDLE: libc::c_long = 3;
        libc::syscall(
            libc::SYS_ioprio_set,
            IOPRIO_WHO_PROCESS,
            thread as libc::c_long,
            IOPRIO_CLASS_IDLE << 13,
        );
    }
}

pub fn start(options: Options) -> std::io::Result<Handle> {
    let store = Store::open(&options.database).map_err(std::io::Error::other)?;
    let watcher = Arc::new(Watcher::new()?);
    let (tx, rx) = mpsc::channel();
    let status = Arc::new(Mutex::new(Status {
        state: "starting",
        roots: options.config.roots.clone(),
        ..Default::default()
    }));
    let stop = Arc::new(AtomicBool::new(false));
    let wake = Arc::new(Wake::default());
    let in_flight = Arc::new(AtomicUsize::new(0));

    {
        let watcher = Arc::clone(&watcher);
        let tx = tx.clone();
        std::thread::Builder::new()
            .name("index-watch".into())
            .spawn(move || {
                let _ = watcher.run(&mut |changes| tx.send(Message::Changes(changes)).is_ok());
            })?;
    }
    {
        let tx = tx.clone();
        let database = options.database.clone();
        let (stop, wake, in_flight) =
            (Arc::clone(&stop), Arc::clone(&wake), Arc::clone(&in_flight));
        let limits = Limits {
            max_text: options.config.max_content_bytes,
            max_file: options.config.max_extract_file_bytes,
        };
        std::thread::Builder::new()
            .name("index-import".into())
            .spawn(move || importer(&database, &limits, &tx, &stop, &wake, &in_flight))?;
    }

    let writer = Writer {
        store,
        config: options.config,
        config_path: options.config_path,
        watcher,
        status: Arc::clone(&status),
        stop: Arc::clone(&stop),
        wake: Arc::clone(&wake),
        in_flight,
        on_change: options.on_change,
        dirty: false,
        queued_content: false,
        last_notify: Instant::now() - NOTIFY_INTERVAL,
        imported: false,
        last_trim: Instant::now(),
    };
    let writer = std::thread::Builder::new()
        .name("index-write".into())
        .spawn(move || writer.run(rx))?;
    Ok(Handle {
        tx,
        status,
        stop,
        wake,
        writer: Arc::new(Mutex::new(Some(writer))),
    })
}

/// Reads queued documents in id order and hands results to the writer.
/// After a full pass it waits for the writer to store them before looking
/// again, so nothing is read twice.
fn importer(
    database: &Path,
    limits: &Limits,
    tx: &Sender<Message>,
    stop: &AtomicBool,
    wake: &Wake,
    in_flight: &AtomicUsize,
) {
    become_background();
    let mut reader = None;
    let mut after = 0;
    while !stop.load(Ordering::Relaxed) {
        if reader.is_none() {
            reader = Store::open_reader(database).ok();
        }
        let jobs = reader
            .as_ref()
            .and_then(|reader| reader.pending_content(after, 16).ok())
            .unwrap_or_default();
        if jobs.is_empty() {
            if after == 0 {
                wake.wait(Duration::from_secs(30));
            } else {
                let started = Instant::now();
                while in_flight.load(Ordering::Acquire) > 0
                    && started.elapsed() < Duration::from_secs(10)
                {
                    std::thread::sleep(Duration::from_millis(20));
                }
                after = 0;
            }
            continue;
        }
        let mut results = Vec::with_capacity(jobs.len());
        for job in jobs {
            if stop.load(Ordering::Relaxed) {
                return;
            }
            after = job.id;
            let outcome = extract::extract(&job, limits);
            results.push((job, outcome));
        }
        // Keep only a few batches queued: extracted text is large.
        while in_flight.load(Ordering::Acquire) >= MAXIMUM_IN_FLIGHT
            && !stop.load(Ordering::Relaxed)
        {
            std::thread::sleep(Duration::from_millis(5));
        }
        in_flight.fetch_add(1, Ordering::AcqRel);
        if tx.send(Message::Content(results)).is_err() {
            return;
        }
    }
}

struct Writer {
    store: Store,
    config: Config,
    config_path: Option<PathBuf>,
    watcher: Arc<Watcher>,
    status: Arc<Mutex<Status>>,
    stop: Arc<AtomicBool>,
    wake: Arc<Wake>,
    in_flight: Arc<AtomicUsize>,
    on_change: Box<dyn Fn(u64) + Send>,
    /// Uncommitted or unannounced changes.
    dirty: bool,
    /// Documents were queued since the importer was last woken.
    queued_content: bool,
    last_notify: Instant,
    /// Importer results were stored since the last trim.
    imported: bool,
    last_trim: Instant,
}

impl Writer {
    fn run(mut self, rx: Receiver<Message>) {
        self.reconcile_all();
        loop {
            let mut timeout = if self.dirty {
                NOTIFY_INTERVAL.saturating_sub(self.last_notify.elapsed())
            } else {
                Duration::from_secs(3600)
            };
            if self.imported {
                // Come back to trim once the import burst is over.
                timeout = timeout.min(TRIM_INTERVAL.saturating_sub(self.last_trim.elapsed()));
            }
            let first = match rx.recv_timeout(timeout) {
                Ok(message) => Some(message),
                Err(RecvTimeoutError::Timeout) => None,
                Err(RecvTimeoutError::Disconnected) => return,
            };
            if let Some(first) = first
                && self.handle_batch(first, &rx)
            {
                self.finish_batch();
                return;
            }
            self.finish_batch();
        }
    }

    /// Applies `first` and whatever follows within the batch limits in one
    /// transaction. True when asked to shut down.
    fn handle_batch(&mut self, first: Message, rx: &Receiver<Message>) -> bool {
        let _ = self.store.begin();
        let started = Instant::now();
        let mut message = first;
        let mut applied = 0;
        loop {
            match message {
                Message::Shutdown => return true,
                other => applied += self.apply(other),
            }
            if applied >= BATCH || started.elapsed() >= BATCH_TIME {
                break;
            }
            match rx.try_recv() {
                Ok(next) => message = next,
                Err(_) => break,
            }
        }
        false
    }

    fn finish_batch(&mut self) {
        if self.imported
            && self.in_flight.load(Ordering::Acquire) == 0
            && self.last_trim.elapsed() >= TRIM_INTERVAL
        {
            self.imported = false;
            self.last_trim = Instant::now();
            // SAFETY: plain allocator call.
            unsafe { libc::malloc_trim(0) };
        }
        if self.store.in_transaction()
            && let Err(error) = self.store.commit()
        {
            self.status.lock().unwrap().error = Some(error.to_string());
        }
        if self.queued_content {
            self.queued_content = false;
            self.wake.notify();
        }
        if self.dirty && self.last_notify.elapsed() >= NOTIFY_INTERVAL {
            self.dirty = false;
            self.last_notify = Instant::now();
            let revision = {
                let mut status = self.status.lock().unwrap();
                status.revision += 1;
                status.watches = self.watcher.watch_count();
                status.revision
            };
            (self.on_change)(revision);
        }
    }

    /// Commits what is pending so readers see progress during long crawls.
    fn checkpoint(&mut self) {
        if self.store.in_transaction() {
            let _ = self.store.commit();
            if self.queued_content {
                self.queued_content = false;
                self.wake.notify();
            }
            let _ = self.store.begin();
        }
    }

    /// Takes a reloaded configuration; turning content indexing off drops
    /// the stored text, turning it on queues the documents again.
    fn reconfigure(&mut self, config: Config) {
        let content_changed = config.content != self.config.content;
        self.config = config;
        {
            let mut status = self.status.lock().unwrap();
            status.error = None;
            status.roots = self.config.roots.clone();
        }
        if !content_changed {
            return;
        }
        if !self.config.content {
            let _ = self.store.clear_content();
        } else {
            let limit = self.config.max_extract_file_bytes;
            let queued = self.store.requeue_content(|kind, ext, size| {
                size as u64 <= limit && crate::kind::has_content(kind, ext)
            });
            self.queued_content |= queued.unwrap_or(0) > 0;
        }
        self.dirty = true;
    }

    fn wants_content(&self, item: &Item) -> bool {
        self.config.content
            && !item.is_dir
            && item.size > 0
            && item.size as u64 <= self.config.max_extract_file_bytes
            && crate::kind::has_content(item.kind, &item.ext)
    }

    fn upsert(&mut self, item: &Item) {
        let wants = self.wants_content(item);
        if let Ok((_, changed)) = self.store.upsert(item, wants) {
            self.dirty = true;
            self.queued_content |= changed && wants;
        }
    }

    fn delete(&mut self, path: &Path) {
        let path = path.to_string_lossy();
        if self.store.delete_subtree(&path).unwrap_or(0) > 0 {
            self.dirty = true;
        }
    }

    fn apply(&mut self, message: Message) -> usize {
        match message {
            Message::Changes(changes) => {
                let count = changes.len();
                for change in changes {
                    self.apply_change(change);
                }
                count
            }
            Message::Content(results) => {
                self.in_flight.fetch_sub(1, Ordering::AcqRel);
                self.imported = true;
                let count = results.len();
                for (job, outcome) in results {
                    let (state, found) = match outcome {
                        Outcome::Found(found) => (store::CONTENT_DONE, found),
                        Outcome::Nothing => (store::CONTENT_NONE, Extracted::default()),
                        Outcome::Failed => (store::CONTENT_FAILED, Extracted::default()),
                    };
                    if self
                        .store
                        .set_content(job.id, job.modified, state, &found)
                        .unwrap_or(false)
                    {
                        self.dirty = true;
                    }
                }
                count
            }
            Message::Reindex(path) => {
                if let Some(config_path) = &self.config_path {
                    match Config::load(config_path) {
                        Ok(config) => self.reconfigure(config),
                        Err(error) => self.status.lock().unwrap().error = Some(error),
                    }
                }
                match path {
                    Some(path)
                        if self.config.covers(&path) || self.config.roots.contains(&path) =>
                    {
                        self.reconcile(&path)
                    }
                    _ => self.reconcile_all(),
                }
                BATCH
            }
            Message::NoteUsed(path) => {
                if self.store.note_used(&path, crate::now()).unwrap_or(false) {
                    self.dirty = true;
                }
                1
            }
            Message::Shutdown => 0,
        }
    }

    fn apply_change(&mut self, change: Change) {
        match change {
            Change::Updated { path, is_dir } => {
                if !self.config.covers(&path) {
                    return;
                }
                if is_dir && Config::opted_out(&path) {
                    self.watcher.remove_tree(&path);
                    self.delete(&path);
                    return;
                }
                let known = self
                    .store
                    .id_of(&path.to_string_lossy())
                    .ok()
                    .flatten()
                    .is_some();
                match crawl::stat_item(&path) {
                    Some(item) => {
                        self.upsert(&item);
                        if item.is_dir && !known {
                            // Its contents may predate the watch.
                            self.reconcile(&path);
                        }
                    }
                    None => self.delete(&path),
                }
            }
            Change::Removed(path) => {
                self.watcher.remove_tree(&path);
                self.delete(&path);
            }
            Change::Renamed { from, to, is_dir } => {
                if !self.config.covers(&to) {
                    if is_dir {
                        self.watcher.remove_tree(&to);
                    }
                    self.delete(&from);
                    return;
                }
                let from_text = from.to_string_lossy();
                let known = self.store.id_of(&from_text).ok().flatten().is_some();
                if known
                    && self
                        .store
                        .rename_subtree(&from_text, &to.to_string_lossy())
                        .is_ok()
                {
                    self.dirty = true;
                    if let Some(item) = crawl::stat_item(&to) {
                        self.upsert(&item);
                    }
                } else {
                    self.apply_change(Change::Updated { path: to, is_dir });
                }
            }
            Change::Overflow => self.reconcile_all(),
        }
    }

    /// Brings `root`'s subtree in line with the disk.
    fn reconcile(&mut self, root: &Path) {
        let root_text = root.to_string_lossy().into_owned();
        let known = self.store.signatures_under(&root_text).unwrap_or_default();
        self.reconcile_with(&[root.to_path_buf()], known);
    }

    /// Re-walks every root; also drops items no root covers any more.
    fn reconcile_all(&mut self) {
        self.status.lock().unwrap().state = "crawling";
        let started = Instant::now();
        let outer = self.store.in_transaction();
        if !outer {
            let _ = self.store.begin();
        }
        let known = self.store.signatures_under("").unwrap_or_default();
        let roots = self.config.roots.clone();
        self.reconcile_with(&roots, known);
        if outer {
            self.checkpoint();
        } else {
            let _ = self.store.commit();
            self.wake.notify();
        }
        self.dirty = true;
        let mut status = self.status.lock().unwrap();
        status.state = "ready";
        status.crawl_seconds = started.elapsed().as_secs_f64();
        status.crawled_at = crate::now();
        status.watches = self.watcher.watch_count();
    }

    /// Walks `roots`, writing what changed as it goes; whatever `known`
    /// still holds afterwards is gone from disk.
    fn reconcile_with(
        &mut self,
        roots: &[PathBuf],
        mut known: std::collections::HashMap<String, store::Signature>,
    ) {
        let mut writes = 0usize;
        let stop = Arc::clone(&self.stop);
        let watcher = Arc::clone(&self.watcher);
        let config = self.config.clone();
        for root in roots {
            crawl::walk(
                &config,
                root,
                &|| !stop.load(Ordering::Relaxed),
                &mut |dir| {
                    let _ = watcher.add(dir);
                },
                &mut |item| {
                    let unchanged = known
                        .remove(&item.path)
                        .is_some_and(|old| old.modified == item.modified && old.size == item.size);
                    if !unchanged {
                        self.upsert(&item);
                        writes += 1;
                        if writes.is_multiple_of(5000) {
                            self.checkpoint();
                        }
                    }
                },
            );
            // A subtree reconcile covers its root item too.
            if !config.roots.contains(root)
                && let Some(item) = crawl::stat_item(root)
            {
                known.remove(&item.path);
                self.upsert(&item);
            }
        }
        for (_, signature) in known {
            let _ = self.store.delete_id(signature.id);
            self.dirty = true;
            writes += 1;
            if writes.is_multiple_of(5000) {
                self.checkpoint();
            }
        }
        // A crawl allocates and frees a lot; give it back to the system.
        // SAFETY: plain allocator call.
        unsafe { libc::malloc_trim(0) };
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::query::parse;
    use std::fs;

    struct Fixture {
        root: PathBuf,
        database: PathBuf,
        handle: Handle,
        changes: Arc<AtomicUsize>,
    }

    impl Fixture {
        fn new(tag: &str, setup: impl FnOnce(&Path)) -> Self {
            let base = std::env::temp_dir()
                .join(format!("astrea-index-engine-{tag}-{}", std::process::id()));
            let _ = fs::remove_dir_all(&base);
            let root = base.join("home");
            fs::create_dir_all(&root).unwrap();
            setup(&root);
            let database = base.join("index.sqlite");
            let changes = Arc::new(AtomicUsize::new(0));
            let counter = Arc::clone(&changes);
            let handle = start(Options {
                config: Config::with_roots(vec![root.clone()]),
                config_path: None,
                database: database.clone(),
                on_change: Box::new(move |_| {
                    counter.fetch_add(1, Ordering::Relaxed);
                }),
            })
            .unwrap();
            Self {
                root,
                database,
                handle,
                changes,
            }
        }

        fn search(&self, text: &str) -> Vec<String> {
            let reader = Store::open_reader(&self.database).unwrap();
            let query = parse(text, crate::now(), &self.root);
            let mut paths: Vec<String> = reader
                .search(&query, 50, crate::now())
                .unwrap()
                .into_iter()
                .map(|hit| {
                    hit.path
                        .strip_prefix(&format!("{}/", self.root.display()))
                        .unwrap_or(&hit.path)
                        .to_owned()
                })
                .collect();
            paths.sort();
            paths
        }

        /// Polls until `text` finds exactly `expected` (sorted paths).
        fn wait_for(&self, text: &str, expected: &[&str]) {
            let deadline = Instant::now() + Duration::from_secs(10);
            loop {
                let found = self.search(text);
                if found == expected {
                    return;
                }
                assert!(
                    Instant::now() < deadline,
                    "{text:?}: expected {expected:?}, found {found:?}"
                );
                std::thread::sleep(Duration::from_millis(50));
            }
        }
    }

    impl Drop for Fixture {
        fn drop(&mut self) {
            self.handle.shutdown();
            let _ = fs::remove_dir_all(self.root.parent().unwrap());
        }
    }

    #[test]
    fn crawls_imports_and_follows_live_changes() {
        let fixture = Fixture::new("live", |root| {
            fs::create_dir_all(root.join("Projects/old")).unwrap();
            fs::write(
                root.join("Projects/old/plan.md"),
                "migrate the quokka colony",
            )
            .unwrap();
            fs::create_dir_all(root.join(".secret")).unwrap();
            fs::write(root.join(".secret/plan.md"), "hidden").unwrap();
        });
        fixture.wait_for("plan", &["Projects/old/plan.md"]);
        fixture.wait_for("quokka", &["Projects/old/plan.md"]);

        // A new file, written after the crawl.
        fs::write(fixture.root.join("notes.txt"), "the zebra crossing").unwrap();
        fixture.wait_for("zebra", &["notes.txt"]);

        // A folder renamed: items move, content stays searchable.
        fs::rename(
            fixture.root.join("Projects/old"),
            fixture.root.join("Projects/new"),
        )
        .unwrap();
        fixture.wait_for("quokka", &["Projects/new/plan.md"]);
        // Files created inside the renamed folder are still seen.
        fs::write(fixture.root.join("Projects/new/later.txt"), "x").unwrap();
        fixture.wait_for("later", &["Projects/new/later.txt"]);

        // A folder created with contents (as by an archive extraction or mv).
        let staging = fixture.root.parent().unwrap().join("staging");
        fs::create_dir_all(staging.join("deep")).unwrap();
        fs::write(staging.join("deep/moved-in.txt"), "x").unwrap();
        fs::rename(&staging, fixture.root.join("Arrived")).unwrap();
        fixture.wait_for("moved-in", &["Arrived/deep/moved-in.txt"]);

        // Moved out of the indexed tree (as to the Trash) and deleted.
        fs::rename(
            fixture.root.join("notes.txt"),
            fixture.root.join(".trash-notes.txt"),
        )
        .unwrap();
        fixture.wait_for("zebra", &[]);
        fs::remove_dir_all(fixture.root.join("Projects")).unwrap();
        fixture.wait_for("plan", &[]);
        assert!(fixture.changes.load(Ordering::Relaxed) > 0);
        assert_eq!(fixture.handle.status().state, "ready");
    }

    #[test]
    fn a_restart_reconciles_changes_made_while_stopped() {
        let base;
        {
            let fixture = Fixture::new("restart", |root| {
                fs::write(root.join("kept.txt"), "x").unwrap()
            });
            fixture.wait_for("kept", &["kept.txt"]);
            base = fixture.root.parent().unwrap().to_path_buf();
            fixture.handle.shutdown();
            // Changes while the daemon is down.
            fs::remove_file(fixture.root.join("kept.txt")).unwrap();
            fs::write(fixture.root.join("added.txt"), "x").unwrap();
            let handle = start(Options {
                config: Config::with_roots(vec![fixture.root.clone()]),
                config_path: None,
                database: fixture.database.clone(),
                on_change: Box::new(|_| {}),
            })
            .unwrap();
            fixture.wait_for("kept", &[]);
            fixture.wait_for("added", &["added.txt"]);
            handle.shutdown();
        }
        assert!(!base.exists());
    }
}
