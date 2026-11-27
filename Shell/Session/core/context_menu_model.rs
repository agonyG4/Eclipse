//! Context menu tree validation and presentation policy.
use std::{collections::HashSet, slice};
#[repr(C)]
pub struct Text {
    data: *const u16,
    size: usize,
}
impl Text {
    unsafe fn read(&self) -> &[u16] {
        if self.data.is_null() || self.size == 0 || self.size > isize::MAX as usize / 2 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(self.data, self.size) }
        }
    }
}
#[derive(Default)]
pub struct Validator {
    count: usize,
    tokens: HashSet<Vec<u16>>,
}
impl Validator {
    fn validate(
        &mut self,
        kind: u8,
        depth: i32,
        token: &[u16],
        label_len: usize,
        children: bool,
    ) -> u8 {
        if self.count >= 256 {
            return 1;
        }
        if depth > 8 {
            return 2;
        }
        if token.len() > 128 || label_len > 512 {
            return 3;
        }
        if kind == 0 && token.is_empty() {
            return 4;
        }
        if kind != 2 && children {
            return 5;
        }
        if kind == 0 && !self.tokens.insert(token.to_vec()) {
            return 6;
        }
        self.count += 1;
        0
    }
}
#[unsafe(no_mangle)]
pub extern "C" fn astrea_menu_validator_new() -> *mut Validator {
    Box::into_raw(Box::default())
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_menu_validator_drop(v: *mut Validator) {
    if !v.is_null() {
        drop(unsafe { Box::from_raw(v) });
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_menu_validate(
    v: *mut Validator,
    kind: u8,
    depth: i32,
    token: Text,
    label_len: usize,
    children: u8,
) -> u8 {
    let Some(v) = (unsafe { v.as_mut() }) else {
        return 1;
    };
    v.validate(
        kind,
        depth,
        unsafe { token.read() },
        label_len,
        children != 0,
    )
}
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Row {
    kind: u8,
    visible: u8,
    enabled: u8,
}
fn normalized(rows: &[Row]) -> Vec<usize> {
    let mut result = Vec::with_capacity(rows.len());
    let mut pending = None;
    let mut visible_content = false;
    for (i, r) in rows.iter().enumerate() {
        if r.kind == 1 {
            if r.visible != 0 && pending.is_none() {
                pending = Some(i);
            }
            continue;
        }
        if r.visible == 0 {
            result.push(i);
            continue;
        }
        if let Some(p) = pending.take() {
            if visible_content {
                result.push(p);
            }
        }
        result.push(i);
        visible_content = true;
    }
    result
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_menu_normalize(
    rows: *const Row,
    count: usize,
    out: *mut usize,
) -> usize {
    if rows.is_null() || out.is_null() || count == 0 || count > 256 {
        return 0;
    }
    let order = normalized(unsafe { slice::from_raw_parts(rows, count) });
    unsafe {
        std::ptr::copy_nonoverlapping(order.as_ptr(), out, order.len());
    }
    order.len()
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_menu_next(
    rows: *const Row,
    count: i32,
    current: i32,
    delta: i32,
) -> i32 {
    if rows.is_null() || count <= 0 || count > 256 || delta == 0 {
        return -1;
    }
    let rows = unsafe { slice::from_raw_parts(rows, count as usize) };
    let direction = if delta > 0 { 1 } else { -1 };
    let mut row = if current < 0 {
        if direction > 0 { -1 } else { 0 }
    } else {
        current
    };
    for _ in 0..count {
        row = ((i64::from(row) + i64::from(direction)).rem_euclid(i64::from(count))) as i32;
        let r = rows[row as usize];
        if matches!(r.kind, 0 | 2) && r.visible != 0 && r.enabled != 0 {
            return row;
        }
    }
    -1
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn validation_enforces_global_tokens_and_limits() {
        let mut v = Validator::default();
        assert_eq!(v.validate(0, 1, &[65], 1, false), 0);
        assert_eq!(v.validate(0, 2, &[65], 1, false), 6);
        assert_eq!(v.validate(2, 9, &[], 1, true), 2);
        assert_eq!(v.validate(0, 1, &[], 1, false), 4);
        assert_eq!(v.validate(1, 1, &[], 1, true), 5);
    }
    #[test]
    fn hidden_rows_do_not_create_visible_edge_separators() {
        let row = |kind, visible| Row {
            kind,
            visible,
            enabled: 1,
        };
        let rows = [
            row(1, 1),
            row(0, 0),
            row(0, 1),
            row(1, 1),
            row(1, 1),
            row(0, 0),
            row(2, 1),
            row(1, 1),
        ];
        assert_eq!(normalized(&rows), vec![1, 2, 5, 3, 6]);
        assert_eq!(unsafe { astrea_menu_next(rows.as_ptr(), 8, -1, -1) }, 6);
    }
}
