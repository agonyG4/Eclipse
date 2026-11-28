//! Wallpaper groups: ordered collections that may mix static Paper images
//! and animated engine wallpapers, plus the rotation cycling through one of
//! them. Pure data and policy, saved atomically as JSON.

use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};

pub const MAX_GROUPS: usize = 256;
pub const MAX_ITEMS_PER_GROUP: usize = 1000;
pub const MAX_INTERVAL_MINUTES: u32 = 7 * 24 * 60;
const MAX_FILE_BYTES: u64 = 4 * 1024 * 1024;

#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct GroupItem {
    /// "paper" or "engine".
    pub source: String,
    /// Paper logical ID or engine library ID.
    pub id: String,
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub preview: String,
    #[serde(default, rename = "type")]
    pub kind: String,
}

impl GroupItem {
    pub fn key(&self) -> String {
        format!("{}:{}", self.source, self.id)
    }

    pub fn is_valid(&self) -> bool {
        matches!(self.source.as_str(), "paper" | "engine") && !self.id.trim().is_empty()
    }
}

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Group {
    pub id: String,
    pub name: String,
    /// Minutes between automatic switches; 0 means manual only.
    #[serde(default = "default_interval")]
    pub interval_minutes: u32,
    #[serde(default)]
    pub shuffle: bool,
    #[serde(default)]
    pub items: Vec<GroupItem>,
}

fn default_interval() -> u32 {
    30
}

#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Rotation {
    pub group_id: String,
    /// Index of the item applied last; -1 before the first switch.
    #[serde(default = "minus_one")]
    pub index: i64,
    /// Epoch milliseconds of the last switch.
    #[serde(default)]
    pub last_switch_ms: i64,
    /// Keys left in the current shuffle pass.
    #[serde(default)]
    pub shuffle_order: Vec<String>,
}

fn minus_one() -> i64 {
    -1
}

#[derive(Debug, Default, Serialize, Deserialize)]
struct FileFormat {
    #[serde(default)]
    version: u32,
    #[serde(default)]
    groups: Vec<Group>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    rotation: Option<Rotation>,
}

pub struct GroupStore {
    path: PathBuf,
    groups: Vec<Group>,
    rotation: Option<Rotation>,
}

fn clean_text(value: &str, limit: usize) -> String {
    value
        .split_whitespace()
        .collect::<Vec<_>>()
        .join(" ")
        .chars()
        .filter(|c| !c.is_control())
        .take(limit)
        .collect()
}

pub fn default_path() -> PathBuf {
    if let Some(path) = std::env::var_os("ASTREA_WALLPAPER_GROUPS") {
        return PathBuf::from(path);
    }
    let config = std::env::var_os("XDG_CONFIG_HOME")
        .map(PathBuf::from)
        .filter(|path| path.is_absolute())
        .unwrap_or_else(|| {
            PathBuf::from(std::env::var_os("HOME").unwrap_or_default()).join(".config")
        });
    config.join("astrea/wallpapers/groups.json")
}

impl GroupStore {
    pub fn new(path: PathBuf) -> Self {
        Self { path, groups: Vec::new(), rotation: None }
    }

    pub fn load(&mut self) -> Result<(), String> {
        self.groups.clear();
        self.rotation = None;
        let metadata = match fs::metadata(&self.path) {
            Ok(metadata) => metadata,
            Err(error) if error.kind() == std::io::ErrorKind::NotFound => return Ok(()),
            Err(error) => return Err(format!("Could not read wallpaper groups: {error}")),
        };
        if metadata.len() > MAX_FILE_BYTES {
            return Err(String::from("Wallpaper groups file is too large"));
        }
        let text = fs::read_to_string(&self.path)
            .map_err(|error| format!("Could not read wallpaper groups: {error}"))?;
        let file: FileFormat = serde_json::from_str(&text)
            .map_err(|error| format!("Wallpaper groups file is invalid: {error}"))?;
        for mut group in file.groups {
            if self.groups.len() >= MAX_GROUPS {
                break;
            }
            if group.id.is_empty() || self.group(&group.id).is_some() {
                continue;
            }
            group.name = clean_text(&group.name, 128);
            if group.name.is_empty() {
                group.name = String::from("Group");
            }
            group.interval_minutes = group.interval_minutes.min(MAX_INTERVAL_MINUTES);
            let mut items: Vec<GroupItem> = Vec::new();
            for mut item in group.items {
                item.name = clean_text(&item.name, 256);
                if item.is_valid()
                    && items.len() < MAX_ITEMS_PER_GROUP
                    && !items.iter().any(|other| other.key() == item.key())
                {
                    items.push(item);
                }
            }
            group.items = items;
            self.groups.push(group);
        }
        self.rotation = file.rotation.filter(|rotation| self.group(&rotation.group_id).is_some());
        Ok(())
    }

