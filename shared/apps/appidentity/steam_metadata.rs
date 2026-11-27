//! Steam library discovery and metadata parsing, independent of Qt.
use super::process_inspector::{Bytes, read_bounded};
use std::{
    ffi::{OsStr, c_void},
    fs,
    os::unix::ffi::OsStrExt,
    path::{Path, PathBuf},
};

const MAX_METADATA: u64 = 4 * 1024 * 1024;
const ROOTS: [&str; 3] = [".steam/steam", ".steam/root", ".local/share/Steam"];

fn field<'a>(line: &'a str, key: &str) -> Option<&'a str> {
    let needle = format!("\"{key}\"");
    let lower = line.to_ascii_lowercase();
    for (pos, _) in lower.match_indices(&needle) {
        let rest = &line[pos + needle.len()..];
        let trimmed = rest.trim_start();
        if trimmed.len() == rest.len() {
            continue;
        }
        let Some(quoted) = trimmed.strip_prefix('"') else {
            continue;
        };
        if let Some((value, _)) = quoted.split_once('"') {
            if !value.is_empty() {
                return Some(value);
            }
        }
    }
    None
}

fn libraries(root: &Path) -> Vec<PathBuf> {
    let mut result = vec![root.to_owned()];
    if let Ok(bytes) = read_bounded(&root.join("steamapps/libraryfolders.vdf"), MAX_METADATA) {
        for line in String::from_utf8_lossy(&bytes).lines() {
            if let Some(value) = field(line, "path") {
                let path = PathBuf::from(value);
                if path.is_dir() && !result.contains(&path) {
                    result.push(path);
                }
            }
        }
    }
    result
}

#[derive(Default, Debug, PartialEq, Eq)]
struct App {
    id: String,
    name: String,
    install_dir: String,
}

fn manifest(path: &Path) -> Option<App> {
    let bytes = read_bounded(path, MAX_METADATA).ok()?;
    let mut app = App::default();
    for line in String::from_utf8_lossy(&bytes).lines() {
        if let Some(id) = field(line, "appid") {
            app.id = id.into();
        } else if let Some(name) = field(line, "name") {
            app.name = name.into();
        } else if let Some(dir) = field(line, "installdir") {
            app.install_dir = dir.into();
        }
    }
    (!app.id.is_empty()).then_some(app)
}

type Emit = extern "C" fn(*mut c_void, u8, Bytes, Bytes, Bytes, Bytes);
fn emit_path(emit: Emit, ctx: *mut c_void, kind: u8, path: &Path) {
    let empty = Bytes::view(&[]);
    emit(
        ctx,
        kind,
        Bytes::view(path.as_os_str().as_bytes()),
        empty,
        empty,
        empty,
    );
}

/// # Safety
/// The native home path is borrowed for this call; callbacks copy all byte views.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_scan_steam(home: Bytes, emit: Emit, ctx: *mut c_void) {
    let home = Path::new(OsStr::from_bytes(unsafe { home.read() }));
    let Some(root) = ROOTS.iter().map(|p| home.join(p)).find(|p| p.is_dir()) else {
        return;
    };
    emit_path(emit, ctx, 0, &root);
    for library in libraries(&root) {
        emit_path(emit, ctx, 1, &library);
        let apps = library.join("steamapps");
        let Ok(entries) = fs::read_dir(&apps) else {
            continue;
        };
        emit_path(emit, ctx, 2, &apps);
        let mut manifests: Vec<_> = entries
            .flatten()
            .map(|e| e.path())
            .filter(|p| {
                let Some(name) = p.file_name().and_then(OsStr::to_str) else {
                    return false;
                };
                !name.starts_with('.')
                    && name.starts_with("appmanifest_")
                    && name.ends_with(".acf")
                    && p.is_file()
            })
            .collect();
        manifests.sort_by(|a, b| a.file_name().cmp(&b.file_name()));
        for path in manifests {
            if let Some(app) = manifest(&path) {
                emit(
                    ctx,
                    3,
                    Bytes::view(app.id.as_bytes()),
                    Bytes::view(app.name.as_bytes()),
                    Bytes::view(app.install_dir.as_bytes()),
                    Bytes::view(library.as_os_str().as_bytes()),
                );
            }
        }
    }
}

/// # Safety
/// All byte views are borrowed; callback copies the returned path.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_find_steam_icon(
    home: Bytes,
    root: Bytes,
    id: Bytes,
    emit: extern "C" fn(*mut c_void, Bytes),
    ctx: *mut c_void,
) {
    let home = Path::new(OsStr::from_bytes(unsafe { home.read() }));
    let root_bytes = unsafe { root.read() };
    let root = Path::new(OsStr::from_bytes(root_bytes));
    let Ok(id) = std::str::from_utf8(unsafe { id.read() }) else {
        return;
    };
    if id.is_empty() || !id.bytes().all(|b| b.is_ascii_digit()) {
        return;
    }
    let theme = PathBuf::from(format!(
        "/usr/share/icons/hicolor/48x48/apps/steam_icon_{id}.png"
    ));
    let path = if theme.is_file() {
        Some(theme)
    } else {
        let cache = |root: &Path| root.join("appcache/librarycache").join(id).join("icon.png");
        (!root_bytes.is_empty())
            .then(|| cache(root))
            .into_iter()
            .chain(ROOTS.iter().map(|p| cache(&home.join(p))))
            .find(|p| p.is_file())
    };
    if let Some(path) = path {
        emit(ctx, Bytes::view(path.as_os_str().as_bytes()));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn fields_require_whitespace_and_match_case_insensitively() {
        assert_eq!(field(" \"AppID\"\t\"123\"", "appid"), Some("123"));
        assert_eq!(field("\"appid\"\"123\"", "appid"), None);
        assert_eq!(
            field("\"name\" \"A Game With Spaces\"", "name"),
            Some("A Game With Spaces")
        );
        assert_eq!(field("\"name\" \"\"", "name"), None);
    }
    #[test]
    fn library_discovery_deduplicates_and_manifest_preserves_names() {
        let dir = std::env::temp_dir().join(format!("astrea-steam-test-{}", std::process::id()));
        fs::create_dir_all(dir.join("steamapps")).unwrap();
        let extra = dir.join("extra library");
        fs::create_dir_all(&extra).unwrap();
        fs::write(
            dir.join("steamapps/libraryfolders.vdf"),
            format!(
                "\"path\" \"{}\"\n\"path\" \"{}\"\n\"path\" \"/does-not-exist-astrea\"",
                extra.display(),
                extra.display()
            ),
        )
        .unwrap();
        assert_eq!(libraries(&dir), vec![dir.clone(), extra]);
        let path = dir.join("steamapps/appmanifest_123.acf");
        fs::write(
            &path,
            "\"appid\" \"123\"\n\"name\" \"Test Game\"\n\"installdir\" \"Test\"",
        )
        .unwrap();
        assert_eq!(
            manifest(&path),
            Some(App {
                id: "123".into(),
                name: "Test Game".into(),
                install_dir: "Test".into()
            })
        );
        fs::remove_dir_all(dir).unwrap();
    }
}
