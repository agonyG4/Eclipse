//! Bounded process metadata reads for application identity resolution.
use core::{ffi::c_void, slice};
use std::os::unix::ffi::OsStrExt;
use std::{
    fs::{self, File},
    io::{self, Read},
    path::{Path, PathBuf},
};

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Bytes {
    data: *const u8,
    size: usize,
}

impl Bytes {
    pub(super) fn view(data: &[u8]) -> Self {
        Self {
            data: data.as_ptr(),
            size: data.len(),
        }
    }
    pub(super) unsafe fn read<'a>(self) -> &'a [u8] {
        if self.data.is_null() || self.size == 0 || self.size > isize::MAX as usize {
            &[]
        } else {
            unsafe { slice::from_raw_parts(self.data, self.size) }
        }
    }
}
pub(super) fn read_bounded(path: &Path, limit: u64) -> io::Result<Vec<u8>> {
    let mut bytes = Vec::new();
    File::open(path)?.take(limit).read_to_end(&mut bytes)?;
    Ok(bytes)
}
fn parent(dir: &Path) -> i64 {
    let Ok(status) = read_bounded(&dir.join("status"), 64 * 1024) else {
        return 0;
    };
    status
        .split(|&b| b == b'\n')
        .find_map(|line| {
            line.strip_prefix(b"PPid:").map(|value| {
                std::str::from_utf8(value)
                    .ok()
                    .and_then(|s| s.trim().parse().ok())
                    .unwrap_or(0)
            })
        })
        .unwrap_or(0)
}

pub(super) fn process_dir(root: &Path, pid: i64) -> PathBuf {
    root.join(pid.to_string())
}

pub(super) fn environment_entries(data: &[u8]) -> impl Iterator<Item = (&[u8], &[u8])> {
    data.split_inclusive(|&b| b == 0).filter_map(|entry| {
        let entry = entry.strip_suffix(&[0])?;
        let pos = entry.iter().position(|&b| b == b'=')?;
        if pos == 0 {
            return None;
        }
        Some((&entry[..pos], &entry[pos + 1..]))
    })
}

type Emit = extern "C" fn(*mut c_void, u8, Bytes, Bytes);

/// # Safety
/// Root is a readable native path; callbacks copy borrowed byte views synchronously.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_inspect_process(
    root: Bytes,
    pid: i64,
    emit: Emit,
    ctx: *mut c_void,
) -> i64 {
    if pid <= 0 {
        return 0;
    }
    let path = Path::new(std::ffi::OsStr::from_bytes(unsafe { root.read() }));
    let dir = process_dir(path, pid);
    if !dir.is_dir() {
        return 0;
    }
    let ppid = parent(&dir);
    if let Ok(mut data) = read_bounded(&dir.join("cmdline"), 4096) {
        for byte in &mut data {
            if *byte == 0 {
                *byte = b' ';
            }
        }
        emit(ctx, 0, Bytes::view(&data), Bytes::view(&[]));
    }
    if let Ok(data) = read_bounded(&dir.join("environ"), 32768) {
        for (key, value) in environment_entries(&data) {
            emit(ctx, 1, Bytes::view(key), Bytes::view(value));
        }
    }
    let link = dir.join("cwd");
    if link.exists() {
        if let Ok(target) = fs::read_link(&link) {
            let absolute = if target.is_absolute() {
                target
            } else {
                dir.join(target)
            };
            emit(
                ctx,
                2,
                Bytes::view(absolute.as_os_str().as_bytes()),
                Bytes::view(&[]),
            );
        }
    }
    ppid
}

/// # Safety
/// Root is a readable native path. The callback must not unwind.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_process_ancestors(
    root: Bytes,
    pid: i64,
    depth: i32,
    emit: extern "C" fn(*mut c_void, i64),
    ctx: *mut c_void,
) {
    if pid <= 0 {
        return;
    }
    let root = Path::new(std::ffi::OsStr::from_bytes(unsafe { root.read() }));
    let mut current = pid;
    for _ in 0..depth {
        let ppid = parent(&process_dir(root, current));
        if ppid <= 0 || ppid == current {
            break;
        }
        emit(ctx, ppid);
        current = ppid;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn environment_only_accepts_complete_entries() {
        let parsed: Vec<_> =
            environment_entries(b"KEY=one=two\0EMPTY=\0=invalid\0TRUNCATED=x").collect();
        assert_eq!(
            parsed,
            vec![(&b"KEY"[..], &b"one=two"[..]), (&b"EMPTY"[..], &b""[..])]
        );
    }
    #[test]
    fn status_read_is_bounded_and_uses_parent_only() {
        let dir = std::env::temp_dir().join(format!("astrea-proc-{}", std::process::id()));
        fs::create_dir(&dir).unwrap();
        fs::write(dir.join("status"), b"Name:\ttest\nPPid:\t42\nPid:\t123\n").unwrap();
        assert_eq!(parent(&dir), 42);
        assert_eq!(read_bounded(&dir.join("status"), 4).unwrap(), b"Name");
        fs::remove_file(dir.join("status")).unwrap();
        fs::remove_dir(dir).unwrap();
    }
}