    pub fn save(&self) -> Result<(), String> {
        let file = FileFormat {
            version: 1,
            groups: self.groups.clone(),
            rotation: self.rotation.clone(),
        };
        let text = serde_json::to_string_pretty(&file).map_err(|error| error.to_string())?;
        write_atomic(&self.path, text.as_bytes())
            .map_err(|error| format!("Could not save wallpaper groups: {error}"))
    }

    #[cfg(test)]
    pub fn groups(&self) -> &[Group] {
        &self.groups
    }

    pub fn group(&self, id: &str) -> Option<&Group> {
        self.groups.iter().find(|group| group.id == id)
    }

    fn group_mut(&mut self, id: &str) -> Option<&mut Group> {
        self.groups.iter_mut().find(|group| group.id == id)
    }

    pub fn rotation(&self) -> Option<&Rotation> {
        self.rotation.as_ref()
    }

    /// True when a rotation will switch wallpapers on its own.
    pub fn rotation_is_timed(&self) -> bool {
        self.rotation
            .as_ref()
            .and_then(|rotation| self.group(&rotation.group_id))
            .is_some_and(|group| group.interval_minutes > 0 && group.items.len() > 1)
    }

    fn unique_name(&self, requested: &str, ignore_id: &str) -> String {
        let mut base = clean_text(requested, 128);
        if base.is_empty() {
            base = String::from("New Group");
        }
        let taken = |name: &str| {
            self.groups
                .iter()
                .any(|group| group.id != ignore_id && group.name.eq_ignore_ascii_case(name))
        };
        if !taken(&base) {
            return base;
        }
        (2..)
            .map(|suffix| format!("{base} {suffix}"))
            .find(|candidate| !taken(candidate))
            .unwrap_or(base)
    }

    pub fn create_group(&mut self, id: &str, name: &str) -> bool {
        if self.groups.len() >= MAX_GROUPS || id.is_empty() || self.group(id).is_some() {
            return false;
        }
        let name = self.unique_name(name, "");
        self.groups.push(Group {
            id: id.to_owned(),
            name,
            interval_minutes: default_interval(),
            shuffle: false,
            items: Vec::new(),
        });
        true
    }

    pub fn rename_group(&mut self, id: &str, name: &str) -> bool {
        if clean_text(name, 128).is_empty() || self.group(id).is_none() {
            return false;
        }
        let name = self.unique_name(name, id);
        self.group_mut(id).map(|group| group.name = name).is_some()
    }

    pub fn delete_group(&mut self, id: &str) -> bool {
        let before = self.groups.len();
        self.groups.retain(|group| group.id != id);
        if self.rotation.as_ref().is_some_and(|rotation| rotation.group_id == id) {
            self.rotation = None;
        }
        self.groups.len() != before
    }

    pub fn add_item(&mut self, group_id: &str, item: GroupItem) -> bool {
        let Some(group) = self.group_mut(group_id) else { return false };
        if !item.is_valid()
            || group.items.len() >= MAX_ITEMS_PER_GROUP
            || group.items.iter().any(|existing| existing.key() == item.key())
        {
            return false;
        }
        group.items.push(item);
        true
    }

    pub fn remove_item(&mut self, group_id: &str, key: &str) -> bool {
        let Some(group) = self.group_mut(group_id) else { return false };
        let Some(index) = group.items.iter().position(|item| item.key() == key) else {
            return false;
        };
        group.items.remove(index);
        if let Some(rotation) = self.rotation.as_mut().filter(|r| r.group_id == group_id) {
            rotation.shuffle_order.retain(|other| other != key);
            if rotation.index >= index as i64 {
                rotation.index -= 1;
            }
        }
        true
    }

