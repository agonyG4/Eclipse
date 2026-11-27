//! Window eligibility, focus ordering and cyclic selection.
use std::slice;

#[repr(C)]
pub struct ControllerState {
    phase: u8,
    pending_offset: i64,
}

#[unsafe(no_mangle)]
pub extern "C" fn astrea_alttab_state_new() -> *mut ControllerState {
    Box::into_raw(Box::new(ControllerState {
        phase: 0,
        pending_offset: 0,
    }))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_state_free(state: *mut ControllerState) {
    if !state.is_null() {
        drop(unsafe { Box::from_raw(state) });
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_state_phase(state: *const ControllerState) -> u8 {
    unsafe { state.as_ref() }.map_or(0, |state| state.phase)
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_state_transition(
    state: *mut ControllerState,
    next: u8,
) -> u8 {
    let Some(state) = (unsafe { state.as_mut() }) else {
        return 0;
    };
    // Qt signals are synchronous: a slot can re-enter the controller between
    // two state updates (for example, reopening during cancel()). Preserve
    // the controller's prior ability to apply any public phase in that case.
    let allowed = next <= 4;
    if allowed {
        state.phase = next;
    }
    u8::from(allowed)
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_state_set_offset(state: *mut ControllerState, offset: i64) {
    if let Some(state) = unsafe { state.as_mut() } {
        state.pending_offset = offset;
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_state_offset(state: *const ControllerState) -> i64 {
    unsafe { state.as_ref() }.map_or(0, |state| state.pending_offset)
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_state_reset(state: *mut ControllerState) {
    if let Some(state) = unsafe { state.as_mut() } {
        state.pending_offset = 0;
    }
}
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Text {
    data: *const u16,
    size: usize,
}
impl Text {
    unsafe fn read<'a>(self) -> &'a [u16] {
        if self.data.is_null() || self.size == 0 || self.size > isize::MAX as usize / 2 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(self.data, self.size) }
        }
    }
}
#[repr(C)]
pub struct Window {
    id: Text,
    workspace: Text,
    name: Text,
    focus: i32,
    excluded: u8,
}

fn eligible_workspace(workspace: &[u16]) -> bool {
    if workspace.is_empty() {
        return true;
    }
    let mut value: i32 = 0;
    let digits = workspace.strip_prefix(&[43]).unwrap_or(workspace);
    if digits.is_empty() {
        return false;
    }
    for &digit in digits {
        if !(48..=57).contains(&digit) {
            return false;
        }
        let Some(next) = value
            .checked_mul(10)
            .and_then(|v| v.checked_add(i32::from(digit - 48)))
        else {
            return false;
        };
        value = next;
    }
    value > 0
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_order(
    windows: *const Window,
    count: usize,
    out: *mut usize,
) -> usize {
    if count == 0
        || windows.is_null()
        || out.is_null()
        || count > isize::MAX as usize / size_of::<Window>()
    {
        return 0;
    }
    let windows = unsafe { slice::from_raw_parts(windows, count) };
    let mut indices: Vec<_> = windows
        .iter()
        .enumerate()
        .filter(|(_, w)| unsafe {
            w.excluded == 0 && !w.id.read().is_empty() && eligible_workspace(w.workspace.read())
        })
        .map(|(i, _)| i)
        .collect();
    indices.sort_by(|&a, &b| {
        let (a, b) = (&windows[a], &windows[b]);
        a.focus
            .cmp(&b.focus)
            .then_with(|| unsafe { a.name.read().cmp(b.name.read()) })
    });
    unsafe { std::ptr::copy_nonoverlapping(indices.as_ptr(), out, indices.len()) };
    indices.len()
}
#[unsafe(no_mangle)]
pub extern "C" fn astrea_alttab_cycle(index: i32, offset: i64, count: i32) -> i32 {
    if count <= 0 {
        -1
    } else {
        (i64::from(index).rem_euclid(i64::from(count)) + offset.rem_euclid(i64::from(count)))
            .rem_euclid(i64::from(count)) as i32
    }
}

/// Accumulate a shortcut step while the opening snapshot is still pending.
/// Keep the bounded offset consumed by `astrea_alttab_initial` without relying
/// on signed C++ addition, which can overflow before its clamp is applied.
#[unsafe(no_mangle)]
pub extern "C" fn astrea_alttab_accumulate_offset(current: i64, direction: i32) -> i64 {
    const LOWER: i128 = (i64::MIN as i128) / 2;
    const UPPER: i128 = (i64::MAX as i128) / 2;
    (i128::from(current) + i128::from(direction)).clamp(LOWER, UPPER) as i64
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_initial(focus: *const i32, count: i32, offset: i64) -> i32 {
    if count <= 0 || focus.is_null() {
        return -1;
    }
    let values = unsafe { slice::from_raw_parts(focus, count as usize) };
    let active = values.iter().position(|&v| v == 0).unwrap_or(0) as i32;
    astrea_alttab_cycle(active, offset, count)
}
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Operation {
    // 0 remove, 1 insert, 2 reposition, 3 update
    kind: u8,
    from: i32,
    to: i32,
    source: i32,
}

fn reconcile(old: &[&[u16]], new: &[&[u16]], selected: i32) -> (Vec<Operation>, i32) {
    use std::collections::HashSet;
    let selected_id = usize::try_from(selected)
        .ok()
        .and_then(|i| old.get(i))
        .copied()
        .filter(|id| !id.is_empty());
    let desired: HashSet<_> = new.iter().copied().collect();
    let mut current = old.to_vec();
    let mut ops = Vec::with_capacity(old.len().saturating_add(new.len()));
    let mut seen = HashSet::new();
    let duplicate_old: HashSet<_> = old
        .iter()
        .enumerate()
        .filter_map(|(i, id)| (!seen.insert(*id)).then_some(i))
        .collect();
    for i in (0..current.len()).rev() {
        if !desired.contains(current[i]) || duplicate_old.contains(&i) {
            current.remove(i);
            ops.push(Operation {
                kind: 0,
                from: i as i32,
                to: 0,
                source: 0,
            });
        }
    }
    seen.clear();
    let mut target = 0usize;
    for (source, &id) in new.iter().enumerate() {
        if !seen.insert(id) {
            continue;
        }
        if current.get(target) == Some(&id) {
            ops.push(Operation {
                kind: 3,
                from: target as i32,
                to: target as i32,
                source: source as i32,
            });
        } else if let Some(relative) = current[target..].iter().position(|&v| v == id) {
            let from = target + relative;
            current.remove(from);
            current.insert(target, id);
            ops.push(Operation {
                kind: 2,
                from: from as i32,
                to: target as i32,
                source: source as i32,
            });
        } else {
            current.insert(target, id);
            ops.push(Operation {
                kind: 1,
                from: 0,
                to: target as i32,
                source: source as i32,
            });
        }
        target += 1;
    }
    let next = if current.is_empty() {
        -1
    } else {
        selected_id
            .and_then(|id| current.iter().position(|&v| v == id))
            .map(|i| i as i32)
            .unwrap_or_else(|| selected.clamp(0, current.len() as i32 - 1))
    };
    (ops, next)
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_reconcile(
    old: *const Text,
    old_count: usize,
    new: *const Text,
    new_count: usize,
    selected: i32,
    out: *mut Operation,
    capacity: usize,
    next: *mut i32,
) -> usize {
    if old_count > i32::MAX as usize
        || new_count > i32::MAX as usize
        || old_count.saturating_add(new_count) > capacity
        || out.is_null()
        || next.is_null()
    {
        return 0;
    }
    let read = |ptr: *const Text, count: usize| -> Vec<&[u16]> {
        if count == 0 || ptr.is_null() {
            return vec![];
        }
        unsafe { slice::from_raw_parts(ptr, count) }
            .iter()
            .map(|v| unsafe { v.read() })
            .collect()
    };
    let old = read(old, old_count);
    let new = read(new, new_count);
    let (ops, selection) = reconcile(&old, &new, selected);
    unsafe {
        std::ptr::copy_nonoverlapping(ops.as_ptr(), out, ops.len());
        *next = selection;
    }
    ops.len()
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn controller_state_preserves_reentrant_phase_updates_and_pending_offset() {
        let state = astrea_alttab_state_new();
        unsafe {
            assert_eq!(astrea_alttab_state_phase(state), 0);
            assert_eq!(astrea_alttab_state_transition(state, 2), 1);
            assert_eq!(astrea_alttab_state_transition(state, 1), 1);
            astrea_alttab_state_set_offset(state, 3);
            astrea_alttab_state_set_offset(
                state,
                astrea_alttab_accumulate_offset(astrea_alttab_state_offset(state), -1),
            );
            assert_eq!(astrea_alttab_state_offset(state), 2);
            assert_eq!(astrea_alttab_state_transition(state, 2), 1);
            assert_eq!(astrea_alttab_state_transition(state, 3), 1);
            assert_eq!(astrea_alttab_state_transition(state, 4), 1);
            assert_eq!(astrea_alttab_state_transition(state, 0), 1);
            assert_eq!(astrea_alttab_state_phase(state), 0);
            assert_eq!(astrea_alttab_state_transition(state, 5), 0);
            astrea_alttab_state_free(state);
        }
    }

    #[test]
    fn opening_offset_accumulation_is_bounded_without_overflow() {
        let lower = i64::MIN / 2;
        let upper = i64::MAX / 2;
        assert_eq!(astrea_alttab_accumulate_offset(0, 1), 1);
        assert_eq!(astrea_alttab_accumulate_offset(upper, 1), upper);
        assert_eq!(astrea_alttab_accumulate_offset(lower, -1), lower);
        assert_eq!(astrea_alttab_accumulate_offset(i64::MAX, 1), upper);
        assert_eq!(astrea_alttab_accumulate_offset(i64::MIN, -1), lower);
        assert_eq!(astrea_alttab_accumulate_offset(upper + 1, 0), upper);
        assert_eq!(astrea_alttab_accumulate_offset(lower - 1, 0), lower);
    }

    #[test]
    fn reconciliation_preserves_selection_and_deduplicates() {
        let a = [97u16];
        let b = [98u16];
        let c = [99u16];
        let d = [100u16];
        let (ops, selected) = reconcile(&[&a, &b, &c], &[&c, &d, &b, &b], 1);
        assert_eq!(selected, 2);
        assert_eq!(
            ops,
            vec![
                Operation {
                    kind: 0,
                    from: 0,
                    to: 0,
                    source: 0
                },
                Operation {
                    kind: 2,
                    from: 1,
                    to: 0,
                    source: 0
                },
                Operation {
                    kind: 1,
                    from: 0,
                    to: 1,
                    source: 1
                },
                Operation {
                    kind: 3,
                    from: 2,
                    to: 2,
                    source: 2
                },
            ]
        );
    }
    #[test]
    fn workspace_and_cycle_boundaries() {
        let valid = |s: &str| eligible_workspace(&s.encode_utf16().collect::<Vec<_>>());
        assert!(valid("") && valid("+1") && valid("2147483647"));
        assert!(!valid("0") && !valid("-1") && !valid("2147483648") && !valid("special"));
        assert_eq!(astrea_alttab_cycle(0, -10, 3), 2);
        assert_eq!(astrea_alttab_cycle(2, i64::MAX, 3), 0);
        assert_eq!(astrea_alttab_cycle(0, 1, 0), -1);
    }
}
