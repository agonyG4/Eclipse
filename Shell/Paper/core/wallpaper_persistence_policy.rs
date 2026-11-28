#![allow(dead_code)]

use core::slice;

struct Writer<'a> {
    output: &'a mut [u8],
    length: usize,
}

impl Writer<'_> {
    fn append(&mut self, bytes: &[u8]) -> bool {
        let Some(end) = self.length.checked_add(bytes.len()) else {
            return false;
        };
        if end > self.output.len() {
            return false;
        }
        // SAFETY: `length..end` is in-bounds by the checks above and `ptr::copy` supports
        // overlap. Both pointers are valid for `bytes.len()` bytes.
        unsafe {
            core::ptr::copy(
                bytes.as_ptr(),
                self.output.as_mut_ptr().add(self.length),
                bytes.len(),
            );
        }
        self.length = end;
        true
    }

    fn append_encoded(&mut self, bytes: &[u8]) -> bool {
        for byte in bytes {
            if is_unreserved(*byte) {
                if !self.append(&[*byte]) {
                    return false;
                }
            } else {
                let high = hex_digit(byte >> 4);
                let low = hex_digit(byte & 0x0f);
                if !self.append(&[b'%', high, low]) {
                    return false;
                }
            }
        }
        true
    }
}

fn is_unreserved(byte: u8) -> bool {
    byte.is_ascii_alphanumeric() || matches!(byte, b'-' | b'_' | b'.' | b'~')
}

fn hex_digit(value: u8) -> u8 {
    if value < 10 {
        b'0' + value
    } else {
        b'A' + (value - 10)
    }
}

unsafe fn input_bytes<'a>(pointer: *const u8, length: usize) -> &'a [u8] {
    if length == 0 {
        &[]
    } else {
        // SAFETY: caller validates that non-empty buffers are readable for `length` bytes.
        unsafe { slice::from_raw_parts(pointer, length) }
    }
}

fn hex_value(byte: u8) -> Option<u8> {
    match byte {
        b'0'..=b'9' => Some(byte - b'0'),
        b'A'..=b'F' => Some(byte - b'A' + 10),
        b'a'..=b'f' => Some(byte - b'a' + 10),
        _ => None,
    }
}

/// Decodes valid percent escapes. Returns -2 for malformed escapes so the Qt
/// adapter can preserve the host Qt version's unspecified legacy behavior.
/// Returns -1 when the output buffer cannot hold the complete result.
///
/// # Safety
/// For non-empty input, input and output must be valid for their respective lengths and must not
/// overlap. Both lengths must fit in an `isize`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn paper_persistence_decode(
    input: *const u8,
    input_length: usize,
    output: *mut u8,
    output_capacity: usize,
) -> isize {
    if input_length == 0 {
        return 0;
    }
    if input.is_null()
        || output.is_null()
        || input_length > isize::MAX as usize
        || output_capacity > isize::MAX as usize
        || input_length > output_capacity
    {
        return -1;
    }
    // SAFETY: pointer validity is part of this function's contract.
    let input = unsafe { input_bytes(input, input_length) };
    // SAFETY: the output buffer is required by the caller to be writable for capacity bytes.
    let output = unsafe { slice::from_raw_parts_mut(output, output_capacity) };
    let mut source = 0;
    let mut target = 0;
    while source < input.len() {
        // SAFETY: `source < input.len()` is the loop invariant.
        let current = unsafe { *input.get_unchecked(source) };
        if current == b'%' && source + 2 < input.len() {
            // SAFETY: the branch condition proves both following bytes are in bounds.
            let (first, second) = unsafe {
                (
                    *input.get_unchecked(source + 1),
                    *input.get_unchecked(source + 2),
                )
            };
            let (Some(high), Some(low)) = (hex_value(first), hex_value(second)) else {
                return -2;
            };
            let decoded = (high << 4) | low;
            // SAFETY: decoded output is never longer than the input; `target <= source`.
            unsafe { *output.get_unchecked_mut(target) = decoded };
            source += 3;
            target += 1;
            continue;
        }
        // SAFETY: `target <= source < input.len() <= output.len()`.
        unsafe { *output.get_unchecked_mut(target) = current };
        source += 1;
        target += 1;
    }
    target as isize
}

