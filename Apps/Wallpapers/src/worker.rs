//! The worker thread owns all state: the Paper and engine clients, the
//! library caches, the groups and the rotation timer. The QObject only
//! sends commands and receives JSON snapshots, so blocking IPC never runs
//! on the UI thread.

use crate::engine::{self, EngineClient, Status};
use crate::groups::{self, GroupItem, GroupStore};
use crate::paper::{self, PaperClient};
use serde_json::{Value, json};
use std::collections::hash_map::RandomState;
use std::hash::{BuildHasher, Hasher};
use std::sync::mpsc::{Receiver, RecvTimeoutError, Sender, channel};
use std::time::Duration;

const PAPER_RETRY: Duration = Duration::from_secs(2);

pub enum Command {
    Refresh,
    Apply(String),
    Import(Vec<String>),
    RemoveStatic(String),
    SetFit(String),
    SetDisplay(String),
    Engine(String),
    LoadProperties(String),
    SetProperty { id: String, key: String, value: String },
    ResetProperty { id: String, key: String },
    CreateGroup { id: String, name: String, first_item: String },
    RenameGroup { id: String, name: String },
    DeleteGroup(String),
    AddToGroup { group: String, key: String },
    RemoveFromGroup { group: String, key: String },
    MoveInGroup { group: String, from: usize, to: usize },
    SetGroupInterval { group: String, minutes: u32 },
    SetGroupShuffle { group: String, shuffle: bool },
    StartGroup(String),
    StopRotation,
    Step(i64),
    Show,
}

pub enum Event {
    Library(String),
    State(String),
    Groups(String),
    Properties(String),
    Error(String),
    Notice(String),
    Busy(bool),
    Show,
}

pub struct Worker {
    sender: Sender<Command>,
}

impl Worker {
    pub fn spawn(emit: impl Fn(Event) + Send + 'static) -> Option<Self> {
        let (sender, receiver) = channel();
        std::thread::Builder::new()
            .name(String::from("wallpapers-worker"))
            .spawn(move || State::new(Box::new(emit)).run(receiver))
            .ok()?;
        Some(Self { sender })
    }

    pub fn send(&self, command: Command) {
        let _ = self.sender.send(command);
    }

    pub fn sender(&self) -> Sender<Command> {
        self.sender.clone()
    }
}

struct State {
    emit: Box<dyn Fn(Event) + Send>,
    paper: PaperClient,
    engine: EngineClient,
    engine_present: bool,
    /// The daemon answers. While it is down the library still comes from
    /// its catalog and applying an animated wallpaper starts it.
    engine_running: bool,
    store: GroupStore,
    paper_items: Vec<Value>,
    engine_items: Vec<Value>,
    displays: Vec<Value>,
    selected_display: String,
    status: Status,
    engine_error: String,
    paper_error: String,
    paper_current: String,
    fit: String,
    properties_id: String,
}

fn random_below(bound: usize) -> usize {
    let mut hasher = RandomState::new().build_hasher();
    hasher.write_i64(groups::now_ms());
    (hasher.finish() % bound.max(1) as u64) as usize
}

impl State {
    fn new(emit: Box<dyn Fn(Event) + Send>) -> Self {
        Self {
            emit,
            paper: PaperClient::new(paper::default_endpoint()),
            engine: EngineClient::default(),
            engine_present: false,
            engine_running: false,
            store: GroupStore::new(groups::default_path()),
            paper_items: Vec::new(),
            engine_items: Vec::new(),
            displays: Vec::new(),
            selected_display: String::new(),
            status: Status::default(),
            engine_error: String::new(),
            paper_error: String::new(),
            paper_current: String::new(),
            fit: String::from("cover"),
            properties_id: String::new(),
        }
    }

