//! Shared, locked transactions for the Astrea theme configuration.

mod store;

pub use store::{ThemeConfigError, ThemeConfigStore};

#[cfg(feature = "ffi")]
use std::os::unix::ffi::OsStringExt;
#[cfg(feature = "ffi")]
use std::path::PathBuf;

/// Atomically changes the appearance preference, preserving all other keys.
/// Returns false on invalid input or a failed transaction.
///
/// # Safety
/// `path` and `preference` must point to readable bytes of the specified lengths.
#[cfg(feature = "ffi")]
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_theme_set_preference(
    path: *const u8,
    path_len: usize,
    preference: *const u8,
    preference_len: usize,
) -> bool {
    if path.is_null()
        || path_len == 0
        || path_len > isize::MAX as usize
        || preference.is_null()
        || preference_len > isize::MAX as usize
    {
        return false;
    }
    // SAFETY: The caller guarantees both buffers are valid for this call.
    let (path, preference) = unsafe {
        (
            std::slice::from_raw_parts(path, path_len),
            std::slice::from_raw_parts(preference, preference_len),
        )
    };
    if path.contains(&0) {
        return false;
    }
    let value = match preference {
        b"auto" => "auto",
        b"light" => "light",
        b"dark" => "dark",
        _ => return false,
    };
    let path = PathBuf::from(std::ffi::OsString::from_vec(path.to_vec()));
    ThemeConfigStore::new(path)
        .patch_object(|object| {
            object.insert("theme_preference".to_owned(), value.into());
        })
        .is_ok()
}

#[cfg(all(test, feature = "ffi"))]
mod tests {
    use super::*;
    use std::os::unix::ffi::OsStrExt;
    use std::os::unix::fs::PermissionsExt;

    #[test]
    fn ffi_transaction_preserves_unknown_fields_and_file_permissions() {
        let directory = tempfile::tempdir().unwrap();
        let path = directory.path().join("theme.json");
        std::fs::write(
            &path,
            br#"{"unknown":{"retained":true},"theme_preference":"light"}"#,
        )
        .unwrap();
        std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o640)).unwrap();
        let bytes = path.as_os_str().as_bytes();
        // SAFETY: Both byte slices remain valid throughout the call.
        assert!(unsafe {
            astrea_theme_set_preference(bytes.as_ptr(), bytes.len(), b"dark".as_ptr(), 4)
        });
        let object = ThemeConfigStore::new(path.clone())
            .read_object()
            .unwrap()
            .unwrap();
        assert_eq!(object["theme_preference"], "dark");
        assert_eq!(object["unknown"]["retained"], true);
        assert_eq!(
            std::fs::metadata(&path).unwrap().permissions().mode() & 0o777,
            0o640
        );
        // SAFETY: Both byte slices remain valid throughout the call.
        assert!(!unsafe {
            astrea_theme_set_preference(bytes.as_ptr(), bytes.len(), b"sepia".as_ptr(), 5)
        });
        assert_eq!(
            ThemeConfigStore::new(path).read_object().unwrap().unwrap()["theme_preference"],
            "dark"
        );
    }
}
