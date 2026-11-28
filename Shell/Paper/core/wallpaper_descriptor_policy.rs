#![no_std]

#[path = "wallpaper_persistence_policy.rs"]
mod persistence;

use core::ffi::c_char;
use core::slice;

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq)]
enum WallpaperKind {
    Image = 0,
    Dynamic = 1,
    Video = 2,
    Slideshow = 3,
}

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq)]
enum WallpaperSourceKind {
    SystemResource = 0,
    ExternalFile = 1,
}

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq)]
enum WallpaperOrigin {
    System = 0,
    User = 1,
}

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq)]
enum WallpaperFit {
    Cover = 0,
    Contain = 1,
    Stretch = 2,
    Center = 3,
    Tile = 4,
}

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq)]
enum WallpaperScope {
    Global = 0,
    Output = 1,
}

fn ascii_bytes(value: &[u16]) -> Option<impl Iterator<Item = u8> + '_> {
    if value.iter().any(|c| *c > 0x7f) {
        return None;
    }
    Some(value.iter().map(|c| *c as u8))
}

fn matches(value: &[u16], expected: &[u8]) -> bool {
    ascii_bytes(value).is_some_and(|actual| actual.eq(expected.iter().copied()))
}

/// # Safety
///
/// Null is treated as empty input. Otherwise, when `length` is non-zero, `value`
/// must be aligned and point to `length` initialized UTF-16 code units within
/// one allocation, with a byte size no greater than `isize::MAX`, readable for
/// the duration of this call.
unsafe fn utf16_slice<'a>(value: *const u16, length: usize) -> &'a [u16] {
    if value.is_null() || length == 0 {
        &[]
    } else {
        // The caller supplies a live QString buffer for this synchronous call.
        unsafe { slice::from_raw_parts(value, length) }
    }
}

#[unsafe(no_mangle)]
/// Parse a normalized wallpaper kind from borrowed UTF-16.
///
/// # Safety
///
/// Null is treated as empty input. Otherwise, when `length` is non-zero, `value`
/// must be aligned and point to `length` initialized UTF-16 code units within
/// one allocation, with a byte size no greater than `isize::MAX`, readable for
/// the duration of this call.
pub unsafe extern "C" fn paper_wallpaper_kind_from_utf16(value: *const u16, length: usize) -> u32 {
    let value = unsafe { utf16_slice(value, length) };
    if matches(value, b"dynamic") {
        WallpaperKind::Dynamic as u32
    } else if matches(value, b"video") {
        WallpaperKind::Video as u32
    } else if matches(value, b"slideshow") {
        WallpaperKind::Slideshow as u32
    } else {
        WallpaperKind::Image as u32
    }
}

#[unsafe(no_mangle)]
/// Parse a normalized wallpaper source kind from borrowed UTF-16.
///
/// # Safety
///
/// Null is treated as empty input. Otherwise, when `length` is non-zero, `value`
/// must be aligned and point to `length` initialized UTF-16 code units within
/// one allocation, with a byte size no greater than `isize::MAX`, readable for
/// the duration of this call.
pub unsafe extern "C" fn paper_wallpaper_source_kind_from_utf16(
    value: *const u16,
    length: usize,
) -> u32 {
    let value = unsafe { utf16_slice(value, length) };
    if matches(value, b"system-resource") {
        WallpaperSourceKind::SystemResource as u32
    } else {
        WallpaperSourceKind::ExternalFile as u32
    }
}

