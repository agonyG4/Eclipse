//! Live updates through inotify: one watch per indexed folder (the crawl
//! adds them), events translated to paths, renames paired by cookie.
use std::collections::HashMap;
use std::ffi::{CString, OsStr};
use std::io;
use std::os::fd::{AsRawFd, FromRawFd, OwnedFd};
use std::os::unix::ffi::OsStrExt;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Change {
    /// Created, written, or its attributes (tags, mode, times) changed.
    Updated {
        path: PathBuf,
        is_dir: bool,
    },
    Removed(PathBuf),
    Renamed {
        from: PathBuf,
        to: PathBuf,
        is_dir: bool,
    },
    /// The kernel queue overflowed: events were lost, reconcile everything.
    Overflow,
}

const MASK: u32 = libc::IN_CREATE
    | libc::IN_CLOSE_WRITE
    | libc::IN_ATTRIB
    | libc::IN_DELETE
    | libc::IN_MOVED_FROM
    | libc::IN_MOVED_TO
    | libc::IN_DELETE_SELF
    | libc::IN_ONLYDIR
    | libc::IN_DONT_FOLLOW
    | libc::IN_EXCL_UNLINK;

#[derive(Default)]
struct Watches {
    by_descriptor: HashMap<i32, PathBuf>,
    by_path: HashMap<PathBuf, i32>,
}

pub struct Watcher {
    fd: OwnedFd,
    watches: Mutex<Watches>,
}

impl Watcher {
    pub fn new() -> io::Result<Self> {
        // SAFETY: plain syscall; the result is checked.
        let fd = unsafe { libc::inotify_init1(libc::IN_CLOEXEC) };
        if fd < 0 {
            return Err(io::Error::last_os_error());
        }
        // SAFETY: fd is a fresh descriptor we own.
        Ok(Self {
            fd: unsafe { OwnedFd::from_raw_fd(fd) },
            watches: Mutex::default(),
        })
    }

    pub fn watch_count(&self) -> usize {
        self.watches.lock().unwrap().by_path.len()
    }

    pub fn add(&self, dir: &Path) -> io::Result<()> {
        let path =
            CString::new(dir.as_os_str().as_bytes()).map_err(|_| io::ErrorKind::InvalidInput)?;
        // SAFETY: path is a valid C string for the call.
        let descriptor =
            unsafe { libc::inotify_add_watch(self.fd.as_raw_fd(), path.as_ptr(), MASK) };
        if descriptor < 0 {
            return Err(io::Error::last_os_error());
        }
        let mut watches = self.watches.lock().unwrap();
        if let Some(old) = watches.by_descriptor.insert(descriptor, dir.to_path_buf())
            && old != dir
        {
            watches.by_path.remove(&old);
        }
        watches.by_path.insert(dir.to_path_buf(), descriptor);
        Ok(())
    }

    /// Stops watching `dir` and the folders under it.
    pub fn remove_tree(&self, dir: &Path) {
        let mut watches = self.watches.lock().unwrap();
        let gone: Vec<(PathBuf, i32)> = watches
            .by_path
            .iter()
            .filter(|(path, _)| path.starts_with(dir))
            .map(|(path, wd)| (path.clone(), *wd))
            .collect();
        for (path, descriptor) in gone {
            watches.by_path.remove(&path);
            watches.by_descriptor.remove(&descriptor);
            // SAFETY: removing a watch we added; failure (already gone) is harmless.
            unsafe { libc::inotify_rm_watch(self.fd.as_raw_fd(), descriptor) };
        }
    }

    /// A watch follows its folder's inode through a move; only our path
    /// names for it and its subfolders change.
    fn rename_tree(&self, from: &Path, to: &Path) {
        let mut watches = self.watches.lock().unwrap();
        let moved: Vec<(PathBuf, i32)> = watches
            .by_path
            .iter()
            .filter(|(path, _)| path.starts_with(from))
            .map(|(path, wd)| (path.clone(), *wd))
            .collect();
        for (old, descriptor) in moved {
            let new = to.join(old.strip_prefix(from).unwrap_or(Path::new("")));
            watches.by_path.remove(&old);
            watches.by_path.insert(new.clone(), descriptor);
            watches.by_descriptor.insert(descriptor, new);
        }
    }

    /// Blocks reading events and hands each read's changes to `deliver`
    /// until it returns false or the descriptor fails.
    pub fn run(&self, deliver: &mut dyn FnMut(Vec<Change>) -> bool) -> io::Result<()> {
        let mut buffer = vec![0u8; 64 * 1024];
        loop {
            // SAFETY: the buffer outlives the call and its length is passed.
            let read = unsafe {
                libc::read(
                    self.fd.as_raw_fd(),
                    buffer.as_mut_ptr().cast(),
                    buffer.len(),
                )
            };
            if read < 0 {
                let error = io::Error::last_os_error();
                if error.kind() == io::ErrorKind::Interrupted {
                    continue;
                }
                return Err(error);
            }
            let changes = self.translate(&buffer[..read as usize]);
            if !changes.is_empty() && !deliver(changes) {
                return Ok(());
            }
        }
    }

