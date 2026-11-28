#![no_std]

#[cfg(test)]
extern crate std;

use core::slice;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Utf16View {
    data: *const u16,
    length: usize,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct OrderRef {
    source: u32,
    index: usize,
}

const SOURCE_STORED: u32 = 0;
const SOURCE_DEFAULT: u32 = 1;
const SOURCE_NEW_VISIBLE: u32 = 2;
const SOURCE_VISIBLE: u32 = 3;
const TRAY_PREFIX: &[u16] = &[116, 114, 97, 121, 58];
/// `builtin:`
const BUILTIN_PREFIX: &[u16] = &[98, 117, 105, 108, 116, 105, 110, 58];
/// `builtin:clock`
const CLOCK_KEY: &[u16] = &[98, 117, 105, 108, 116, 105, 110, 58, 99, 108, 111, 99, 107];
const TRAY_FALLBACK_PREFIX: &[u16] = &[
    116, 114, 97, 121, 45, 102, 97, 108, 108, 98, 97, 99, 107, 58,
];

unsafe fn input_views<'a>(data: *const Utf16View, length: usize) -> &'a [Utf16View] {
    if length == 0 {
        &[]
    } else {
        // SAFETY: The exported callers guarantee a live view array for this synchronous call.
        unsafe { slice::from_raw_parts(data, length) }
    }
}

unsafe fn output_refs<'a>(data: *mut OrderRef, capacity: usize) -> &'a mut [OrderRef] {
    if capacity == 0 {
        &mut []
    } else {
        // SAFETY: The exported callers guarantee a writable output buffer of `capacity` entries.
        unsafe { slice::from_raw_parts_mut(data, capacity) }
    }
}

unsafe fn text<'a>(view: Utf16View) -> &'a [u16] {
    if view.length == 0 {
        &[]
    } else {
        // SAFETY: Each input view is borrowed from a live QString for the duration of the call.
        unsafe { slice::from_raw_parts(view.data, view.length) }
    }
}

fn equal(left: Utf16View, right: Utf16View) -> bool {
    // These views were validated by the exported function before algorithm execution.
    let left = unsafe { text(left) };
    let right = unsafe { text(right) };
    left == right
}

fn is_empty(value: Utf16View) -> bool {
    value.length == 0
}

fn sip_round(v0: &mut u64, v1: &mut u64, v2: &mut u64, v3: &mut u64) {
    *v0 = (*v0).wrapping_add(*v1);
    *v1 = v1.rotate_left(13);
    *v1 ^= *v0;
    *v0 = v0.rotate_left(32);
    *v2 = (*v2).wrapping_add(*v3);
    *v3 = v3.rotate_left(16);
    *v3 ^= *v2;
    *v0 = (*v0).wrapping_add(*v3);
    *v3 = v3.rotate_left(21);
    *v3 ^= *v0;
    *v2 = (*v2).wrapping_add(*v1);
    *v1 = v1.rotate_left(17);
    *v1 ^= *v2;
    *v2 = v2.rotate_left(32);
}

fn hash_utf16(value: Utf16View, seed0: u64, seed1: u64) -> u64 {
    // SAFETY: Exported callers validate every view for the duration of the call.
    let units = unsafe { text(value) };
    let byte_length = units.len().saturating_mul(2);
    let mut v0 = 0x736f_6d65_7073_6575 ^ seed0;
    let mut v1 = 0x646f_7261_6e64_6f6d ^ seed1;
    let mut v2 = 0x6c79_6765_6e65_7261 ^ seed0;
    let mut v3 = 0x7465_6462_7974_6573 ^ seed1;

    let full_blocks = byte_length / 8;
    let mut bytes = units.iter().flat_map(|unit| unit.to_le_bytes());
    for _ in 0..full_blocks {
        let message = bytes
            .by_ref()
            .take(8)
            .enumerate()
            .fold(0_u64, |word, (offset, byte)| {
                word | (u64::from(byte) << (offset * 8))
            });
        v3 ^= message;
        sip_round(&mut v0, &mut v1, &mut v2, &mut v3);
        sip_round(&mut v0, &mut v1, &mut v2, &mut v3);
        v0 ^= message;
    }

    let mut tail = (byte_length as u64) << 56;
    for (byte_offset, byte) in bytes.enumerate() {
        tail |= u64::from(byte) << (byte_offset * 8);
    }
    v3 ^= tail;
    sip_round(&mut v0, &mut v1, &mut v2, &mut v3);
    sip_round(&mut v0, &mut v1, &mut v2, &mut v3);
    v0 ^= tail;
    v2 ^= 0xff;
    for _ in 0..4 {
        sip_round(&mut v0, &mut v1, &mut v2, &mut v3);
    }
    v0 ^ v1 ^ v2 ^ v3
}

fn valid_hash_table(table: &[usize], value_count: usize) -> bool {
    !table.is_empty()
        && table.len().is_power_of_two()
        && table.len() >= value_count.saturating_mul(2)
}

fn find_index(
    table: &[usize],
    values: &[Utf16View],
    key: Utf16View,
    seed0: u64,
    seed1: u64,
) -> Option<usize> {
    if table.is_empty() {
        return None;
    }
    let mask = table.len() - 1;
    let mut slot = hash_utf16(key, seed0, seed1) as usize & mask;
    for _ in 0..table.len() {
        let encoded_index = table[slot];
        if encoded_index == 0 {
            return None;
        }
        let index = encoded_index - 1;
        if equal(values[index], key) {
            return Some(index);
        }
        slot = (slot + 1) & mask;
    }
    None
}

fn insert_index(
    table: &mut [usize],
    values: &[Utf16View],
    index: usize,
    seed0: u64,
    seed1: u64,
) -> Option<bool> {
    if table.is_empty() {
        return None;
    }
    let key = values[index];
    let mask = table.len() - 1;
    let mut slot = hash_utf16(key, seed0, seed1) as usize & mask;
    for _ in 0..table.len() {
        let encoded_index = table[slot];
        if encoded_index == 0 {
            table[slot] = index.checked_add(1)?;
            return Some(true);
        }
        if equal(values[encoded_index - 1], key) {
            return Some(false);
        }
        slot = (slot + 1) & mask;
    }
    None
}

fn starts_with(value: Utf16View, prefix: &[u16]) -> bool {
    if value.length < prefix.len() {
        return false;
    }
    // SAFETY: The input view is valid for its declared length during this call.
    unsafe { text(value) }.starts_with(prefix)
}

fn insert_new_item(
    output: &mut [OrderRef],
    count: &mut usize,
    reference: OrderRef,
    key: Utf16View,
    stored: &[Utf16View],
    visible: &[Utf16View],
    builtins: &[Utf16View],
) {
    if starts_with(key, TRAY_PREFIX) || starts_with(key, TRAY_FALLBACK_PREFIX) {
        let mut insertion = *count;
        for builtin in builtins {
            if let Some(position) = output[..*count]
                .iter()
                .position(|candidate| equal(reference_text(*candidate, stored, visible), *builtin))
            {
                insertion = insertion.min(position);
            }
        }
        for position in (insertion..*count).rev() {
            output[position + 1] = output[position];
        }
        output[insertion] = reference;
    } else if let Some(clock) = starts_with(key, BUILTIN_PREFIX)
        .then(|| {
            output[..*count].iter().position(|candidate| {
                // SAFETY: the views were validated by the exported function.
                (unsafe { text(reference_text(*candidate, stored, visible)) }) == CLOCK_KEY
            })
        })
        .flatten()
    {
        // System items that are not layout defaults (the microphone, the
        // display controls) join the status items before the clock, as on
        // macOS, instead of after it.
        for position in (clock..*count).rev() {
            output[position + 1] = output[position];
        }
        output[clock] = reference;
    } else {
        output[*count] = reference;
    }
    *count += 1;
}

fn reference_text(reference: OrderRef, stored: &[Utf16View], visible: &[Utf16View]) -> Utf16View {
    match reference.source {
        SOURCE_STORED => stored[reference.index],
        SOURCE_NEW_VISIBLE | SOURCE_VISIBLE => visible[reference.index],
        _ => Utf16View {
            data: core::ptr::null(),
            length: 0,
        },
    }
}

/// Normalize persisted keys in stable order and append missing layout defaults.
///
/// Output references use source 0 for `stored` and source 1 for `defaults`.
///
/// # Safety
///
/// Input/output arrays and the initialized scratch table must be valid for their
/// lengths. The scratch table must have power-of-two capacity of at least twice
/// `stored_length`. Every non-empty UTF-16 view must point to aligned,
/// initialized code units in a live allocation. `output_length` must be a valid
/// writable pointer. The output, scratch, and output-length buffers must not
/// overlap each other or the input arrays/views.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_bar_normalize_order(
    stored: *const Utf16View,
    stored_length: usize,
    defaults: *const Utf16View,
    defaults_length: usize,
    output: *mut OrderRef,
    output_capacity: usize,
    output_length: *mut usize,
    scratch: *mut usize,
    scratch_capacity: usize,
    seed0: u64,
    seed1: u64,
) -> u32 {
    if output_length.is_null() {
        return 3;
    }
    // SAFETY: The public contract requires this writable pointer.
    unsafe { output_length.write(0) };
    // SAFETY: Covered by this function's public contract.
    let stored = unsafe { input_views(stored, stored_length) };
    // SAFETY: Covered by this function's public contract.
    let defaults = unsafe { input_views(defaults, defaults_length) };
    // SAFETY: Covered by this function's public contract.
    let output = unsafe { output_refs(output, output_capacity) };
    if scratch.is_null() || scratch_capacity == 0 {
        return 3;
    }
    // SAFETY: The public contract requires a valid scratch buffer of this capacity.
    let scratch_input = unsafe { core::slice::from_raw_parts(scratch, scratch_capacity) };
    if !valid_hash_table(scratch_input, stored_length) {
        return 3;
    }
    // SAFETY: Covered by the public contract and validated for power-of-two capacity.
    let scratch = unsafe { slice::from_raw_parts_mut(scratch, scratch_capacity) };
    scratch.fill(0);

    if output_capacity < stored_length.saturating_add(defaults_length) {
        return 3;
    }

    let mut count = 0;
    for (index, value) in stored.iter().copied().enumerate() {
        if is_empty(value) {
            continue;
        }
        match insert_index(scratch, stored, index, seed0, seed1) {
            Some(true) => {
                output[count] = OrderRef {
                    source: SOURCE_STORED,
                    index,
                };
                count += 1;
            }
            Some(false) => {}
            None => return 3,
        }
    }

    for (index, value) in defaults.iter().copied().enumerate() {
        if find_index(scratch, stored, value, seed0, seed1).is_none() {
            output[count] = OrderRef {
                source: SOURCE_DEFAULT,
                index,
            };
            count += 1;
        }
    }

    // SAFETY: The public contract requires this writable pointer.
    unsafe { output_length.write(count) };
    0
}

