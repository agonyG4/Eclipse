//! Notification identity, authority, lifetime, history and banner ordering.
use std::{collections::HashMap, ffi::c_void, slice};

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
const MAX_ENTRIES: usize = 50;
const MAX_BANNERS: usize = 3;
const WITHDRAWN: u32 = 3;
const EVICTED: u32 = 4;
const FOUND: u8 = 1;
const ACTIVE: u8 = 2;
const REMOVE: u8 = 4;

struct Entry {
    id: u32,
    owner: Vec<u16>,
    active: bool,
    transient: bool,
    resident: bool,
    default_action: bool,
    actions: Vec<Vec<u16>>,
}
#[derive(Default)]
pub struct State {
    next: u32,
    entries: Vec<Entry>,
    reserved: HashMap<u32, Vec<u16>>,
}

impl State {
    fn active(&self, id: u32, owner: &[u16]) -> bool {
        id != 0
            && self
                .entries
                .iter()
                .any(|e| e.id == id && e.active && (owner.is_empty() || e.owner == owner))
    }
    fn reserve(&mut self, replaces: u32, owner: &[u16]) -> u32 {
        if let Some(index) = self
            .entries
            .iter()
            .position(|e| e.id == replaces && e.active && (owner.is_empty() || e.owner == owner))
        {
            let previous = self.entries.remove(index);
            self.reserved.insert(replaces, previous.owner);
            return replaces;
        }
        loop {
            self.next = self.next.wrapping_add(1);
            if self.next != 0
                && !self.reserved.contains_key(&self.next)
                && !self.entries.iter().any(|e| e.id == self.next)
            {
                self.reserved.insert(self.next, owner.to_vec());
                return self.next;
            }
        }
    }
    fn publish(&mut self, mut entry: Entry) -> u32 {
        // A trusted local replacement must not change the original D-Bus owner.
        if let Some(owner) = self.reserved.remove(&entry.id) {
            entry.owner = owner;
        }
        self.entries.insert(0, entry);
        if self.entries.len() > MAX_ENTRIES {
            self.entries.last().map_or(0, |e| e.id)
        } else {
            0
        }
    }
    fn close(&mut self, id: u32, reason: u32) -> u8 {
        let Some(index) = self.entries.iter().position(|e| e.id == id) else {
            return 0;
        };
        let e = &mut self.entries[index];
        let flags = FOUND | if e.active { ACTIVE } else { 0 };
        if e.transient || matches!(reason, WITHDRAWN | EVICTED) {
            self.entries.remove(index);
            flags | REMOVE
        } else {
            e.active = false;
            e.actions.clear();
            e.default_action = false;
            flags
        }
    }
    fn remove_history(&mut self, id: u32) -> u8 {
        let Some(entry) = self.entries.iter_mut().find(|e| e.id == id) else {
            return 0;
        };
        entry.transient = true;
        self.close(id, 2)
    }
    fn clear_history(&mut self) -> Vec<u32> {
        let mut removed = Vec::new();
        self.entries.retain_mut(|e| {
            if e.active {
                e.transient = true;
                true
            } else {
                removed.push(e.id);
                false
            }
        });
        removed
    }
    fn action(&self, id: u32, key: &[u16]) -> u8 {
        let Some(e) = self.entries.iter().find(|e| e.id == id && e.active) else {
            return 0;
        };
        let is_default = key == [100, 101, 102, 97, 117, 108, 116];
        if (is_default && e.default_action) || e.actions.iter().any(|a| a == key) {
            if e.resident { 2 } else { 1 }
        } else {
            0
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn astrea_notifications_new() -> *mut State {
    Box::into_raw(Box::default())
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_drop(state: *mut State) {
    if !state.is_null() {
        drop(unsafe { Box::from_raw(state) });
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_reserve(
    state: *mut State,
    replaces: u32,
    owner: Text,
) -> u32 {
    unsafe { &mut *state }.reserve(replaces, unsafe { owner.read() })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_publish(
    state: *mut State,
    id: u32,
    owner: Text,
    transient: u8,
    resident: u8,
    default_action: u8,
    actions: *const Text,
    count: usize,
) -> u32 {
    let actions = if actions.is_null() || count == 0 || count > 8 {
        &[]
    } else {
        unsafe { slice::from_raw_parts(actions, count) }
    };
    unsafe { &mut *state }.publish(Entry {
        id,
        owner: unsafe { owner.read() }.to_vec(),
        active: true,
        transient: transient != 0,
        resident: resident != 0,
        default_action: default_action != 0,
        actions: actions
            .iter()
            .map(|a| unsafe { a.read() }.to_vec())
            .collect(),
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_active(
    state: *const State,
    id: u32,
    owner: Text,
) -> u8 {
    u8::from(unsafe { &*state }.active(id, unsafe { owner.read() }))
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_close(state: *mut State, id: u32, reason: u32) -> u8 {
    unsafe { &mut *state }.close(id, reason)
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_remove_history(state: *mut State, id: u32) -> u8 {
    unsafe { &mut *state }.remove_history(id)
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_clear_history(
    state: *mut State,
    emit: extern "C" fn(*mut c_void, u32),
    ctx: *mut c_void,
) {
    for id in unsafe { &mut *state }.clear_history() {
        emit(ctx, id);
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_list(
    state: *const State,
    kind: u8,
    emit: extern "C" fn(*mut c_void, u32),
    ctx: *mut c_void,
) {
    let state = unsafe { &*state };
    let mut count = 0;
    for e in &state.entries {
        let include = match kind {
            0 | 2 => e.active,
            1 => !e.transient,
            _ => false,
        };
        if !include {
            continue;
        }
        emit(ctx, e.id);
        count += 1;
        if kind == 0 && count >= MAX_BANNERS {
            break;
        }
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_notifications_action(
    state: *const State,
    id: u32,
    key: Text,
) -> u8 {
    unsafe { &*state }.action(id, unsafe { key.read() })
}
#[unsafe(no_mangle)]
pub extern "C" fn astrea_notifications_timeout(requested: i32, urgency: i32) -> i32 {
    if requested < 0 {
        if urgency == 2 { 0 } else { 5000 }
    } else {
        requested
    }
}
#[unsafe(no_mangle)]
pub extern "C" fn astrea_notifications_resume(remaining: i32) -> i32 {
    if remaining < 0 {
        -1
    } else {
        remaining.max(1500)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn text(s: &str) -> Vec<u16> {
        s.encode_utf16().collect()
    }
    fn entry(id: u32, owner: &[u16]) -> Entry {
        Entry {
            id,
            owner: owner.to_vec(),
            active: true,
            transient: false,
            resident: false,
            default_action: true,
            actions: vec![text("reply")],
        }
    }
    #[test]
    fn owner_and_replacement_preserve_authority() {
        let mut s = State::default();
        let a = text(":1.1");
        let b = text(":1.2");
        let id = s.reserve(0, &a);
        s.publish(entry(id, &a));
        assert!(!s.active(id, &b));
        assert_ne!(s.reserve(id, &b), id);
        assert_eq!(s.reserve(id, &a), id);
        s.publish(entry(id, &a));
        assert_eq!(s.reserve(id, &[]), id);
        s.publish(entry(id, &[]));
        assert!(s.active(id, &a));
        assert!(!s.active(id, &b));
        assert_eq!(s.close(id, 1), FOUND | ACTIVE);
        assert!(!s.active(id, &a));
        assert_eq!(s.action(id, &text("reply")), 0);
        assert_eq!(s.remove_history(id), FOUND | REMOVE);
    }
    #[test]
    fn history_clear_retains_active_lifetime_and_eviction_is_bounded() {
        let mut s = State::default();
        for _ in 0..MAX_ENTRIES + 1 {
            let id = s.reserve(0, &[]);
            let evicted = s.publish(entry(id, &[]));
            if evicted != 0 {
                assert_eq!(s.close(evicted, EVICTED), FOUND | ACTIVE | REMOVE);
            }
        }
        assert_eq!(s.entries.len(), MAX_ENTRIES);
        let id = s.entries[0].id;
        assert_eq!(s.action(id, &text("default")), 1);
        assert_eq!(s.close(id, 2), FOUND | ACTIVE);
        assert_eq!(s.clear_history(), vec![id]);
        assert!(s.entries.iter().all(|e| e.transient && e.active));
        let id = s.entries[0].id;
        assert_eq!(s.close(id, 2), FOUND | ACTIVE | REMOVE);
    }
}