    fn translate(&self, bytes: &[u8]) -> Vec<Change> {
        const HEADER: usize = std::mem::size_of::<libc::inotify_event>();
        let mut changes = Vec::new();
        let mut moved_from: Vec<(u32, PathBuf, bool)> = Vec::new();
        let mut offset = 0;
        while offset + HEADER <= bytes.len() {
            // SAFETY: the kernel writes whole events; read_unaligned copes with alignment.
            let event: libc::inotify_event =
                unsafe { std::ptr::read_unaligned(bytes[offset..].as_ptr().cast()) };
            let name_bytes = &bytes[offset + HEADER..offset + HEADER + event.len as usize];
            offset += HEADER + event.len as usize;
            let name = OsStr::from_bytes(
                name_bytes
                    .split(|byte| *byte == 0)
                    .next()
                    .unwrap_or_default(),
            );
            if event.mask & libc::IN_Q_OVERFLOW != 0 {
                changes.push(Change::Overflow);
                continue;
            }
            if event.mask & libc::IN_IGNORED != 0 {
                let mut watches = self.watches.lock().unwrap();
                if let Some(path) = watches.by_descriptor.remove(&event.wd)
                    && watches.by_path.get(&path) == Some(&event.wd)
                {
                    watches.by_path.remove(&path);
                }
                continue;
            }
            let Some(dir) = self
                .watches
                .lock()
                .unwrap()
                .by_descriptor
                .get(&event.wd)
                .cloned()
            else {
                continue;
            };
            if event.mask & libc::IN_DELETE_SELF != 0 {
                changes.push(Change::Removed(dir));
                continue;
            }
            if name.is_empty() {
                continue;
            }
            let path = dir.join(name);
            let is_dir = event.mask & libc::IN_ISDIR != 0;
            if event.mask & libc::IN_MOVED_FROM != 0 {
                moved_from.push((event.cookie, path, is_dir));
            } else if event.mask & libc::IN_MOVED_TO != 0 {
                match moved_from
                    .iter()
                    .position(|(cookie, _, _)| *cookie == event.cookie)
                {
                    Some(at) => {
                        let (_, from, _) = moved_from.remove(at);
                        if is_dir {
                            self.rename_tree(&from, &path);
                        }
                        changes.push(Change::Renamed {
                            from,
                            to: path,
                            is_dir,
                        });
                    }
                    None => changes.push(Change::Updated { path, is_dir }),
                }
            } else if event.mask & libc::IN_DELETE != 0 {
                changes.push(Change::Removed(path));
            } else {
                changes.push(Change::Updated { path, is_dir });
            }
        }
        // Moved somewhere we do not watch: gone as far as the index goes.
        for (_, path, is_dir) in moved_from {
            if is_dir {
                self.remove_tree(&path);
            }
            changes.push(Change::Removed(path));
        }
        changes
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;
    use std::sync::Arc;
    use std::sync::mpsc;
    use std::time::Duration;

    #[test]
    fn reports_creates_writes_renames_and_removals() {
        let root = std::env::temp_dir().join(format!("astrea-index-watch-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("dir")).unwrap();
        let watcher = Arc::new(Watcher::new().unwrap());
        watcher.add(&root).unwrap();
        watcher.add(&root.join("dir")).unwrap();
        let (tx, rx) = mpsc::channel();
        let reader = Arc::clone(&watcher);
        std::thread::spawn(move || {
            let _ = reader
                .run(&mut |changes| changes.into_iter().all(|change| tx.send(change).is_ok()));
        });

        fs::write(root.join("a.txt"), b"x").unwrap();
        fs::rename(root.join("a.txt"), root.join("b.txt")).unwrap();
        fs::rename(root.join("dir"), root.join("moved")).unwrap();
        fs::write(root.join("moved/inner.txt"), b"y").unwrap();
        fs::remove_file(root.join("b.txt")).unwrap();

        let mut seen = Vec::new();
        while let Ok(change) = rx.recv_timeout(Duration::from_millis(500)) {
            seen.push(change);
        }
        let updated = |name: &str| Change::Updated {
            path: root.join(name),
            is_dir: false,
        };
        assert!(seen.contains(&updated("a.txt")), "{seen:?}");
        assert!(seen.contains(&Change::Renamed {
            from: root.join("a.txt"),
            to: root.join("b.txt"),
            is_dir: false
        }));
        assert!(seen.contains(&Change::Renamed {
            from: root.join("dir"),
            to: root.join("moved"),
            is_dir: true
        }));
        // The moved folder's watch now reports under its new name.
        assert!(seen.contains(&updated("moved/inner.txt")), "{seen:?}");
        assert!(seen.contains(&Change::Removed(root.join("b.txt"))));
        fs::remove_dir_all(root).unwrap();
    }
}
