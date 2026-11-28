use std::collections::HashMap;
use std::{ptr, slice};

/// Exact, case-sensitive desktop catalog keys stored as their original UTF-16 code units.
#[derive(Default)]
pub struct DesktopCatalogIndex {
    by_id: HashMap<Vec<u16>, i32>,
    by_file_name: HashMap<Vec<u16>, i32>,
    by_startup_wm_class: HashMap<Vec<u16>, Vec<i32>>,
}

#[cfg(test)]
fn startup_wm_class_at(index: &DesktopCatalogIndex, wm_class: &[u16], ordinal: usize) -> i32 {
    index
        .by_startup_wm_class
        .get(wm_class)
        .and_then(|indices| {
            ordinal
                .checked_add(1)
                .and_then(|offset| indices.len().checked_sub(offset))
                .and_then(|i| indices.get(i))
        })
        .copied()
        .unwrap_or(-1)
}

fn copy_key(data: *const u16, size: usize) -> Option<Vec<u16>> {
    if size > isize::MAX as usize / 2 || (size > 0 && data.is_null()) {
        return None;
    }
    if size == 0 {
        return Some(Vec::new());
    }
    // SAFETY: The caller guarantees that `data` points to `size` readable UTF-16
    // code units for the duration of this call; we copy the units without decoding.
    Some(unsafe { slice::from_raw_parts(data, size) }.to_vec())
}

/// # Safety
/// `data` points to `size` readable, aligned UTF-16 units for the returned lifetime.
unsafe fn borrow_key<'a>(data: *const u16, size: usize) -> Option<&'a [u16]> {
    if size > isize::MAX as usize / 2 || (size > 0 && data.is_null()) {
        return None;
    }
    if size == 0 {
        return Some(&[]);
    }
    // SAFETY: Guaranteed by this function's contract.
    Some(unsafe { slice::from_raw_parts(data, size) })
}

/// # Safety
/// The returned pointer must be released exactly once with
/// `astrea_desktop_catalog_index_free`.
#[unsafe(no_mangle)]
pub extern "C" fn astrea_desktop_catalog_index_new() -> *mut DesktopCatalogIndex {
    Box::into_raw(Box::new(DesktopCatalogIndex::default()))
}

/// # Safety
/// `index` must be null or a live pointer returned by
/// `astrea_desktop_catalog_index_new`, not previously freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_desktop_catalog_index_free(index: *mut DesktopCatalogIndex) {
    if !index.is_null() {
        // SAFETY: Guaranteed by this function's contract.
        drop(unsafe { Box::from_raw(index) });
    }
}

/// # Safety
/// `index` must be a live pointer returned by `astrea_desktop_catalog_index_new`.
/// Each key must point to readable UTF-16 code units for the duration of this call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_desktop_catalog_index_insert(
    index: *mut DesktopCatalogIndex,
    id: *const u16,
    id_size: usize,
    file_name: *const u16,
    file_name_size: usize,
    startup_wm_class: *const u16,
    startup_wm_class_size: usize,
    entry_index: i32,
) -> bool {
    if index.is_null() || entry_index < 0 {
        return false;
    }
    let (Some(id), Some(file_name), Some(startup_wm_class)) = (
        copy_key(id, id_size),
        copy_key(file_name, file_name_size),
        copy_key(startup_wm_class, startup_wm_class_size),
    ) else {
        return false;
    };

    // SAFETY: `index` is checked non-null and its liveness is guaranteed by the caller.
    let index = unsafe { &mut *index };
    index.by_id.insert(id, entry_index);
    index.by_file_name.insert(file_name, entry_index);
    if !startup_wm_class.is_empty() {
        index
            .by_startup_wm_class
            .entry(startup_wm_class)
            .or_default()
            .push(entry_index);
    }
    true
}

/// # Safety
/// `index` must be a live pointer returned by `astrea_desktop_catalog_index_new`.
/// `id` must point to readable UTF-16 code units for the duration of this call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_desktop_catalog_index_find_id(
    index: *const DesktopCatalogIndex,
    id: *const u16,
    id_size: usize,
) -> i32 {
    if index.is_null() {
        return -1;
    }
    let Some(id) = (unsafe { borrow_key(id, id_size) }) else {
        return -1;
    };
    // SAFETY: `index` is checked non-null and its liveness is guaranteed by the caller.
    unsafe { &*index }.by_id.get(id).copied().unwrap_or(-1)
}

/// # Safety
/// `index` must be a live pointer returned by `astrea_desktop_catalog_index_new`.
/// `file_name` must point to readable UTF-16 code units for the duration of this call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_desktop_catalog_index_find_file_name(
    index: *const DesktopCatalogIndex,
    file_name: *const u16,
    file_name_size: usize,
) -> i32 {
    if index.is_null() {
        return -1;
    }
    let Some(file_name) = (unsafe { borrow_key(file_name, file_name_size) }) else {
        return -1;
    };
    // SAFETY: `index` is checked non-null and its liveness is guaranteed by the caller.
    unsafe { &*index }
        .by_file_name
        .get(file_name)
        .copied()
        .unwrap_or(-1)
}

/// # Safety
/// `index` must be a live pointer returned by `astrea_desktop_catalog_index_new`.
/// `wm_class` must point to readable UTF-16 code units for the duration of this call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_desktop_catalog_index_startup_wm_class_values(
    index: *const DesktopCatalogIndex,
    wm_class: *const u16,
    wm_class_size: usize,
    values_out: *mut *const i32,
) -> usize {
    if values_out.is_null() {
        return 0;
    }
    // SAFETY: `values_out` is required writable by this function's contract.
    unsafe { *values_out = ptr::null() };
    if index.is_null() {
        return 0;
    }
    let Some(wm_class) = (unsafe { borrow_key(wm_class, wm_class_size) }) else {
        return 0;
    };
    // SAFETY: `index` is checked non-null and its liveness is guaranteed by the caller.
    let values = unsafe { &*index }
        .by_startup_wm_class
        .get(wm_class)
        .map_or(&[][..], Vec::as_slice);
    if !values.is_empty() {
        // SAFETY: `values_out` is required writable by this function's contract.
        unsafe { *values_out = values.as_ptr() };
    }
    values.len()
}

#[cfg(test)]
mod tests {
    use super::{DesktopCatalogIndex, startup_wm_class_at};

    #[test]
    fn exact_utf16_keys_preserve_unpaired_surrogates_and_case() {
        let mut index = DesktopCatalogIndex::default();
        let id = vec![b'A' as u16, 0xd800];
        index.by_id.insert(id.clone(), 3);

        assert_eq!(index.by_id.get(&id), Some(&3));
        assert_eq!(index.by_id.get(&[b'a' as u16, 0xd800][..]), None);
    }

    #[test]
    fn startup_wm_class_lookup_matches_qt_value_order() {
        let mut index = DesktopCatalogIndex::default();
        let key = "SharedClass".encode_utf16().collect::<Vec<_>>();
        index
            .by_startup_wm_class
            .entry(key.clone())
            .or_default()
            .extend([2, 5]);

        assert_eq!(startup_wm_class_at(&index, &key, 0), 5);
        assert_eq!(startup_wm_class_at(&index, &key, 1), 2);
        assert_eq!(startup_wm_class_at(&index, &key, 2), -1);
    }
}
