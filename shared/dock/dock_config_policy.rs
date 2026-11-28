//! Validation of persisted Dock pin names.

const MAX_PIN_UNITS: usize = 255;
const MAX_PINS: usize = 256;

#[repr(C)]
pub struct DockPinView {
    name: *const u16,
    len: usize,
    has_desktop_suffix: bool,
}

fn valid_pin(name: &[u16], has_desktop_suffix: bool) -> bool {
    !name.is_empty()
        && name.len() <= MAX_PIN_UNITS
        && has_desktop_suffix
        && !name
            .iter()
            .any(|&unit| unit == 0 || unit == b'/' as u16 || unit == b'\\' as u16)
        && !name
            .windows(2)
            .any(|pair| pair == [b'.' as u16, b'.' as u16])
}

/// `has_desktop_suffix` is computed with Qt's Unicode case-insensitive match.
///
/// # Safety
/// A nonempty `name` must point to `len` readable, aligned UTF-16 units.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_valid_pin(
    name: *const u16,
    len: usize,
    has_desktop_suffix: bool,
) -> bool {
    if name.is_null() || len == 0 || len > MAX_PIN_UNITS {
        return false;
    }
    // SAFETY: The caller guarantees the view is valid for this call.
    valid_pin(
        unsafe { std::slice::from_raw_parts(name, len) },
        has_desktop_suffix,
    )
}

/// Returns 0 for valid, 1 for too many entries, 2 for an invalid entry,
/// and 3 for a duplicate. The failing entry index is written to `bad_index`.
///
/// # Safety
/// `pins` must point to `count` readable views, each with valid string storage;
/// `bad_index` must be writable. Null `pins` is allowed only for zero entries.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_validate_pins(
    pins: *const DockPinView,
    count: usize,
    bad_index: *mut usize,
) -> u32 {
    if count > MAX_PINS {
        return 1;
    }
    if bad_index.is_null() || (count != 0 && pins.is_null()) {
        return 2;
    }
    if count == 0 {
        return 0;
    }
    // SAFETY: The caller guarantees `pins` is valid for `count` elements.
    let pins = unsafe { std::slice::from_raw_parts(pins, count) };
    for (index, pin) in pins.iter().enumerate() {
        // SAFETY: Each entry's storage is guaranteed by the caller.
        if !unsafe { astrea_dock_valid_pin(pin.name, pin.len, pin.has_desktop_suffix) } {
            // SAFETY: The caller guarantees a writable index.
            unsafe { *bad_index = index };
            return 2;
        }
        // SAFETY: The preceding validation establishes a nonempty valid view.
        let name = unsafe { std::slice::from_raw_parts(pin.name, pin.len) };
        for previous in &pins[..index] {
            // SAFETY: Previous entries passed the same validation above.
            let previous_name = unsafe { std::slice::from_raw_parts(previous.name, previous.len) };
            if name == previous_name {
                // SAFETY: The caller guarantees a writable index.
                unsafe { *bad_index = index };
                return 3;
            }
        }
    }
    0
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn validates_bounds_and_forbidden_sequences() {
        let units = |text: &str| text.encode_utf16().collect::<Vec<_>>();
        assert!(valid_pin(&units("folder.desktop"), true));
        assert!(!valid_pin(&[], true));
        assert!(!valid_pin(&units("x.desktop"), false));
        for value in [
            "x/y.desktop",
            "x\\y.desktop",
            "x..y.desktop",
            "x\0y.desktop",
        ] {
            assert!(!valid_pin(&units(value), true), "{value:?}");
        }
        assert!(valid_pin(&vec![b'x' as u16; 255], true));
        assert!(!valid_pin(&vec![b'x' as u16; 256], true));
        assert!(valid_pin(&[0xd800], true));
    }

    #[test]
    fn lists_reject_duplicates_case_sensitively_and_report_index() {
        let first: Vec<u16> = "x.desktop".encode_utf16().collect();
        let different: Vec<u16> = "X.desktop".encode_utf16().collect();
        let make = |name: &[u16]| DockPinView {
            name: name.as_ptr(),
            len: name.len(),
            has_desktop_suffix: true,
        };
        let entries = [make(&first), make(&different), make(&first)];
        let mut bad = usize::MAX;
        // SAFETY: All views and the output index remain valid throughout the call.
        assert_eq!(
            unsafe { astrea_dock_validate_pins(entries.as_ptr(), 2, &mut bad) },
            0
        );
        // SAFETY: All views and the output index remain valid throughout the call.
        assert_eq!(
            unsafe { astrea_dock_validate_pins(entries.as_ptr(), 3, &mut bad) },
            3
        );
        assert_eq!(bad, 2);
        // SAFETY: The bound is rejected before accessing the pointer.
        assert_eq!(
            unsafe { astrea_dock_validate_pins(std::ptr::null(), 257, &mut bad) },
            1
        );
    }
}