    pub fn move_item(&mut self, group_id: &str, from: usize, to: usize) -> bool {
        let rotation_index = self
            .rotation
            .as_ref()
            .filter(|rotation| rotation.group_id == group_id)
            .map(|rotation| rotation.index);
        let Some(group) = self.group_mut(group_id) else { return false };
        if from >= group.items.len() || to >= group.items.len() || from == to {
            return false;
        }
        let current_key = rotation_index
            .filter(|index| *index >= 0 && (*index as usize) < group.items.len())
            .map(|index| group.items[index as usize].key());
        let item = group.items.remove(from);
        group.items.insert(to, item);
        if let Some(key) = current_key {
            let new_index = group.items.iter().position(|item| item.key() == key);
            if let (Some(rotation), Some(index)) = (self.rotation.as_mut(), new_index) {
                rotation.index = index as i64;
            }
        }
        true
    }

    pub fn set_interval(&mut self, group_id: &str, minutes: u32) -> bool {
        if minutes > MAX_INTERVAL_MINUTES {
            return false;
        }
        self.group_mut(group_id).map(|group| group.interval_minutes = minutes).is_some()
    }

    pub fn set_shuffle(&mut self, group_id: &str, shuffle: bool) -> bool {
        let changed = self.group_mut(group_id).map(|group| group.shuffle = shuffle).is_some();
        if let Some(rotation) = self.rotation.as_mut().filter(|r| r.group_id == group_id) {
            rotation.shuffle_order.clear();
        }
        changed
    }

    /// Drops an item from every group, e.g. after its wallpaper was deleted.
    pub fn remove_key_everywhere(&mut self, key: &str) -> usize {
        let ids: Vec<String> = self.groups.iter().map(|group| group.id.clone()).collect();
        ids.iter().filter(|id| self.remove_item(id, key)).count()
    }

    pub fn start_rotation(&mut self, group_id: &str) -> bool {
        if !self.group(group_id).is_some_and(|group| !group.items.is_empty()) {
            return false;
        }
        self.rotation = Some(Rotation {
            group_id: group_id.to_owned(),
            index: -1,
            last_switch_ms: 0,
            shuffle_order: Vec::new(),
        });
        true
    }

    pub fn stop_rotation(&mut self) {
        self.rotation = None;
    }

    /// Advances the rotation by `step` and returns the item to apply.
    /// `random` supplies indices for the shuffle (bounded by its argument).
    pub fn advance(
        &mut self,
        now_ms: i64,
        step: i64,
        random: &mut dyn FnMut(usize) -> usize,
    ) -> Option<GroupItem> {
        let rotation = self.rotation.as_ref()?;
        let group = self.group(&rotation.group_id)?;
        let count = group.items.len();
        if count == 0 {
            return None;
        }
        let current = rotation.index;
        let shuffle = group.shuffle && count > 1 && step > 0;
        let keys: Vec<String> = group.items.iter().map(GroupItem::key).collect();
        let mut order = rotation.shuffle_order.clone();
        let next = if shuffle {
            // Each pass visits every item once in random order and never
            // repeats the current item across a pass boundary.
            order.retain(|key| keys.contains(key));
            if order.is_empty() {
                let current_key =
                    (current >= 0 && (current as usize) < count).then(|| keys[current as usize].clone());
                order = keys.iter().filter(|key| Some(*key) != current_key.as_ref()).cloned().collect();
                for i in (1..order.len()).rev() {
                    order.swap(i, random(i + 1).min(i));
                }
            }
            let key = order.remove(0);
            keys.iter().position(|other| *other == key).unwrap_or(0)
        } else if current < 0 {
            if step >= 0 { 0 } else { count - 1 }
        } else {
            (current + step).rem_euclid(count as i64) as usize
        };
        let item = group.items[next].clone();
        let rotation = self.rotation.as_mut()?;
        rotation.index = next as i64;
        rotation.last_switch_ms = now_ms;
        rotation.shuffle_order = order;
        Some(item)
    }