    fn run(mut self, receiver: Receiver<Command>) {
        if let Err(error) = self.store.load() {
            (self.emit)(Event::Error(error));
        }
        self.publish_groups();
        self.handle(Command::Refresh);
        loop {
            let mut timeout = self
                .store
                .ms_until_next(groups::now_ms())
                .map_or(Duration::from_secs(3600), |ms| Duration::from_millis(ms as u64 + 50));
            // The shell may still be starting (or restarting): poll Paper
            // until it answers instead of showing an empty library.
            if !self.paper_error.is_empty() {
                timeout = timeout.min(PAPER_RETRY);
            }
            match receiver.recv_timeout(timeout) {
                Ok(command) => self.handle(command),
                Err(RecvTimeoutError::Timeout) => {
                    if self.store.ms_until_next(groups::now_ms()) == Some(0) {
                        self.rotate(1, true);
                    }
                    if !self.paper_error.is_empty() {
                        self.refresh_paper();
                        if self.paper_error.is_empty() {
                            self.publish_library();
                            self.publish_state();
                        }
                    }
                }
                Err(RecvTimeoutError::Disconnected) => break,
            }
        }
    }

    fn handle(&mut self, command: Command) {
        if matches!(command, Command::Show) {
            (self.emit)(Event::Show);
            return;
        }
        (self.emit)(Event::Busy(true));
        let result = self.dispatch(command);
        match result {
            Ok(Some(notice)) => (self.emit)(Event::Notice(notice)),
            Ok(None) => {}
            Err(error) => (self.emit)(Event::Error(error)),
        }
        (self.emit)(Event::Busy(false));
    }

    fn dispatch(&mut self, command: Command) -> Result<Option<String>, String> {
        match command {
            Command::Refresh => {
                self.refresh_paper();
                self.refresh_engine(true);
                self.publish_library();
                self.publish_state();
                Ok(None)
            }
            Command::Apply(key) => {
                self.apply_key(&key)?;
                Ok(None)
            }
            Command::Import(paths) => self.import(paths),
            Command::RemoveStatic(id) => {
                self.paper.remove(&id)?;
                if self.store.remove_key_everywhere(&format!("paper:{id}")) > 0 {
                    self.save_groups()?;
                }
                self.refresh_paper();
                self.publish_library();
                self.publish_state();
                Ok(Some(String::from("Wallpaper removed.")))
            }
            Command::SetFit(fit) => {
                if !paper::FITS.contains(&fit.as_str()) {
                    return Err(String::from("Unsupported fit."));
                }
                self.fit = fit;
                if !self.paper_current.is_empty() && !self.engine_playing() {
                    let current = self.paper_current.clone();
                    self.paper.select(&current, &self.fit)?;
                }
                self.publish_state();
                Ok(None)
            }
            Command::SetDisplay(id) => {
                self.selected_display = id;
                self.publish_state();
                Ok(None)
            }
            Command::Engine(action) => {
                let allowed = ["pause", "resume", "mute", "unmute", "stop", "start", "next", "previous"];
                if !allowed.contains(&action.as_str()) {
                    return Err(String::from("Unknown engine action."));
                }
                if action == "start" && !self.engine_running {
                    engine::start_provider(&mut self.engine)?;
                    self.refresh_engine(true);
                    self.publish_library();
                } else {
                    self.engine.run(&[&action])?;
                }
                self.refresh_engine(false);
                self.publish_state();
                Ok(None)
            }
            Command::LoadProperties(id) => {
                let response = self.engine.run(&["property", "list", &id])?;
                self.properties_id = id.clone();
                (self.emit)(Event::Properties(engine::parse_properties(&id, &response).to_string()));
                Ok(None)
            }
            Command::SetProperty { id, key, value } => {
                self.engine.run(&["property", "set", &id, &key, &value])?;
                self.reload_properties(&id)
            }
            Command::ResetProperty { id, key } => {
                self.engine.run(&["property", "reset", &id, &key])?;
                self.reload_properties(&id)
            }
            Command::CreateGroup { id, name, first_item } => {
                if !self.store.create_group(&id, &name) {
                    return Err(String::from("Could not create the group."));
                }
                if !first_item.is_empty() {
                    let item = self.group_item(&first_item)?;
                    self.store.add_item(&id, item);
                }
                self.save_groups()?;
                Ok(None)
            }
            Command::RenameGroup { id, name } => self.mutate_groups(|store| store.rename_group(&id, &name)),
            Command::DeleteGroup(id) => self.mutate_groups(|store| store.delete_group(&id)),
            Command::AddToGroup { group, key } => {
                let item = self.group_item(&key)?;
                let name = self.store.group(&group).map(|g| g.name.clone()).unwrap_or_default();
                if !self.store.add_item(&group, item) {
                    return Ok(Some(format!("Already in “{name}”.")));
                }
                self.save_groups()?;
                Ok(Some(format!("Added to “{name}”.")))
            }
            Command::RemoveFromGroup { group, key } => {
                self.mutate_groups(|store| store.remove_item(&group, &key))
            }
            Command::MoveInGroup { group, from, to } => {
                self.mutate_groups(|store| store.move_item(&group, from, to))
            }
            Command::SetGroupInterval { group, minutes } => {
                self.mutate_groups(|store| store.set_interval(&group, minutes))
            }
            Command::SetGroupShuffle { group, shuffle } => {
                self.mutate_groups(|store| store.set_shuffle(&group, shuffle))
            }
            Command::StartGroup(group) => {
                if !self.store.start_rotation(&group) {
                    return Err(String::from("Add wallpapers to the group first."));
                }
                self.rotate(1, false);
                self.save_groups()?;
                Ok(None)
            }
            Command::StopRotation => {
                self.store.stop_rotation();
                self.save_groups()?;
                Ok(None)
            }
            Command::Step(step) => {
                if self.store.rotation().is_none() {
                    return Err(String::from("No group is playing."));
                }
                self.rotate(step, false);
                Ok(None)
            }
            Command::Show => Ok(None),
        }
    }

