//! Sticky task identity and application-group projection for the Dock.
use std::{
    collections::{HashMap, HashSet},
    ffi::c_void,
    slice,
};

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Text {
    data: *const u16,
    size: usize,
}
impl Text {
    fn view(value: &[u16]) -> Self {
        Self {
            data: value.as_ptr(),
            size: value.len(),
        }
    }
    unsafe fn read<'a>(self) -> &'a [u16] {
        if self.data.is_null() || self.size == 0 || self.size > isize::MAX as usize / 2 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(self.data, self.size) }
        }
    }
}
type Key = Vec<u16>;
fn prefix(value: &str, tail: &[u16]) -> Key {
    value.encode_utf16().chain(tail.iter().copied()).collect()
}
fn task_key(id: &[u16], app: &[u16], desktop: &[u16]) -> Key {
    if !desktop.is_empty() {
        prefix("desktop:", desktop)
    } else if !app.is_empty() {
        prefix("app:", app)
    } else {
        prefix("window:", id)
    }
}

#[repr(C)]
pub struct IdentityWindow {
    id: Text,
    folded_app: Text,
}
#[derive(Default)]
pub struct Tracker {
    generation: Option<u64>,
    windows: HashMap<Key, Key>,
    aliases: HashMap<Key, Key>,
}
impl Tracker {
    fn update(
        &mut self,
        generation: u64,
        windows: &[(&[u16], &[u16])],
        mut desktop: impl FnMut(usize) -> Key,
    ) {
        if self.generation != Some(generation) {
            *self = Self {
                generation: Some(generation),
                ..Self::default()
            };
        }
        let live: HashSet<_> = windows.iter().map(|(id, _)| *id).collect();
        self.windows.retain(|id, _| live.contains(id.as_slice()));
        let live_keys: HashSet<_> = self.windows.values().map(Vec::as_slice).collect();
        self.aliases
            .retain(|_, key| live_keys.contains(key.as_slice()));
        let mut unclaimed: HashMap<Key, Key> = HashMap::new();
        for &(id, app) in windows {
            if app.is_empty() || self.aliases.contains_key(app) {
                continue;
            }
            if let Some(key) = self.windows.get(id) {
                unclaimed
                    .entry(app.to_vec())
                    .and_modify(|old| {
                        if key < old {
                            *old = key.clone();
                        }
                    })
                    .or_insert_with(|| key.clone());
            }
        }
        self.aliases.extend(unclaimed);
        for (index, &(id, app)) in windows.iter().enumerate() {
            if self.windows.contains_key(id) {
                continue;
            }
            let key = self.aliases.get(app).cloned().unwrap_or_else(|| {
                let key = task_key(id, app, &desktop(index));
                if !app.is_empty() {
                    self.aliases.insert(app.to_vec(), key.clone());
                }
                key
            });
            self.windows.insert(id.to_vec(), key);
        }
    }
}
#[unsafe(no_mangle)]
pub extern "C" fn astrea_dock_tracker_new() -> *mut Tracker {
    Box::into_raw(Box::default())
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_tracker_drop(tracker: *mut Tracker) {
    if !tracker.is_null() {
        drop(unsafe { Box::from_raw(tracker) });
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_tracker_reset(tracker: *mut Tracker) {
    if let Some(tracker) = unsafe { tracker.as_mut() } {
        *tracker = Tracker::default();
    }
}
unsafe fn rows<'a, T>(data: *const T, count: usize) -> &'a [T] {
    if data.is_null() || count == 0 || count > isize::MAX as usize / size_of::<T>() {
        &[]
    } else {
        unsafe { slice::from_raw_parts(data, count) }
    }
}
/// Borrowed inputs and callbacks remain valid for this synchronous call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_tracker_update(
    tracker: *mut Tracker,
    generation: u64,
    input: *const IdentityWindow,
    count: usize,
    resolve: extern "C" fn(*mut c_void, usize) -> Text,
    emit: extern "C" fn(*mut c_void, Text, Text),
    ctx: *mut c_void,
) {
    let Some(tracker) = (unsafe { tracker.as_mut() }) else {
        return;
    };
    let windows: Vec<_> = unsafe { rows(input, count) }
        .iter()
        .map(|w| unsafe { (w.id.read(), w.folded_app.read()) })
        .collect();
    tracker.update(generation, &windows, |index| unsafe {
        resolve(ctx, index).read().to_vec()
    });
    for (id, key) in &tracker.windows {
        emit(ctx, Text::view(id), Text::view(key));
    }
}

#[repr(C)]
pub struct ProjectionWindow {
    id: Text,
    app: Text,
    folded_app: Text,
    title: Text,
    desktop_file: Text,
    desktop_id: Text,
    name: Text,
    icon_name: Text,
    icon_path: Text,
    assigned_key: Text,
    focus: u64,
    active: u8,
}
#[repr(C)]
pub struct GroupView {
    key: Text,
    app: Text,
    desktop_file: Text,
    desktop_id: Text,
    name: Text,
    icon_name: Text,
    icon_path: Text,
    active: u8,
    count: i32,
}
#[derive(Default)]
struct Group<'a> {
    key: Key,
    app: &'a [u16],
    desktop_file: &'a [u16],
    desktop_id: &'a [u16],
    name: &'a [u16],
    icon_name: &'a [u16],
    icon_path: &'a [u16],
    active: bool,
    windows: Vec<(&'a [u16], u64)>,
}
fn fill<'a>(target: &mut &'a [u16], value: &'a [u16]) {
    if target.is_empty() {
        *target = value;
    }
}

/// All views refer to caller-owned storage or temporary Rust values valid during callbacks.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_project(
    input: *const ProjectionWindow,
    count: usize,
    emit_group: extern "C" fn(*mut c_void, GroupView),
    emit_window: extern "C" fn(*mut c_void, Text, Text, u64),
    ctx: *mut c_void,
) {
    let windows = unsafe { rows(input, count) };
    let fallback: Key = "Application".encode_utf16().collect();
    let mut indices = HashMap::<Key, usize>::new();
    let mut groups: Vec<Group<'_>> = Vec::new();
    for w in windows {
        let (id, app, folded, title, desktop, assigned) = unsafe {
            (
                w.id.read(),
                w.app.read(),
                w.folded_app.read(),
                w.title.read(),
                w.desktop_file.read(),
                w.assigned_key.read(),
            )
        };
        let key = if assigned.is_empty() {
            task_key(id, folded, desktop)
        } else {
            assigned.to_vec()
        };
        let index = *indices.entry(key.clone()).or_insert_with(|| {
            let index = groups.len();
            groups.push(Group {
                key,
                ..Default::default()
            });
            index
        });
        let group = &mut groups[index];
        fill(&mut group.app, app);
        fill(&mut group.desktop_file, desktop);
        fill(&mut group.desktop_id, unsafe { w.desktop_id.read() });
        let name = unsafe { w.name.read() };
        fill(
            &mut group.name,
            if !name.is_empty() {
                name
            } else if !title.is_empty() {
                title
            } else if !app.is_empty() {
                app
            } else {
                &fallback
            },
        );
        fill(&mut group.icon_name, unsafe { w.icon_name.read() });
        fill(&mut group.icon_path, unsafe { w.icon_path.read() });
        group.active |= w.active != 0;
        group.windows.push((id, w.focus));
    }
    for mut group in groups {
        // Stable descending focus order, preserving encounter order for ties.
        group
            .windows
            .sort_by_key(|(_, focus)| std::cmp::Reverse(*focus));
        let key = Text::view(&group.key);
        emit_group(
            ctx,
            GroupView {
                key,
                app: Text::view(group.app),
                desktop_file: Text::view(group.desktop_file),
                desktop_id: Text::view(group.desktop_id),
                name: Text::view(group.name),
                icon_name: Text::view(group.icon_name),
                icon_path: Text::view(group.icon_path),
                active: u8::from(group.active),
                count: group.windows.len().min(i32::MAX as usize) as i32,
            },
        );
        for (id, focus) in group.windows {
            emit_window(ctx, key, Text::view(id), focus);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn t(s: &str) -> Key {
        s.encode_utf16().collect()
    }
    #[test]
    fn sticky_alias_survives_catalog_change_and_dies_with_window() {
        let mut tracker = Tracker::default();
        let (a, b, old, new) = (t("a"), t("b"), t("old"), t("new"));
        tracker.update(1, &[(&a, &old)], |_| vec![]);
        tracker.update(1, &[(&b, &new), (&a, &new)], |_| t("new.desktop"));
        assert_eq!(tracker.windows[&b], t("app:old"));
        tracker.update(1, &[], |_| unreachable!());
        tracker.update(1, &[(&b, &new)], |_| t("new.desktop"));
        assert_eq!(tracker.windows[&b], t("desktop:new.desktop"));
        tracker.update(2, &[(&b, &new)], |_| vec![]);
        assert_eq!(tracker.windows[&b], t("app:new"));
    }
    #[test]
    fn shared_alias_has_deterministic_owner() {
        let mut tracker = Tracker::default();
        let (a, b, c, x, y, z) = (t("a"), t("b"), t("c"), t("x"), t("y"), t("z"));
        tracker.update(1, &[(&a, &x), (&b, &y)], |_| vec![]);
        tracker.update(1, &[(&b, &z), (&a, &z), (&c, &z)], |_| unreachable!());
        assert_eq!(tracker.windows[&c], t("app:x"));
    }
}