    /// Milliseconds until the next automatic switch, or None.
    pub fn ms_until_next(&self, now_ms: i64) -> Option<i64> {
        if !self.rotation_is_timed() {
            return None;
        }
        let rotation = self.rotation.as_ref()?;
        let group = self.group(&rotation.group_id)?;
        let due = rotation.last_switch_ms + i64::from(group.interval_minutes) * 60_000;
        Some((due - now_ms).max(0))
    }

    pub fn to_json(&self) -> Value {
        let rotation = self.rotation.as_ref();
        let groups: Vec<Value> = self
            .groups
            .iter()
            .map(|group| {
                let rotating = rotation.is_some_and(|r| r.group_id == group.id);
                let items: Vec<Value> = group
                    .items
                    .iter()
                    .map(|item| {
                        json!({
                            "key": item.key(),
                            "source": item.source,
                            "id": item.id,
                            "name": item.name,
                            "preview": item.preview,
                            "type": item.kind,
                        })
                    })
                    .collect();
                json!({
                    "id": group.id,
                    "name": group.name,
                    "intervalMinutes": group.interval_minutes,
                    "shuffle": group.shuffle,
                    "count": group.items.len(),
                    "rotating": rotating,
                    "currentIndex": if rotating { rotation.map_or(-1, |r| r.index) } else { -1 },
                    "items": items,
                })
            })
            .collect();
        json!({
            "groups": groups,
            "rotationGroupId": rotation.map(|r| r.group_id.clone()).unwrap_or_default(),
            "rotationTimed": self.rotation_is_timed(),
            "nextSwitchMs": rotation
                .and_then(|_| self.ms_until_next(now_ms()))
                .map(|ms| now_ms() + ms),
        })
    }
}

pub fn now_ms() -> i64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |duration| duration.as_millis() as i64)
}

fn write_atomic(path: &Path, bytes: &[u8]) -> std::io::Result<()> {
    let parent = path.parent().unwrap_or(Path::new("."));
    fs::create_dir_all(parent)?;
    let temporary = parent.join(format!(
        ".{}.{}.tmp",
        path.file_name().and_then(|name| name.to_str()).unwrap_or("groups"),
        std::process::id()
    ));
    let result = (|| {
        let mut file = fs::File::create(&temporary)?;
        file.write_all(bytes)?;
        file.sync_all()?;
        fs::rename(&temporary, path)
    })();
    if result.is_err() {
        let _ = fs::remove_file(&temporary);
    }
    result
}

#[cfg(test)]
mod tests {
    use super::*;

    fn item(id: &str) -> GroupItem {
        GroupItem { source: "engine".into(), id: id.into(), ..Default::default() }
    }

    fn store_with(ids: &[&str]) -> (tempfile::TempDir, GroupStore) {
        let dir = tempfile::tempdir().unwrap();
        let mut store = GroupStore::new(dir.path().join("groups.json"));
        assert!(store.create_group("g", "Nature"));
        for id in ids {
            assert!(store.add_item("g", item(id)));
        }
        (dir, store)
    }

    #[test]
    fn names_are_unique_and_trimmed() {
        let (_dir, mut store) = store_with(&[]);
        assert!(store.create_group("h", "  nature \n"));
        assert_eq!(store.group("h").unwrap().name, "nature 2");
        assert!(store.rename_group("h", "Nature"));
        assert_eq!(store.group("h").unwrap().name, "Nature 2");
        assert!(!store.rename_group("h", "   "));
    }

    #[test]
    fn rejects_duplicates_and_invalid_items() {
        let (_dir, mut store) = store_with(&["1"]);
        assert!(!store.add_item("g", item("1")));
        assert!(!store.add_item("g", GroupItem { source: "web".into(), id: "2".into(), ..Default::default() }));
        assert!(!store.add_item("missing", item("2")));
    }

    #[test]
    fn sequential_rotation_wraps_both_ways() {
        let (_dir, mut store) = store_with(&["1", "2", "3"]);
        assert!(store.start_rotation("g"));
        let mut never = |_: usize| 0;
        assert_eq!(store.advance(10, 1, &mut never).unwrap().id, "1");
        assert_eq!(store.advance(20, 1, &mut never).unwrap().id, "2");
        assert_eq!(store.advance(30, -1, &mut never).unwrap().id, "1");
        assert_eq!(store.advance(40, -1, &mut never).unwrap().id, "3");
        assert_eq!(store.rotation().unwrap().last_switch_ms, 40);
    }