    fn reload_properties(&mut self, id: &str) -> Result<Option<String>, String> {
        let response = self.engine.run(&["property", "list", id])?;
        if self.properties_id == id {
            (self.emit)(Event::Properties(engine::parse_properties(id, &response).to_string()));
        }
        Ok(None)
    }

    fn mutate_groups(&mut self, change: impl FnOnce(&mut GroupStore) -> bool) -> Result<Option<String>, String> {
        if change(&mut self.store) {
            self.save_groups()?;
        }
        Ok(None)
    }

    fn save_groups(&mut self) -> Result<(), String> {
        let result = self.store.save();
        self.publish_groups();
        result
    }

    fn find_item(&self, key: &str) -> Option<&Value> {
        self.paper_items.iter().chain(self.engine_items.iter()).find(|item| item["key"] == key)
    }

    fn group_item(&self, key: &str) -> Result<GroupItem, String> {
        let item = self.find_item(key).ok_or_else(|| String::from("That wallpaper is no longer in the library."))?;
        Ok(GroupItem {
            source: item["source"].as_str().unwrap_or_default().to_owned(),
            id: item["id"].as_str().unwrap_or_default().to_owned(),
            name: item["name"].as_str().unwrap_or_default().to_owned(),
            preview: item["preview"].as_str().unwrap_or_default().to_owned(),
            kind: item["type"].as_str().unwrap_or_default().to_owned(),
        })
    }

    fn rotate(&mut self, step: i64, automatic: bool) {
        let count = self
            .store
            .rotation()
            .and_then(|rotation| self.store.group(&rotation.group_id))
            .map_or(0, |group| group.items.len());
        // Skip entries whose wallpaper disappeared, at most once around.
        for _ in 0..count.max(1) {
            let Some(item) = self.store.advance(groups::now_ms(), step, &mut random_below) else {
                break;
            };
            match self.apply_key(&item.key()) {
                Ok(()) => break,
                Err(error) if automatic => eprintln!("astrea-wallpapers: rotation skipped {}: {error}", item.key()),
                Err(error) => {
                    (self.emit)(Event::Error(error));
                    break;
                }
            }
        }
        if let Err(error) = self.store.save() {
            (self.emit)(Event::Error(error));
        }
        self.publish_groups();
    }

    fn engine_playing(&self) -> bool {
        !self.status.stopped && !self.status.playing.is_empty()
    }

