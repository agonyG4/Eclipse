//! Desktop identity scoring over strings normalized by Qt.
//!
//! UTF-16 is retained so matching has the same code-unit semantics as QString,
//! including unpaired surrogates. Qt performs its existing Unicode lowercasing.

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Utf16View {
    data: *const u16,
    len: usize,
}

/// # Safety
/// A nonempty view must point to `len` readable, aligned UTF-16 code units.
unsafe fn view<'a>(value: Utf16View) -> Option<&'a [u16]> {
    if value.len > isize::MAX as usize / 2 || (value.len != 0 && value.data.is_null()) {
        return None;
    }
    if value.len == 0 {
        return Some(&[]);
    }
    // SAFETY: The caller guarantees the view remains readable for this call.
    Some(unsafe { std::slice::from_raw_parts(value.data, value.len) })
}

fn contains(haystack: &[u16], needle: &[u16]) -> bool {
    needle.is_empty() || haystack.windows(needle.len()).any(|part| part == needle)
}

fn score(
    cls: &[u16],
    initial: &[u16],
    title: &[u16],
    id: &[u16],
    name: &[u16],
    wm_class: &[u16],
    quickshell: bool,
) -> i32 {
    if !wm_class.is_empty() && (wm_class == cls || wm_class == initial) {
        return 10;
    }
    if !id.is_empty()
        && [cls, initial].iter().any(|class| {
            class.len() > id.len()
                && class.ends_with(id)
                && class[class.len() - id.len() - 1] == b'.' as u16
        })
    {
        return 9;
    }
    if cls == id || initial == id {
        return 8;
    }
    if quickshell && !title.is_empty() && name == title {
        return 7;
    }
    if !name.is_empty()
        && (contains(cls, name)
            || contains(initial, name)
            || (!cls.is_empty() && contains(name, cls))
            || (!initial.is_empty() && contains(name, initial)))
    {
        return 5;
    }
    0
}

/// # Safety
/// Each nonempty view must point to readable UTF-16 units for this call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_desktop_identity_score(
    cls: Utf16View,
    initial: Utf16View,
    title: Utf16View,
    id: Utf16View,
    name: Utf16View,
    wm_class: Utf16View,
    quickshell: bool,
) -> i32 {
    // SAFETY: The caller supplies valid views as specified above.
    let values = unsafe {
        (
            view(cls),
            view(initial),
            view(title),
            view(id),
            view(name),
            view(wm_class),
        )
    };
    match values {
        (Some(cls), Some(initial), Some(title), Some(id), Some(name), Some(wm_class)) => {
            score(cls, initial, title, id, name, wm_class, quickshell)
        }
        _ => 0,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn units(s: &str) -> Vec<u16> {
        s.encode_utf16().collect()
    }

    #[test]
    fn scoring_priorities_and_empty_values_match_qt_policy() {
        let c = units("local.example");
        let i = units("other");
        let t = units("example");
        let id = units("example");
        let name = units("example");
        assert_eq!(score(&c, &i, &t, &id, &name, &c, true), 10);
        assert_eq!(score(&c, &i, &t, &id, &name, &[], true), 9);
        assert_eq!(score(&id, &i, &t, &id, &name, &[], true), 8);
        assert_eq!(score(&i, &i, &t, &[], &name, &[], true), 7);
        assert_eq!(score(&i, &i, &t, &[], &name, &[], false), 0);
        assert_eq!(score(&c, &i, &t, &[], &name, &[], false), 5);
        assert_eq!(score(&[], &i, &[], &[], &[], &[], false), 8);
    }

    #[test]
    fn utf16_unpaired_surrogates_remain_exact_and_invalid_view_is_rejected() {
        let class = [0xd800, b'x' as u16];
        assert_eq!(score(&class, &[], &[], &class, &[], &[], false), 8);
        let empty = Utf16View {
            data: std::ptr::null(),
            len: 0,
        };
        let invalid = Utf16View {
            data: std::ptr::null(),
            len: 1,
        };
        // SAFETY: Invalid null/nonempty views are checked without dereferencing.
        assert_eq!(
            unsafe {
                astrea_desktop_identity_score(invalid, empty, empty, empty, empty, empty, false)
            },
            0
        );
    }
}