    #[test]
    fn shuffle_visits_every_item_once_per_pass() {
        let (_dir, mut store) = store_with(&["1", "2", "3", "4"]);
        store.set_shuffle("g", true);
        store.start_rotation("g");
        let mut seed = 7usize;
        let mut random = move |bound: usize| {
            seed = seed.wrapping_mul(1103515245).wrapping_add(12345);
            (seed >> 8) % bound
        };
        let first = store.advance(0, 1, &mut random).unwrap().id;
        let mut seen = vec![first.clone()];
        for _ in 0..3 {
            seen.push(store.advance(0, 1, &mut random).unwrap().id);
        }
        // A pass started after `first`, so the next three are the others.
        let mut rest = seen[1..].to_vec();
        rest.sort();
        let mut expected: Vec<String> =
            ["1", "2", "3", "4"].iter().map(|s| s.to_string()).filter(|id| *id != first).collect();
        expected.sort();
        assert_eq!(rest, expected);
        let next = store.advance(0, 1, &mut random).unwrap().id;
        assert_ne!(next, *seen.last().unwrap());
    }

    #[test]
    fn removing_items_keeps_rotation_position() {
        let (_dir, mut store) = store_with(&["1", "2", "3"]);
        store.start_rotation("g");
        let mut never = |_: usize| 0;
        store.advance(0, 1, &mut never);
        store.advance(0, 1, &mut never); // at "2"
        assert!(store.remove_item("g", "engine:2"));
        assert_eq!(store.advance(0, 1, &mut never).unwrap().id, "3");
        assert_eq!(store.remove_key_everywhere("engine:3"), 1);
        assert_eq!(store.advance(0, 1, &mut never).unwrap().id, "1");
    }

    #[test]
    fn move_tracks_the_current_item() {
        let (_dir, mut store) = store_with(&["1", "2", "3"]);
        store.start_rotation("g");
        let mut never = |_: usize| 0;
        store.advance(0, 1, &mut never); // at "1"
        assert!(store.move_item("g", 0, 2));
        assert_eq!(store.rotation().unwrap().index, 2);
        assert_eq!(store.advance(0, 1, &mut never).unwrap().id, "2");
    }

    #[test]
    fn timing_requires_interval_and_two_items() {
        let (_dir, mut store) = store_with(&["1"]);
        store.start_rotation("g");
        assert_eq!(store.ms_until_next(0), None);
        store.add_item("g", item("2"));
        let mut never = |_: usize| 0;
        store.advance(1_000, 1, &mut never);
        assert_eq!(store.ms_until_next(1_000), Some(30 * 60_000));
        store.set_interval("g", 0);
        assert_eq!(store.ms_until_next(1_000), None);
    }

    #[test]
    fn round_trips_and_drops_invalid_entries() {
        let (dir, mut store) = store_with(&["1", "2"]);
        store.start_rotation("g");
        store.save().unwrap();
        let mut loaded = GroupStore::new(store.path.clone());
        loaded.load().unwrap();
        assert_eq!(loaded.groups(), store.groups());
        assert_eq!(loaded.rotation().unwrap().group_id, "g");

        let path = dir.path().join("bad.json");
        fs::write(
            &path,
            r#"{"groups":[{"id":"a","name":"A","items":[{"source":"engine","id":"1"},
               {"source":"engine","id":"1"},{"source":"x","id":"2"}]},{"id":"a","name":"dup"}],
               "rotation":{"groupId":"gone"}}"#,
        )
        .unwrap();
        let mut bad = GroupStore::new(path);
        bad.load().unwrap();
        assert_eq!(bad.groups().len(), 1);
        assert_eq!(bad.groups()[0].items.len(), 1);
        assert!(bad.rotation().is_none());
    }

    #[test]
    fn deleting_rotating_group_stops_rotation() {
        let (_dir, mut store) = store_with(&["1"]);
        store.start_rotation("g");
        assert!(store.delete_group("g"));
        assert!(store.rotation().is_none());
    }
}
