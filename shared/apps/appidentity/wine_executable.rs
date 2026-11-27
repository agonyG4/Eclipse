//! Wine process identity and host executable path resolution.
use super::process_inspector::{Bytes, environment_entries, process_dir, read_bounded};
use std::{
    ffi::{OsStr, c_void},
    fs,
    os::unix::ffi::OsStrExt,
    path::{Path, PathBuf},
};

fn exe_stem(name: &str) -> Option<&str> {
    let (stem, suffix) = name.rsplit_once('.')?;
    suffix.eq_ignore_ascii_case("exe").then_some(stem)
}

fn basename(path: &str) -> &str {
    path.rsplit(['/', '\\']).next().unwrap_or("")
}

fn parse_stem<'a>(cmdline: &'a str, class: &'a str) -> Option<&'a str> {
    if let Some(stem) = exe_stem(class.rsplit('/').next().unwrap_or("")) {
        return Some(stem);
    }
    cmdline
        .split(|c: char| c.is_whitespace() || matches!(c, '/' | '\\' | '"' | '\''))
        .filter(|part| {
            !["wine.exe", "wine64.exe", "steam.exe"]
                .iter()
                .any(|ignored| part.eq_ignore_ascii_case(ignored))
        })
        .filter_map(exe_stem)
        .next_back()
}

fn argv_zero(root: &Path, pid: i64) -> Option<String> {
    if pid <= 0 {
        return None;
    }
    let bytes = read_bounded(&process_dir(root, pid).join("cmdline"), 4096).ok()?;
    let argv = bytes.split(|b| *b == 0).next()?;
    (!argv.is_empty()).then(|| String::from_utf8_lossy(argv).into_owned())
}

fn find_process(root: &Path, name: &str, preferred: i64) -> i64 {
    let name = basename(name);
    if name.is_empty() {
        return 0;
    }
    let wanted = name.to_lowercase();
    let matches =
        |pid| argv_zero(root, pid).is_some_and(|argv| basename(&argv).to_lowercase() == wanted);
    if preferred > 0 && matches(preferred) {
        return preferred;
    }
    let Ok(entries) = fs::read_dir(root) else {
        return 0;
    };
    // Deterministic fallback matching the previous highest-PID policy.
    let mut pids: Vec<i64> = entries
        .flatten()
        .filter_map(|e| {
            e.file_name()
                .to_str()?
                .parse::<i64>()
                .ok()
                .filter(|pid| *pid > 0)
        })
        .collect();
    pids.sort_unstable_by(|a, b| b.cmp(a));
    pids.into_iter().find(|pid| matches(*pid)).unwrap_or(0)
}

fn translate(path: &str, prefix: &Path) -> Option<PathBuf> {
    let bytes = path.as_bytes();
    if prefix.as_os_str().is_empty()
        || bytes.len() < 3
        || !bytes[0].is_ascii_alphabetic()
        || bytes[1] != b':'
        || !matches!(bytes[2], b'/' | b'\\')
    {
        return None;
    }
    let drive = format!("{}:", char::from(bytes[0].to_ascii_lowercase()));
    let rest = path[3..].replace('\\', "/");
    // Keep leading separators within the drive mapping rather than replacing the base.
    let mut mapped = prefix.join("dosdevices").join(drive);
    mapped.push(rest.trim_start_matches('/'));
    Some(mapped)
}

fn host_path(root: &Path, pid: i64, home: &Path) -> Option<PathBuf> {
    let executable = argv_zero(root, pid)?;
    let candidate = if executable.starts_with('/') {
        PathBuf::from(&executable)
    } else {
        let dir = process_dir(root, pid);
        let env = read_bounded(&dir.join("environ"), 256 * 1024).unwrap_or_default();
        let prefix = environment_entries(&env)
            .find(|(key, value)| *key == b"WINEPREFIX" && !value.is_empty())
            .map(|(_, value)| PathBuf::from(OsStr::from_bytes(value)))
            .unwrap_or_else(|| home.join(".wine"));
        match translate(&executable, &prefix) {
            Some(path) => path,
            None => {
                let cwd = fs::read_link(dir.join("cwd")).ok()?;
                let cwd = if cwd.is_absolute() {
                    cwd
                } else {
                    dir.join(cwd)
                };
                cwd.join(executable.replace('\\', "/"))
            }
        }
    };
    if candidate.is_file() {
        candidate.canonicalize().ok()
    } else {
        None
    }
}

