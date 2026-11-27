//! Window eligibility, focus ordering and cyclic selection.
use std::slice;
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
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_alttab_initial(focus: *const i32, count: i32, offset: i64) -> i32 {
    if count <= 0 || focus.is_null() {
        return -1;
    }
    let values = unsafe { slice::from_raw_parts(focus, count as usize) };
    let active = values.iter().position(|&v| v == 0).unwrap_or(0) as i32;
    astrea_alttab_cycle(active, offset, count)
}
#[cfg(test)]
mod tests {
    use super::*;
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