/// Add a newly discovered item in its stable slot without persisting it.
///
/// Output references use source 0 for `current` and source 3 for `key`.
///
/// # Safety
///
/// Non-empty input arrays and output arrays must point to valid arrays for their
/// lengths. Every non-empty UTF-16 view must point to aligned, initialized code
/// units in a live allocation, including `key`. Output and output-length buffers
/// must not overlap each other or the inputs. A non-null `output_length` must be
/// writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_bar_register_item(
    current: *const Utf16View,
    current_length: usize,
    key: Utf16View,
    builtins: *const Utf16View,
    builtins_length: usize,
    output: *mut OrderRef,
    output_capacity: usize,
    output_length: *mut usize,
) -> u32 {
    if output_length.is_null() {
        return 3;
    }
    // SAFETY: The public contract requires this writable pointer.
    unsafe { output_length.write(0) };
    // SAFETY: Covered by this function's public contract.
    let current = unsafe { input_views(current, current_length) };
    // SAFETY: Covered by this function's public contract.
    let builtins = unsafe { input_views(builtins, builtins_length) };
    // SAFETY: Covered by this function's public contract.
    let output = unsafe { output_refs(output, output_capacity) };

    if output_capacity < current_length.saturating_add(1) {
        return 3;
    }

    for (index, _) in current.iter().enumerate() {
        output[index] = OrderRef {
            source: SOURCE_STORED,
            index,
        };
    }
    let mut count = current_length;
    let already_present = is_empty(key) || current.iter().copied().any(|item| equal(item, key));
    if !already_present {
        insert_new_item(
            output,
            &mut count,
            OrderRef {
                source: SOURCE_VISIBLE,
                index: 0,
            },
            key,
            current,
            core::slice::from_ref(&key),
            builtins,
        );
    }

    // SAFETY: The public contract requires this writable pointer.
    unsafe { output_length.write(count) };
    0
}