type Emit = extern "C" fn(*mut c_void, Bytes);
fn emit_path(path: Option<PathBuf>, emit: Emit, ctx: *mut c_void) {
    if let Some(path) = path {
        emit(ctx, Bytes::view(path.as_os_str().as_bytes()));
    }
}

/// # Safety
/// Byte views are borrowed for this call and callbacks copy the output.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_wine_parse_stem(
    cmdline: Bytes,
    class: Bytes,
    emit: Emit,
    ctx: *mut c_void,
) {
    let cmdline = String::from_utf8_lossy(unsafe { cmdline.read() });
    let class = String::from_utf8_lossy(unsafe { class.read() });
    if let Some(stem) = parse_stem(&cmdline, &class) {
        emit(ctx, Bytes::view(stem.as_bytes()));
    }
}

/// # Safety
/// Byte views must be valid during this call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_wine_find_process(root: Bytes, name: Bytes, preferred: i64) -> i64 {
    let root = Path::new(OsStr::from_bytes(unsafe { root.read() }));
    let name = String::from_utf8_lossy(unsafe { name.read() });
    find_process(root, &name, preferred)
}

/// # Safety
/// Byte views are valid during this call; callbacks copy the output.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_wine_translate(
    path: Bytes,
    prefix: Bytes,
    emit: Emit,
    ctx: *mut c_void,
) {
    let path = String::from_utf8_lossy(unsafe { path.read() });
    let prefix = Path::new(OsStr::from_bytes(unsafe { prefix.read() }));
    emit_path(translate(&path, prefix), emit, ctx);
}

/// # Safety
/// Byte views are valid during this call; callbacks copy the output.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_wine_host_path(
    root: Bytes,
    pid: i64,
    home: Bytes,
    emit: Emit,
    ctx: *mut c_void,
) {
    let root = Path::new(OsStr::from_bytes(unsafe { root.read() }));
    let home = Path::new(OsStr::from_bytes(unsafe { home.read() }));
    emit_path(host_path(root, pid, home), emit, ctx);
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn class_precedence_and_wine_wrappers_are_excluded() {
        assert_eq!(
            parse_stem("wine64.exe C:\\games\\Game.EXE steam.exe", ""),
            Some("Game")
        );
        assert_eq!(parse_stem("game.exe", "App.Exe"), Some("App"));
        assert_eq!(parse_stem("wine.exe steam.exe", ""), None);
    }
    #[test]
    fn drive_translation_preserves_spaces_and_rejects_non_drive_paths() {
        assert_eq!(
            translate("Z:\\home\\a b\\x.exe", Path::new("/p")),
            Some(PathBuf::from("/p/dosdevices/z:/home/a b/x.exe"))
        );
        assert_eq!(translate("x.exe", Path::new("/p")), None);
    }
    #[test]
    fn process_selection_prefers_exact_pid_then_highest_match() {
        let dir = std::env::temp_dir().join(format!("astrea-wine-test-{}", std::process::id()));
        for (pid, argv) in [
            (100, "proxy"),
            (200, "C:\\game\\foo.exe"),
            (300, "D:\\FOO.EXE"),
        ] {
            let p = dir.join(pid.to_string());
            fs::create_dir_all(&p).unwrap();
            fs::write(p.join("cmdline"), format!("{argv}\0arg\0")).unwrap();
        }
        assert_eq!(find_process(&dir, "foo.exe", 100), 300);
        assert_eq!(find_process(&dir, "foo.exe", 200), 200);
        assert_eq!(find_process(&dir, "bar.exe", 100), 0);
        fs::remove_dir_all(dir).unwrap();
    }
}