    fn target_displays(&self) -> Vec<String> {
        let all: Vec<String> =
            self.displays.iter().filter_map(|d| d["id"].as_str().map(str::to_owned)).collect();
        if !self.selected_display.is_empty() && all.contains(&self.selected_display) {
            vec![self.selected_display.clone()]
        } else {
            all
        }
    }

    fn apply_key(&mut self, key: &str) -> Result<(), String> {
        let (source, id) = key.split_once(':').ok_or_else(|| String::from("Invalid wallpaper."))?;
        match source {
            "paper" => {
                self.paper.select(id, &self.fit)?;
                // The engine's texture replaces Paper on the native display,
                // so a static choice also stops animated playback.
                if self.engine_present && self.engine_playing() {
                    self.engine.run(&["stop"])?;
                }
                self.refresh_paper();
                self.refresh_engine(false);
            }
            "engine" => {
                if !self.engine_running {
                    engine::start_provider(&mut self.engine)?;
                    self.refresh_engine(true);
                }
                if self.displays.is_empty() {
                    self.refresh_engine(false);
                }
                // The daemon registers the native display shortly after it
                // starts; wait for it rather than failing the first apply.
                let deadline = std::time::Instant::now() + std::time::Duration::from_secs(5);
                while self.displays.is_empty() && std::time::Instant::now() < deadline {
                    std::thread::sleep(std::time::Duration::from_millis(250));
                    self.refresh_engine(false);
                }
                let displays = self.target_displays();
                if displays.is_empty() {
                    return Err(String::from(
                        "No Typhon wallpaper display is registered. Start the engine and restart the session if needed.",
                    ));
                }
                let mut arguments = vec!["wallpaper", "apply", id];
                for display in &displays {
                    arguments.extend(["--display", display.as_str()]);
                }
                self.engine.run(&arguments)?;
                if self.status.stopped {
                    self.engine.run(&["start"])?;
                }
                self.refresh_engine(false);
                // The daemon may report playback lazily; keep the choice visible.
                if self.status.playing.is_empty() && !self.status.stopped {
                    self.status.playing = displays.into_iter().map(|d| (d, id.to_owned())).collect();
                }
            }
            _ => return Err(String::from("Invalid wallpaper.")),
        }
        self.publish_library();
        self.publish_state();
        Ok(())
    }

    fn import(&mut self, paths: Vec<String>) -> Result<Option<String>, String> {
        let mut added = 0;
        let mut errors = Vec::new();
        for path in paths.iter().take(200) {
            let path = path.strip_prefix("file://").map(percent_decode).unwrap_or_else(|| path.clone());
            let name = std::path::Path::new(&path)
                .file_stem()
                .map(|stem| stem.to_string_lossy().replace(['_', '-'], " "))
                .unwrap_or_default();
            match self.paper.add(&path, &name) {
                Ok(_) => added += 1,
                Err(error) => errors.push(error),
            }
        }
        self.refresh_paper();
        self.publish_library();
        if let Some(error) = errors.first() {
            return Err(if added > 0 { format!("{added} added; {error}") } else { error.clone() });
        }
        Ok(Some(format!("{added} wallpaper{} added.", if added == 1 { "" } else { "s" })))
    }

    fn refresh_paper(&mut self) {
        match self.paper.list() {
            Ok(response) => {
                let (items, current, fit) = paper::project_library(&response);
                self.paper_items = items;
                self.paper_current = current;
                self.fit = fit;
                self.paper_error.clear();
            }
            Err(error) => self.paper_error = error,
        }
    }