#[unsafe(no_mangle)]
/// Parse a normalized wallpaper origin from borrowed UTF-16.
///
/// # Safety
///
/// Null is treated as empty input. Otherwise, when `length` is non-zero, `value`
/// must be aligned and point to `length` initialized UTF-16 code units within
/// one allocation, with a byte size no greater than `isize::MAX`, readable for
/// the duration of this call.
pub unsafe extern "C" fn paper_wallpaper_origin_from_utf16(
    value: *const u16,
    length: usize,
) -> u32 {
    let value = unsafe { utf16_slice(value, length) };
    if matches(value, b"system") {
        WallpaperOrigin::System as u32
    } else {
        WallpaperOrigin::User as u32
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn paper_wallpaper_origin_for_source_kind(source_kind: u32) -> u32 {
    if source_kind == WallpaperSourceKind::SystemResource as u32 {
        WallpaperOrigin::System as u32
    } else {
        WallpaperOrigin::User as u32
    }
}

#[unsafe(no_mangle)]
/// Parse a normalized wallpaper fit from borrowed UTF-16.
///
/// # Safety
///
/// Null is treated as empty input. Otherwise, when `length` is non-zero, `value`
/// must be aligned and point to `length` initialized UTF-16 code units within
/// one allocation, with a byte size no greater than `isize::MAX`, readable for
/// the duration of this call.
pub unsafe extern "C" fn paper_wallpaper_fit_from_utf16(value: *const u16, length: usize) -> u32 {
    let value = unsafe { utf16_slice(value, length) };
    if matches(value, b"contain") {
        WallpaperFit::Contain as u32
    } else if matches(value, b"stretch") {
        WallpaperFit::Stretch as u32
    } else if matches(value, b"center") {
        WallpaperFit::Center as u32
    } else if matches(value, b"tile") {
        WallpaperFit::Tile as u32
    } else {
        WallpaperFit::Cover as u32
    }
}

#[unsafe(no_mangle)]
/// Strictly parse a normalized wallpaper fit from borrowed UTF-16.
///
/// # Safety
///
/// Null is treated as empty input. Otherwise, when `length` is non-zero, `value`
/// must be aligned and point to `length` initialized UTF-16 code units within
/// one allocation, with a byte size no greater than `isize::MAX`, readable for
/// the duration of this call.
pub unsafe extern "C" fn paper_wallpaper_fit_from_utf16_strict(
    value: *const u16,
    length: usize,
) -> i32 {
    let value = unsafe { utf16_slice(value, length) };
    if matches(value, b"cover") {
        WallpaperFit::Cover as i32
    } else if matches(value, b"contain") {
        WallpaperFit::Contain as i32
    } else if matches(value, b"stretch") {
        WallpaperFit::Stretch as i32
    } else if matches(value, b"center") {
        WallpaperFit::Center as i32
    } else if matches(value, b"tile") {
        WallpaperFit::Tile as i32
    } else {
        -1
    }
}

#[unsafe(no_mangle)]
/// Parse a normalized wallpaper scope from borrowed UTF-16.
///
/// # Safety
///
/// If `value` is non-null and `length` is non-zero, it must point to `length`
/// initialized UTF-16 code units that remain readable for this call.
pub unsafe extern "C" fn paper_wallpaper_scope_from_utf16(value: *const u16, length: usize) -> u32 {
    let value = unsafe { utf16_slice(value, length) };
    if matches(value, b"output") {
        WallpaperScope::Output as u32
    } else {
        WallpaperScope::Global as u32
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn paper_wallpaper_descriptor_is_valid(
    kind: u32,
    source_kind: u32,
    scope: u32,
    source_is_empty: bool,
) -> bool {
    !source_is_empty
        && kind == WallpaperKind::Image as u32
        && (source_kind == WallpaperSourceKind::SystemResource as u32
            || source_kind == WallpaperSourceKind::ExternalFile as u32)
        && scope == WallpaperScope::Global as u32
}

#[unsafe(no_mangle)]
pub extern "C" fn paper_wallpaper_kind_to_ascii(kind: u32) -> *const c_char {
    match kind {
        1 => c"dynamic".as_ptr(),
        2 => c"video".as_ptr(),
        3 => c"slideshow".as_ptr(),
        _ => c"image".as_ptr(),
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn paper_wallpaper_source_kind_to_ascii(kind: u32) -> *const c_char {
    if kind == WallpaperSourceKind::SystemResource as u32 {
        c"system-resource".as_ptr()
    } else {
        c"external-file".as_ptr()
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn paper_wallpaper_origin_to_ascii(origin: u32) -> *const c_char {
    if origin == WallpaperOrigin::System as u32 {
        c"system".as_ptr()
    } else {
        c"user".as_ptr()
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn paper_wallpaper_fit_to_ascii(fit: u32) -> *const c_char {
    match fit {
        1 => c"contain".as_ptr(),
        2 => c"stretch".as_ptr(),
        3 => c"center".as_ptr(),
        4 => c"tile".as_ptr(),
        _ => c"cover".as_ptr(),
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn paper_wallpaper_scope_to_ascii(scope: u32) -> *const c_char {
    if scope == WallpaperScope::Output as u32 {
        c"output".as_ptr()
    } else {
        c"global".as_ptr()
    }
}

#[cfg(test)]
mod tests {
    extern crate std;

    use super::*;
    use core::ffi::CStr;
    use std::vec::Vec;

    fn utf16(value: &str) -> Vec<u16> {
        value.encode_utf16().collect()
    }

    fn parse_utf16(parser: unsafe extern "C" fn(*const u16, usize) -> u32, value: &[u16]) -> u32 {
        // SAFETY: `value` is a live slice for the duration of this synchronous parser call.
        unsafe { parser(value.as_ptr(), value.len()) }
    }

    fn parse_fit_strict(value: &[u16]) -> i32 {
        // SAFETY: `value` is a live slice for the duration of this synchronous parser call.
        unsafe { paper_wallpaper_fit_from_utf16_strict(value.as_ptr(), value.len()) }
    }

    #[test]
    fn enum_parsers_preserve_fallbacks_after_qt_normalization() {
        let value = utf16("slideshow");
        assert_eq!(parse_utf16(paper_wallpaper_kind_from_utf16, &value), 3);
        let unknown = utf16("unknown");
        assert_eq!(parse_utf16(paper_wallpaper_kind_from_utf16, &unknown), 0);
        assert_eq!(parse_fit_strict(&unknown), -1);
        let unnormalized = utf16("SlIdEsHoW");
        assert_eq!(
            parse_utf16(paper_wallpaper_kind_from_utf16, &unnormalized),
            0
        );
    }

    #[test]
    fn all_enum_parsers_keep_their_legacy_values_and_fallbacks() {
        assert_eq!(
            parse_utf16(
                paper_wallpaper_source_kind_from_utf16,
                &utf16("system-resource")
            ),
            0
        );
        assert_eq!(
            parse_utf16(paper_wallpaper_source_kind_from_utf16, &utf16("other")),
            1
        );
        assert_eq!(
            parse_utf16(paper_wallpaper_origin_from_utf16, &utf16("system")),
            0
        );
        assert_eq!(
            parse_utf16(paper_wallpaper_origin_from_utf16, &utf16("other")),
            1
        );
        assert_eq!(
            parse_utf16(paper_wallpaper_fit_from_utf16, &utf16("tile")),
            4
        );
        assert_eq!(
            parse_utf16(paper_wallpaper_fit_from_utf16, &utf16("other")),
            0
        );
        assert_eq!(parse_fit_strict(&utf16("center")), 3);
        assert_eq!(
            parse_utf16(paper_wallpaper_scope_from_utf16, &utf16("output")),
            1
        );
        assert_eq!(
            parse_utf16(paper_wallpaper_scope_from_utf16, &utf16("other")),
            0
        );
    }

    #[test]
    fn null_pointer_is_treated_as_empty_input() {
        // SAFETY: null is explicitly accepted by the parser, which returns the empty-input fallback.
        let parsed = unsafe { paper_wallpaper_kind_from_utf16(core::ptr::null(), 5) };
        assert_eq!(parsed, WallpaperKind::Image as u32);
    }

    #[test]
    fn descriptor_validity_matches_existing_schema() {
        assert!(paper_wallpaper_descriptor_is_valid(0, 1, 0, false));
        assert!(!paper_wallpaper_descriptor_is_valid(2, 1, 0, false));
        assert!(!paper_wallpaper_descriptor_is_valid(0, 1, 1, false));
        assert!(!paper_wallpaper_descriptor_is_valid(0, 1, 0, true));
    }

    #[test]
    fn missing_origin_inherits_source_kind() {
        assert_eq!(paper_wallpaper_origin_for_source_kind(0), 0);
        assert_eq!(paper_wallpaper_origin_for_source_kind(1), 1);
    }

    #[test]
    fn enum_serializers_return_the_exact_legacy_tokens() {
        // SAFETY: these functions return pointers to static, NUL-terminated C string literals.
        unsafe {
            assert_eq!(
                CStr::from_ptr(paper_wallpaper_kind_to_ascii(3)).to_bytes(),
                b"slideshow"
            );
            assert_eq!(
                CStr::from_ptr(paper_wallpaper_kind_to_ascii(99)).to_bytes(),
                b"image"
            );
            assert_eq!(
                CStr::from_ptr(paper_wallpaper_source_kind_to_ascii(0)).to_bytes(),
                b"system-resource"
            );
            assert_eq!(
                CStr::from_ptr(paper_wallpaper_origin_to_ascii(0)).to_bytes(),
                b"system"
            );
            assert_eq!(
                CStr::from_ptr(paper_wallpaper_fit_to_ascii(4)).to_bytes(),
                b"tile"
            );
            assert_eq!(
                CStr::from_ptr(paper_wallpaper_scope_to_ascii(1)).to_bytes(),
                b"output"
            );
        }
    }
}