/// Builds the established version 1 descriptor INI payload.
/// Returns -1 for invalid pointers or insufficient output capacity.
///
/// # Safety
/// Each non-empty input and output must point to a valid buffer of the given length; output must
/// not overlap any input. Every length must fit in an `isize`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn paper_persistence_serialize_descriptor(
    source: *const u8,
    source_length: usize,
    logical_id: *const u8,
    logical_id_length: usize,
    kind: *const u8,
    kind_length: usize,
    source_kind: *const u8,
    source_kind_length: usize,
    fit: *const u8,
    fit_length: usize,
    scope: *const u8,
    scope_length: usize,
    output: *mut u8,
    output_capacity: usize,
) -> isize {
    if output.is_null()
        || output_capacity > isize::MAX as usize
        || [source, logical_id, kind, source_kind, fit, scope]
            .iter()
            .zip([
                source_length,
                logical_id_length,
                kind_length,
                source_kind_length,
                fit_length,
                scope_length,
            ])
            .any(|(ptr, length)| ptr.is_null() && length != 0)
        || [
            source_length,
            logical_id_length,
            kind_length,
            source_kind_length,
            fit_length,
            scope_length,
        ]
        .iter()
        .any(|length| *length > isize::MAX as usize)
    {
        return -1;
    }
    // SAFETY: each pointer/length pair is checked above and validity is the caller's contract.
    let source = unsafe { input_bytes(source, source_length) };
    let logical_id = unsafe { input_bytes(logical_id, logical_id_length) };
    let kind = unsafe { input_bytes(kind, kind_length) };
    let source_kind = unsafe { input_bytes(source_kind, source_kind_length) };
    let fit = unsafe { input_bytes(fit, fit_length) };
    let scope = unsafe { input_bytes(scope, scope_length) };
    // SAFETY: output is non-null and writable for output_capacity bytes by contract.
    let output = unsafe { slice::from_raw_parts_mut(output, output_capacity) };
    let mut writer = Writer { output, length: 0 };
    let ok = writer.append(b"[wallpaper]\nversion=1\nsource=")
        && writer.append_encoded(source)
        && writer.append(b"\nlogicalId=")
        && writer.append_encoded(if logical_id.is_empty() {
            source
        } else {
            logical_id
        })
        && writer.append(b"\nkind=")
        && writer.append(kind)
        && writer.append(b"\nsourceKind=")
        && writer.append(source_kind)
        && writer.append(b"\nfit=")
        && writer.append(fit)
        && writer.append(b"\nscope=")
        && writer.append(scope)
        && writer.append(b"\n");
    if ok { writer.length as isize } else { -1 }
}

/// Builds the established version 2 stable-selection INI payload.
///
/// # Safety
/// Each non-empty input and output must point to a valid buffer of the given length; output must
/// not overlap either input. Every length must fit in an `isize`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn paper_persistence_serialize_selection(
    logical_id: *const u8,
    logical_id_length: usize,
    fit: *const u8,
    fit_length: usize,
    output: *mut u8,
    output_capacity: usize,
) -> isize {
    if output.is_null()
        || output_capacity > isize::MAX as usize
        || (logical_id.is_null() && logical_id_length != 0)
        || (fit.is_null() && fit_length != 0)
        || logical_id_length > isize::MAX as usize
        || fit_length > isize::MAX as usize
    {
        return -1;
    }
    // SAFETY: each pointer/length pair is checked above and validity is the caller's contract.
    let logical_id = unsafe { input_bytes(logical_id, logical_id_length) };
    let fit = unsafe { input_bytes(fit, fit_length) };
    // SAFETY: output is non-null and writable for output_capacity bytes by contract.
    let output = unsafe { slice::from_raw_parts_mut(output, output_capacity) };
    let mut writer = Writer { output, length: 0 };
    let ok = writer.append(b"[wallpaper]\nversion=2\nlogicalId=")
        && writer.append_encoded(logical_id)
        && writer.append(b"\nfit=")
        && writer.append(fit)
        && writer.append(b"\n");
    if ok { writer.length as isize } else { -1 }
}

#[cfg(test)]
mod tests {
    extern crate std;

    use super::{paper_persistence_serialize_descriptor, paper_persistence_serialize_selection};
    use std::vec;

    #[test]
    fn descriptor_payload_keeps_version_one_schema_and_id_fallback() {
        let source = b"/wallpapers/a b.png";
        let (kind, source_kind, fit, scope) = (
            b"image" as &[u8],
            b"external-file" as &[u8],
            b"cover" as &[u8],
            b"global" as &[u8],
        );
        let mut output = vec![0; 256];
        // SAFETY: every input/output points to a live buffer matching its declared length.
        let length = unsafe {
            paper_persistence_serialize_descriptor(
                source.as_ptr(),
                source.len(),
                core::ptr::null(),
                0,
                kind.as_ptr(),
                kind.len(),
                source_kind.as_ptr(),
                source_kind.len(),
                fit.as_ptr(),
                fit.len(),
                scope.as_ptr(),
                scope.len(),
                output.as_mut_ptr(),
                output.len(),
            )
        };
        assert_eq!(&output[..length as usize], b"[wallpaper]\nversion=1\nsource=%2Fwallpapers%2Fa%20b.png\nlogicalId=%2Fwallpapers%2Fa%20b.png\nkind=image\nsourceKind=external-file\nfit=cover\nscope=global\n");
    }

    #[test]
    fn selection_payload_keeps_version_two_stable_id_schema() {
        let id = b"astrea://wallpaper/user/abc123";
        let fit = b"center";
        let mut output = vec![0; 128];
        // SAFETY: every input/output points to a live buffer matching its declared length.
        let length = unsafe {
            paper_persistence_serialize_selection(
                id.as_ptr(),
                id.len(),
                fit.as_ptr(),
                fit.len(),
                output.as_mut_ptr(),
                output.len(),
            )
        };
        assert_eq!(&output[..length as usize], b"[wallpaper]\nversion=2\nlogicalId=astrea%3A%2F%2Fwallpaper%2Fuser%2Fabc123\nfit=center\n");
    }
}
