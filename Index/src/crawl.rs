//! Walking the roots and turning directory entries into index items.
use std::ffi::CString;
use std::os::unix::ffi::OsStrExt;
use std::os::unix::fs::MetadataExt;
use std::path::Path;

use crate::config::Config;
use crate::kind;
use crate::store::Item;

/// How deep a walk goes below a root; protects against pathological trees.
const MAXIMUM_DEPTH: usize = 64;

fn xattr(path: &Path, name: &str) -> Option<String> {
    let path = CString::new(path.as_os_str().as_bytes()).ok()?;
    let name = CString::new(name).ok()?;
    let mut buffer = vec![0u8; 1024];
    // SAFETY: the buffer outlives the call and its length is passed.
    let length = unsafe {
        libc::lgetxattr(
            path.as_ptr(),
            name.as_ptr(),
            buffer.as_mut_ptr().cast(),
            buffer.len(),
        )
    };
    if length <= 0 {
        return None;
    }
    buffer.truncate(length as usize);
    let text = String::from_utf8_lossy(&buffer)
        .trim_matches(char::from(0))
        .trim()
        .to_owned();
    (!text.is_empty()).then_some(text)
}

/// The item for `path` from its lstat metadata (links are not followed).
pub fn item_from(path: &Path, metadata: &std::fs::Metadata) -> Item {
    let name = path
        .file_name()
        .map(|name| name.to_string_lossy().into_owned())
        .unwrap_or_default();
    let is_dir = metadata.is_dir();
    let ext = if is_dir {
        String::new()
    } else {
        kind::extension(&name)
    };
    let executable = metadata.is_file() && metadata.mode() & 0o111 != 0;
    let (kind, mime) = kind::classify(&ext, is_dir, executable);
    Item {
        path: path.to_string_lossy().into_owned(),
        name,
        ext,
        kind,
        mime,
        is_dir,
        size: if is_dir { 0 } else { metadata.len() as i64 },
        modified: metadata.mtime(),
        created: metadata.created().ok().and_then(|time| {
            time.duration_since(std::time::UNIX_EPOCH)
                .ok()
                .map(|since| since.as_secs() as i64)
        }),
        // The freedesktop conventions for Finder-style tags and comments.
        tags: xattr(path, "user.xdg.tags"),
        comment: xattr(path, "user.xdg.comment"),
    }
}

pub fn stat_item(path: &Path) -> Option<Item> {
    std::fs::symlink_metadata(path)
        .ok()
        .map(|metadata| item_from(path, &metadata))
}

/// Calls `visit` for every indexable entry under `root` (not `root` itself)
/// and `enter` for every folder walked into, root included. Stops early
/// when `keep_going` turns false.
pub fn walk(
    config: &Config,
    root: &Path,
    keep_going: &dyn Fn() -> bool,
    enter: &mut dyn FnMut(&Path),
    visit: &mut dyn FnMut(Item),
) {
    if Config::opted_out(root) {
        return;
    }
    enter(root);
    let mut stack = vec![(root.to_path_buf(), 0usize)];
    while let Some((dir, depth)) = stack.pop() {
        if !keep_going() {
            return;
        }
        let Ok(entries) = std::fs::read_dir(&dir) else {
            continue;
        };
        for entry in entries.flatten() {
            let name = entry.file_name();
            let name = name.to_string_lossy();
            let path = entry.path();
            let Ok(metadata) = entry.metadata() else {
                continue;
            };
            let is_dir = metadata.is_dir();
            if config.excluded(&path, &name, is_dir) || (is_dir && Config::opted_out(&path)) {
                continue;
            }
            if is_dir && depth + 1 < MAXIMUM_DEPTH {
                enter(&path);
                stack.push((path.clone(), depth + 1));
            }
            visit(item_from(&path, &metadata));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;

    #[test]
    fn walks_indexable_entries_and_skips_opted_out_folders() {
        let root = std::env::temp_dir().join(format!("astrea-index-crawl-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        for dir in [
            "Docs/sub",
            ".hidden",
            "proj/target/debug",
            "cache",
            "Photos.noindex",
            "Private",
        ] {
            fs::create_dir_all(root.join(dir)).unwrap();
        }
        for file in [
            "Docs/a.txt",
            "Docs/sub/b.pdf",
            ".hidden/c",
            "proj/target/debug/d",
            "cache/e",
            "Photos.noindex/f.png",
            "Private/g",
        ] {
            fs::write(root.join(file), b"hi").unwrap();
        }
        fs::write(
            root.join("cache/CACHEDIR.TAG"),
            b"Signature: 8a477f597d28d172789f06886806bc55",
        )
        .unwrap();
        fs::write(root.join("Private/.metadata_never_index"), b"").unwrap();
        std::os::unix::fs::symlink(root.join("Docs"), root.join("link")).unwrap();

        let config = Config::with_roots(vec![root.clone()]);
        let mut entered = Vec::new();
        let mut items = Vec::new();
        walk(
            &config,
            &root,
            &|| true,
            &mut |dir| entered.push(dir.to_path_buf()),
            &mut |item| items.push(item),
        );
        let mut found: Vec<String> = items
            .iter()
            .map(|item| {
                item.path
                    .strip_prefix(&format!("{}/", root.display()))
                    .unwrap()
                    .to_owned()
            })
            .collect();
        found.sort();
        assert_eq!(
            found,
            [
                "Docs",
                "Docs/a.txt",
                "Docs/sub",
                "Docs/sub/b.pdf",
                "link",
                "proj"
            ]
        );
        assert_eq!(
            entered.len(),
            4,
            "root, Docs, Docs/sub, proj; links are not followed"
        );
        let pdf = items.iter().find(|item| item.name == "b.pdf").unwrap();
        assert_eq!((pdf.kind, pdf.size, pdf.is_dir), (kind::PDF, 2, false));
        fs::remove_dir_all(root).unwrap();
    }
}