    fn refresh_engine(&mut self, library: bool) {
        self.engine_present = engine::provider_present();
        if !self.engine_present {
            self.engine_items.clear();
            self.displays.clear();
            self.status = Status::default();
            self.engine_error.clear();
            return;
        }
        match self.engine.run(&["status"]) {
            Err(error) if error == engine::NOT_RUNNING || !self.engine_running && error.contains("not running") => {
                self.engine_running = false;
                self.status = Status { stopped: true, ..Status::default() };
                self.displays.clear();
                if library || self.engine_items.is_empty() {
                    match engine::offline_library() {
                        Ok(items) => {
                            self.engine_items = items;
                            self.engine_error.clear();
                        }
                        Err(error) => self.engine_error = error,
                    }
                } else {
                    self.engine_error.clear();
                }
                return;
            }
            Err(error) => {
                self.engine_running = false;
                self.engine_error = error;
                return;
            }
            Ok(response) => {
                self.engine_running = true;
                self.status = engine::parse_status(&response);
            }
        }
        let result = (|| -> Result<(), String> {
            self.displays = engine::parse_displays(&self.engine.run(&["display", "list"])?);
            if library {
                let response = self.engine.run(&["wallpaper", "list", "--page-size", "1000"])?;
                self.engine_items = engine::project_library(&response);
            }
            Ok(())
        })();
        self.engine_error = result.err().unwrap_or_default();
        // Displays report their wallpaper even when status playback does not.
        if self.status.playing.is_empty() && !self.status.stopped {
            self.status.playing = self
                .displays
                .iter()
                .filter_map(|d| {
                    let wallpaper = d["wallpaperId"].as_str().filter(|w| !w.is_empty())?;
                    Some((d["id"].as_str().unwrap_or_default().to_owned(), wallpaper.to_owned()))
                })
                .collect();
        }
    }

    fn current_keys(&self) -> Vec<String> {
        if self.engine_playing() {
            self.status.playing.iter().map(|(_, id)| format!("engine:{id}")).collect()
        } else if self.paper_current.is_empty() {
            Vec::new()
        } else {
            vec![format!("paper:{}", self.paper_current)]
        }
    }

    fn publish_library(&self) {
        let current = self.current_keys();
        let mark = |items: &[Value]| -> Vec<Value> {
            items
                .iter()
                .cloned()
                .map(|mut item| {
                    let is_current = item["key"].as_str().is_some_and(|key| current.iter().any(|c| c == key));
                    item["current"] = json!(is_current);
                    item
                })
                .collect()
        };
        let library = json!({
            "pictures": mark(&self.paper_items),
            "animated": mark(&self.engine_items),
        });
        (self.emit)(Event::Library(library.to_string()));
    }

    fn publish_state(&self) {
        let state = json!({
            "paperAvailable": self.paper_error.is_empty(),
            "paperError": self.paper_error,
            "engineInstalled": self.engine_present,
            "engineAvailable": self.engine_present && self.engine_error.is_empty(),
            "engineRunning": self.engine_running,
            "engineError": self.engine_error,
            "paused": self.status.paused,
            "muted": self.status.muted,
            "stopped": self.status.stopped,
            "playing": self.engine_playing(),
            "displays": self.displays,
            "selectedDisplay": self.selected_display,
            "fit": self.fit,
            "currentKeys": self.current_keys(),
        });
        (self.emit)(Event::State(state.to_string()));
    }

    fn publish_groups(&self) {
        (self.emit)(Event::Groups(self.store.to_json().to_string()));
    }
}

fn percent_decode(text: &str) -> String {
    let bytes = text.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'%'
            && i + 2 < bytes.len()
            && let Some(byte) = std::str::from_utf8(&bytes[i + 1..i + 3])
                .ok()
                .and_then(|hex| u8::from_str_radix(hex, 16).ok())
        {
            out.push(byte);
            i += 3;
            continue;
        }
        out.push(bytes[i]);
        i += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

/// A fresh group ID (time plus per-process random state).
pub fn new_group_id() -> String {
    let mut hasher = RandomState::new().build_hasher();
    hasher.write_i64(groups::now_ms());
    hasher.write_u32(std::process::id());
    format!("{:016x}{:08x}", hasher.finish(), random_below(u32::MAX as usize) as u32)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn decodes_file_urls() {
        assert_eq!(percent_decode("/a%20b/%C3%A7.png"), "/a b/ç.png");
        assert_eq!(percent_decode("/100%"), "/100%");
    }

    #[test]
    fn group_ids_are_distinct() {
        assert_ne!(new_group_id(), new_group_id());
    }
}