/// Apply a visible order while preserving absent saved slots.
///
/// Final output references use source 0 for `current` and source 3 for `visible`;
/// source 2 is reserved for newly appended visible candidates during calculation.
/// Status values: 0 success, 1 empty/duplicate visible key, 2 impossible slot
/// reconciliation, 3 insufficient output capacity or null output-length pointer.
///
/// # Safety
///
/// Input/output arrays and both initialized scratch tables must be valid for
/// their lengths. Each table must have power-of-two capacity of at least twice
/// its corresponding input length. Every non-empty UTF-16 view must point to
/// aligned, initialized code units in a live allocation. `output_length` must
/// be a valid writable pointer. The output, scratch, and output-length buffers
/// must not overlap each other or the input arrays/views.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_bar_commit_visible_order(
    current: *const Utf16View,
    current_length: usize,
    visible: *const Utf16View,
    visible_length: usize,
    builtins: *const Utf16View,
    builtins_length: usize,
    output: *mut OrderRef,
    output_capacity: usize,
    output_length: *mut usize,
    current_scratch: *mut usize,
    current_scratch_capacity: usize,
    visible_scratch: *mut usize,
    visible_scratch_capacity: usize,
    seed0: u64,
    seed1: u64,
) -> u32 {
    if output_length.is_null() {
        return 3;
    }
    // SAFETY: The public contract requires this writable pointer.
    unsafe { output_length.write(0) };
    // SAFETY: Covered by this function's public contract.
    let current = unsafe { input_views(current, current_length) };
    // SAFETY: Covered by this function's public contract.
    let visible = unsafe { input_views(visible, visible_length) };
    // SAFETY: Covered by this function's public contract.
    let builtins = unsafe { input_views(builtins, builtins_length) };
    // SAFETY: Covered by this function's public contract.
    let output = unsafe { output_refs(output, output_capacity) };
    if current_scratch.is_null()
        || current_scratch_capacity == 0
        || visible_scratch.is_null()
        || visible_scratch_capacity == 0
    {
        return 3;
    }
    // SAFETY: The public contract requires valid scratch buffers of these capacities.
    let current_scratch_input =
        unsafe { core::slice::from_raw_parts(current_scratch, current_scratch_capacity) };
    // SAFETY: The public contract requires valid scratch buffers of these capacities.
    let visible_scratch_input =
        unsafe { core::slice::from_raw_parts(visible_scratch, visible_scratch_capacity) };
    if !valid_hash_table(current_scratch_input, current_length)
        || !valid_hash_table(visible_scratch_input, visible_length)
    {
        return 3;
    }
    // SAFETY: Covered by the public contract and validated for power-of-two capacity.
    let current_scratch =
        unsafe { slice::from_raw_parts_mut(current_scratch, current_scratch_capacity) };
    // SAFETY: Covered by the public contract and validated for power-of-two capacity.
    let visible_scratch =
        unsafe { slice::from_raw_parts_mut(visible_scratch, visible_scratch_capacity) };
    current_scratch.fill(0);
    visible_scratch.fill(0);

    if output_capacity < current_length.saturating_add(visible_length) {
        return 3;
    }

    for (index, key) in visible.iter().copied().enumerate() {
        if is_empty(key) {
            return 1;
        }
        match insert_index(visible_scratch, visible, index, seed0, seed1) {
            Some(true) => {}
            Some(false) => return 1,
            None => return 3,
        }
    }

    let mut count = current_length;
    for (index, _) in current.iter().enumerate() {
        output[index] = OrderRef {
            source: SOURCE_STORED,
            index,
        };
        if insert_index(current_scratch, current, index, seed0, seed1).is_none() {
            return 3;
        }
    }

    for (visible_index, key) in visible.iter().copied().enumerate() {
        if find_index(current_scratch, current, key, seed0, seed1).is_some() {
            continue;
        }
        insert_new_item(
            output,
            &mut count,
            OrderRef {
                source: SOURCE_NEW_VISIBLE,
                index: visible_index,
            },
            key,
            current,
            visible,
            builtins,
        );
    }

    let mut visible_position_count = 0;
    for reference in output[..count].iter().copied() {
        let candidate = reference_text(reference, current, visible);
        if find_index(visible_scratch, visible, candidate, seed0, seed1).is_some() {
            visible_position_count += 1;
        }
    }
    if visible_position_count != visible_length {
        return 2;
    }

    let mut visible_index = 0;
    for slot in output[..count].iter_mut() {
        if slot.source == SOURCE_VISIBLE {
            continue;
        }
        let candidate = reference_text(*slot, current, visible);
        if find_index(visible_scratch, visible, candidate, seed0, seed1).is_some() {
            *slot = OrderRef {
                source: SOURCE_VISIBLE,
                index: visible_index,
            };
            visible_index += 1;
        }
    }

    // SAFETY: The public contract requires this writable pointer.
    unsafe { output_length.write(count) };
    0
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::vec;
    use std::vec::Vec;

    fn views(values: &[&str]) -> (Vec<Vec<u16>>, Vec<Utf16View>) {
        let encoded: Vec<Vec<u16>> = values
            .iter()
            .map(|value| value.encode_utf16().collect())
            .collect();
        let borrowed = encoded
            .iter()
            .map(|value| Utf16View {
                data: value.as_ptr(),
                length: value.len(),
            })
            .collect();
        (encoded, borrowed)
    }

    fn run_normalize(stored: &[Utf16View], defaults: &[Utf16View]) -> Vec<OrderRef> {
        let mut output = vec![
            OrderRef {
                source: u32::MAX,
                index: 0
            };
            stored.len() + defaults.len()
        ];
        let mut length = 0;
        let mut scratch = vec![0; test_table_capacity(stored.len())];
        // SAFETY: Test view arrays refer to live UTF-16 vectors and output has sufficient capacity.
        let status = unsafe {
            astrea_bar_normalize_order(
                stored.as_ptr(),
                stored.len(),
                defaults.as_ptr(),
                defaults.len(),
                output.as_mut_ptr(),
                output.len(),
                &mut length,
                scratch.as_mut_ptr(),
                scratch.len(),
                0x1234_5678_9abc_def0,
                0xfedc_ba98_7654_3210,
            )
        };
        assert_eq!(status, 0);
        output.truncate(length);
        output
    }

    fn test_table_capacity(count: usize) -> usize {
        (count * 2).next_power_of_two().max(1)
    }

    fn run_commit(
        current: &[Utf16View],
        visible: &[Utf16View],
        builtins: &[Utf16View],
    ) -> (u32, Vec<OrderRef>) {
        let mut output = vec![
            OrderRef {
                source: u32::MAX,
                index: 0
            };
            current.len() + visible.len()
        ];
        let mut current_scratch = vec![0; test_table_capacity(current.len())];
        let mut visible_scratch = vec![0; test_table_capacity(visible.len())];
        let mut length = 0;
        // SAFETY: Test views are live and each scratch table has at least twice its input capacity.
        let status = unsafe {
            astrea_bar_commit_visible_order(
                current.as_ptr(),
                current.len(),
                visible.as_ptr(),
                visible.len(),
                builtins.as_ptr(),
                builtins.len(),
                output.as_mut_ptr(),
                output.len(),
                &mut length,
                current_scratch.as_mut_ptr(),
                current_scratch.len(),
                visible_scratch.as_mut_ptr(),
                visible_scratch.len(),
                0x1234_5678_9abc_def0,
                0xfedc_ba98_7654_3210,
            )
        };
        output.truncate(length);
        (status, output)
    }

    fn run_register(
        current: &[Utf16View],
        key: Utf16View,
        builtins: &[Utf16View],
    ) -> Vec<OrderRef> {
        let mut output = vec![
            OrderRef {
                source: u32::MAX,
                index: 0
            };
            current.len() + 1
        ];
        let mut length = 0;
        // SAFETY: The test views are live and output has one slot beyond the current order.
        let status = unsafe {
            astrea_bar_register_item(
                current.as_ptr(),
                current.len(),
                key,
                builtins.as_ptr(),
                builtins.len(),
                output.as_mut_ptr(),
                output.len(),
                &mut length,
            )
        };
        assert_eq!(status, 0);
        output.truncate(length);
        output
    }

    #[test]
    fn normalization_filters_empty_and_duplicate_keys_stably_then_appends_defaults() {
        let (_stored_text, stored) = views(&[
            "tray:chat:/StatusNotifierItem",
            "",
            "builtin:volume",
            "tray:chat:/StatusNotifierItem",
        ]);
        let (_default_text, defaults) =
            views(&["builtin:network", "builtin:volume", "builtin:clock"]);
        assert_eq!(
            run_normalize(&stored, &defaults),
            [
                OrderRef {
                    source: SOURCE_STORED,
                    index: 0
                },
                OrderRef {
                    source: SOURCE_STORED,
                    index: 2
                },
                OrderRef {
                    source: SOURCE_DEFAULT,
                    index: 0
                },
                OrderRef {
                    source: SOURCE_DEFAULT,
                    index: 2
                },
            ]
        );
    }

    #[test]
    fn normalization_uses_exact_utf16_equality() {
        let (_stored_text, stored) = views(&["custom:café", "custom:cafe\u{301}", "custom:café"]);
        let (_default_text, defaults) = views(&[]);
        assert_eq!(
            run_normalize(&stored, &defaults),
            [
                OrderRef {
                    source: SOURCE_STORED,
                    index: 0
                },
                OrderRef {
                    source: SOURCE_STORED,
                    index: 1
                },
            ]
        );
    }

    #[test]
    fn commit_reorders_visible_slots_and_preserves_absent_keys() {
        let (_current_text, current) =
            views(&["builtin:network", "tray:absent:/item", "builtin:volume"]);
        let (_visible_text, visible) =
            views(&["builtin:volume", "tray:new:/item", "builtin:network"]);
        let (_builtin_text, builtins) = views(&["builtin:network", "builtin:volume"]);
        let (status, output) = run_commit(&current, &visible, &builtins);
        assert_eq!(status, 0);
        assert_eq!(
            output,
            [
                OrderRef {
                    source: SOURCE_VISIBLE,
                    index: 0
                },
                OrderRef {
                    source: SOURCE_VISIBLE,
                    index: 1
                },
                OrderRef {
                    source: SOURCE_STORED,
                    index: 1
                },
                OrderRef {
                    source: SOURCE_VISIBLE,
                    index: 2
                },
            ]
        );
    }

    #[test]
    fn commit_rejects_empty_and_duplicate_visible_ids() {
        let (_current_text, current) = views(&[]);
        let (_builtins_text, builtins) = views(&["builtin:network"]);
        for values in [&["" as &str][..], &["tray:x:/item", "tray:x:/item"][..]] {
            let (_visible_text, visible) = views(values);
            let (status, output) = run_commit(&current, &visible, &builtins);
            assert_eq!(status, 1);
            assert!(output.is_empty());
        }
    }

    #[test]
    fn hash_table_resolves_bucket_collisions_by_utf16_equality() {
        let (_text, values) = views(&[
            "collision:a",
            "collision:b",
            "collision:c",
            "collision:d",
            "collision:e",
        ]);
        let capacity = 4;
        let seed0 = 0x1234_5678_9abc_def0;
        let seed1 = 0xfedc_ba98_7654_3210;
        let collision = (0..values.len())
            .flat_map(|left| ((left + 1)..values.len()).map(move |right| (left, right)))
            .find(|(left, right)| {
                hash_utf16(values[*left], seed0, seed1) as usize & (capacity - 1)
                    == hash_utf16(values[*right], seed0, seed1) as usize & (capacity - 1)
            })
            .expect("five keys must collide in at least one of four buckets");
        let mut table = vec![0; capacity];
        assert_eq!(
            insert_index(&mut table, &values, collision.0, seed0, seed1),
            Some(true)
        );
        assert_eq!(
            insert_index(&mut table, &values, collision.1, seed0, seed1),
            Some(true)
        );
        assert_eq!(
            find_index(&table, &values, values[collision.0], seed0, seed1),
            Some(collision.0)
        );
        assert_eq!(
            find_index(&table, &values, values[collision.1], seed0, seed1),
            Some(collision.1)
        );
    }

    #[test]
    fn registration_uses_the_shared_tray_slot_rule_and_ignores_existing_ids() {
        let (_current_text, current) = views(&["builtin:network", "builtin:volume"]);
        let (_key_text, key) = views(&["tray:chat:/StatusNotifierItem"]);
        let (_builtin_text, builtins) = views(&["builtin:network", "builtin:volume"]);
        assert_eq!(
            run_register(&current, key[0], &builtins),
            [
                OrderRef {
                    source: SOURCE_VISIBLE,
                    index: 0
                },
                OrderRef {
                    source: SOURCE_STORED,
                    index: 0
                },
                OrderRef {
                    source: SOURCE_STORED,
                    index: 1
                },
            ]
        );
        assert_eq!(
            run_register(&current, current[0], &builtins),
            [
                OrderRef {
                    source: SOURCE_STORED,
                    index: 0
                },
                OrderRef {
                    source: SOURCE_STORED,
                    index: 1
                },
            ]
        );
    }

    #[test]
    fn registration_places_new_system_items_before_the_clock() {
        let (_current_text, current) = views(&[
            "builtin:network",
            "builtin:volume",
            "builtin:clock",
            "tray:a:/x",
        ]);
        let (_key_text, key) = views(&["builtin:display"]);
        let (_builtin_text, builtins) =
            views(&["builtin:network", "builtin:volume", "builtin:clock"]);
        let stored = |index| OrderRef {
            source: SOURCE_STORED,
            index,
        };
        let new = OrderRef {
            source: SOURCE_VISIBLE,
            index: 0,
        };
        assert_eq!(
            run_register(&current, key[0], &builtins),
            [stored(0), stored(1), new, stored(2), stored(3)]
        );
        // Without a clock, the item is appended as before.
        let (_plain_text, plain) = views(&["builtin:network"]);
        assert_eq!(run_register(&plain, key[0], &builtins), [stored(0), new]);
        // Custom items keep the old rule.
        let (_custom_text, custom) = views(&["custom:widget"]);
        assert_eq!(
            run_register(&current, custom[0], &builtins),
            [stored(0), stored(1), stored(2), stored(3), new]
        );
    }
}
