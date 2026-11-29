//! The worker thread owns all state: the Paper and engine clients, the
//! library caches, the groups and the rotation timer. The QObject only
//! sends commands and receives JSON snapshots, so blocking IPC never runs
//! on the UI thread.

use crate::engine::{self, EngineClient, Status};
use crate::groups::{self, GroupItem, GroupStore};
use crate::paper::{self, PaperClient};
use crate::settings::{self, AppSettings};
use serde_json::{Value, json};
use std::collections::hash_map::RandomState;
use std::hash::{BuildHasher, Hasher};
use std::sync::mpsc::{Receiver, RecvTimeoutError, Sender, channel};
use std::time::{Duration, Instant};

const PAPER_RETRY: Duration = Duration::from_secs(2);
/// Time a freshly applied animated wallpaper gets to load before its
/// frame is captured for the desktop picture.
/// File stem (and so Paper display name) of captured frames.
const FRAME_PICTURE_NAME: &str = "astrea-animated-frame";

fn is_frame_picture_name(name: &str) -> bool {
    // "frame" is the name used by the first version of the capture.
    name == FRAME_PICTURE_NAME || name == "frame"
}

const FRAME_CAPTURE_DELAY: Duration = Duration::from_millis(2500);

pub enum Command {
    Refresh,
    Apply { key: String, request: i32 },
    Import(Vec<String>),
    RemoveStatic(String),
    SetFit(String),
    SetDisplay(String),
    Engine(String),
    LoadProperties(String),
    SetProperty { id: String, key: String, value: String },
    ResetProperty { id: String, key: String },
    ResetProperties(String),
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
    SaveSettings(String),
    Color { key: String, json: String, persist: bool, request: String },
    HomePreview { key: String, play: bool },
    Show,
}

pub enum Event {
    Library(String),
    State(String),
    Preview(String),
    Groups(String),
    Properties(String),
    Settings(String),
    Error(String),
    Notice(String),
    Busy(bool),
    ApplyFinished { request: i32, success: bool },
    ColorFinished { key: String, request: String, success: bool },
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

struct HomePreview {
    key: String,
    path: std::path::PathBuf,
    live: bool,
    renew: Instant,
    modified: Option<std::time::SystemTime>,
    revision: u64,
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
    properties_model: Value,
    // One selected scene, keyed by file identity; never scan it on every slider update.
    parallax_cache: Option<(std::path::PathBuf, u64, std::time::SystemTime, Option<bool>)>,
    app_settings: AppSettings,
    /// An animated wallpaper whose frame becomes the desktop picture.
    pending_frame: Option<(Instant, String)>,
    applied_color: settings::WallpaperColor,
    home_preview: Option<HomePreview>,
}

fn random_below(bound: usize) -> usize {
    let mut hasher = RandomState::new().build_hasher();
    hasher.write_i64(groups::now_ms());
    (hasher.finish() % bound.max(1) as u64) as usize
}

impl State {
    fn new(emit: Box<dyn Fn(Event) + Send>) -> Self {
        let app_settings = settings::load_app();
        let fit = app_settings.picture_fit.clone().unwrap_or_else(|| "cover".into());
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
            fit,
            properties_id: String::new(),
            properties_model: Value::Null,
            parallax_cache: None,
            app_settings,
            pending_frame: None,
            applied_color: settings::WallpaperColor::default(),
            home_preview: None,
        }
    }

    fn run(mut self, receiver: Receiver<Command>) {
        if let Err(error) = self.store.load() {
            (self.emit)(Event::Error(error));
        }
        self.publish_groups();
        self.publish_settings();
        self.handle(Command::Refresh);
        if let Some(key) = self.current_keys().first().cloned() {
            // Restore the selected wallpaper's adjustment when opening the app.
            if let Err(error) = self.activate_color(&key) { (self.emit)(Event::Error(error)); }
        }
        // A daemon left running with nothing to play is pure overhead.
        if self.engine_running && (self.status.stopped || (!self.engine_playing() && self.app_settings.engine_wallpaper.is_empty())) {
            match self.shut_down_engine() {
                Ok(()) => self.publish_state(),
                Err(error) => (self.emit)(Event::Error(error)),
            }
        }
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
            if let Some((due, _)) = &self.pending_frame {
                timeout = timeout.min(due.saturating_duration_since(Instant::now()));
            }
            if self.home_preview.as_ref().is_some_and(|p| p.live) {
                timeout = timeout.min(Duration::from_millis(80));
            }
            match receiver.recv_timeout(timeout) {
                Ok(command) => self.handle(command),
                Err(RecvTimeoutError::Timeout) => {
                    if self.store.ms_until_next(groups::now_ms()) == Some(0) {
                        self.rotate(1, true);
                    }
                    if self.pending_frame.as_ref().is_some_and(|(due, _)| *due <= Instant::now()) {
                        let (_, id) = self.pending_frame.take().unwrap();
                        if let Err(error) = self.frame_as_picture(&id) {
                            (self.emit)(Event::Error(error));
                        }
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
            self.poll_home_preview();
        }
        self.clear_home_preview();
    }

    fn handle(&mut self, command: Command) {
        if matches!(command, Command::Show) {
            (self.emit)(Event::Show);
            return;
        }
        if let Command::HomePreview { key, play } = command {
            self.set_home_preview(&key, play);
            return;
        }
        // Preview updates are bounded by the UI's coalescing timer and do
        // not change global busy state or rebuild the provider/library model.
        if let Command::Color { key, json, persist, request } = command {
            let result = self.edit_color(&key, &json, persist);
            let success = result.is_ok();
            if let Err(error) = result { (self.emit)(Event::Error(error)); }
            if persist { (self.emit)(Event::ColorFinished { key, request, success }); }
            return;
        }
        (self.emit)(Event::Busy(true));
        let apply_request = match &command {
            Command::Apply { request, .. } => Some(*request),
            _ => None,
        };
        let result = self.dispatch(command);
        if let Some(request) = apply_request {
            (self.emit)(Event::ApplyFinished { request, success: result.is_ok() });
        }
        match result {
            Ok(Some(notice)) => (self.emit)(Event::Notice(notice)),
            Ok(None) => {}
            Err(error) => (self.emit)(Event::Error(error)),
        }
        (self.emit)(Event::Busy(false));
    }

    fn dispatch(&mut self, command: Command) -> Result<Option<String>, String> {
        match command {
            Command::SaveSettings(json) => self.save_settings(&json),
            Command::Color { .. } | Command::HomePreview { .. } => unreachable!("handled as a lightweight update"),
            Command::Refresh => {
                self.publish_settings();
                self.refresh_paper();
                self.refresh_engine(true);
                self.publish_library();
                self.publish_state();
                Ok(None)
            }
            Command::Apply { key, .. } => {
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
                if !self.paper_current.is_empty() && !self.engine_playing() {
                    self.paper.select(&self.paper_current, &fit)?;
                }
                self.fit = fit;
                self.app_settings.picture_fit = Some(self.fit.clone());
                settings::save_app(&self.app_settings)?;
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
                if action == "stop" {
                    self.shut_down_engine()?;
                } else if action == "start" && !self.engine_running {
                    engine::start_provider(&mut self.engine, false)?;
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
                // A stale inspector request must never target a Paper item
                // or start the provider after a switch to a static wallpaper.
                if !self.engine_running || !self.engine_items.iter().any(|item| item["id"].as_str() == Some(id.as_str())) {
                    return Ok(None);
                }
                self.properties_id = id.clone();
                self.properties_model = Value::Null;
                let response = self.engine.run(&["property", "list", &id])?;
                self.publish_properties(&id, &response);
                Ok(None)
            }
            Command::SetProperty { id, key, value } => {
                let Some(item) = self.editable_property(&id, &key) else { return Ok(None); };
                if !engine::validate_property_edit(item, &value) { return Err("Invalid wallpaper property value.".into()); }
                // -- prevents values beginning with a hyphen being interpreted as CLI options.
                self.engine.run(&["property", "set", "--", &id, &key, &value])?;
                self.reload_properties(&id)
            }
            Command::ResetProperty { id, key } => {
                if self.editable_property(&id, &key).is_none() { return Ok(None); }
                self.engine.run(&["property", "reset", "--", &id, &key])?;
                self.reload_properties(&id)
            }
            Command::ResetProperties(id) => {
                if !self.engine_running || self.properties_id != id { return Ok(None); }
                let keys: Vec<String> = self.properties_model["items"].as_array().into_iter().flatten()
                    .filter(|item| item["supported"] == true && item["overridden"] == true)
                    .filter_map(|item| item["key"].as_str().map(str::to_owned)).collect();
                if keys.is_empty() { return Ok(None); }
                let mut connection = crate::control::Connection::open()?;
                // No atomic batch operation in this protocol. Refresh even
                // after partial failure, so the displayed state is authoritative.
                let result = keys.iter().try_for_each(|key| connection.reset_wallpaper_property(&id, key));
                drop(connection);
                let reload = self.reload_properties(&id);
                result?;
                reload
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

    fn editable_property(&self, id: &str, key: &str) -> Option<&Value> {
        if !self.engine_running || self.properties_id != id { return None; }
        self.properties_model["items"].as_array()?.iter()
            .find(|item| item["key"] == key && item["supported"] == true)
    }

    fn publish_properties(&mut self, id: &str, response: &serde_json::Map<String, Value>) {
        let mut model = engine::parse_properties(id, response);
        let resource = self.engine_items.iter().find(|item| item["id"].as_str() == Some(id))
            .and_then(|item| item["resource"].as_str()).map(std::path::PathBuf::from);
        if model["items"].as_array().is_some_and(|items| items.iter().any(|i| i["key"] == "waywallen.mouse_parallax"))
            && let Some(resource) = resource
            && let Ok(meta) = resource.metadata()
            && let Ok(modified) = meta.modified()
        {
            let valid = self.parallax_cache.as_ref().is_some_and(|(p, size, time, _)| p == &resource && *size == meta.len() && *time == modified);
            if !valid {
                let result = crate::scene_metadata::supports_parallax(&resource);
                self.parallax_cache = Some((resource, meta.len(), modified, result));
            }
            if self.parallax_cache.as_ref().is_some_and(|(_,_,_,result)| *result == Some(false))
                && let Some(items) = model["items"].as_array_mut()
            { items.retain(|item| item["key"] != "waywallen.mouse_parallax"); }
        }
        (self.emit)(Event::Properties(model.to_string()));
        self.properties_model = model;
    }

    fn reload_properties(&mut self, id: &str) -> Result<Option<String>, String> {
        let response = self.engine.run(&["property", "list", id])?;
        if self.properties_id == id {
            self.publish_properties(id, &response);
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

    fn clear_home_preview(&mut self) {
        if let Some(preview) = self.home_preview.take() {
            if preview.live { engine::live_preview(&preview.path, true); }
            let _ = std::fs::remove_file(preview.path);
            (self.emit)(Event::Preview("{}".into()));
        }
    }

    fn set_home_preview(&mut self, key: &str, play: bool) {
        if key.is_empty() || !key.starts_with("engine:") || !self.current_keys().iter().any(|k| k == key) {
            self.clear_home_preview();
            return;
        }
        if let Some(preview) = self.home_preview.as_mut().filter(|p| p.key == key) {
            if !play {
                if preview.live { engine::live_preview(&preview.path, true); preview.live = false; }
                return;
            }
            if preview.live { return; }
        }
        self.clear_home_preview();
        if !play { return; }
        let Some(directory) = paper::runtime_dir() else { return; };
        let nonce = groups::now_ms();
        let mut path = directory.join(format!("astrea-wallpaper-preview-{}-{nonce}.bmp", std::process::id()));
        let live = engine::live_preview(&path, false);
        if !live {
            // Older compositors still provide a high-resolution one-shot poster.
            path.set_extension("png");
            if engine::capture_frame(&path).is_err() { return; }
        }
        self.home_preview = Some(HomePreview { key: key.to_owned(), path, live,
            renew: Instant::now() + Duration::from_secs(2), modified: None, revision: 0 });
        self.poll_home_preview();
    }

    fn poll_home_preview(&mut self) {
        if self.home_preview.as_ref().is_some_and(|p| !self.current_keys().contains(&p.key)) {
            self.clear_home_preview();
            return;
        }
        let Some(preview) = self.home_preview.as_mut() else { return; };
        if preview.live && Instant::now() >= preview.renew {
            preview.live = engine::live_preview(&preview.path, false);
            preview.renew = Instant::now() + Duration::from_secs(2);
        }
        let Ok(modified) = std::fs::metadata(&preview.path).and_then(|m| m.modified()) else { return; };
        if preview.modified == Some(modified) { return; }
        preview.modified = Some(modified);
        preview.revision += 1;
        let url = format!("{}?frame={}", paper::file_url(&preview.path.to_string_lossy()),preview.revision);
        (self.emit)(Event::Preview(json!({"key":preview.key,"url":url,"live":preview.live}).to_string()));
    }

    fn engine_playing(&self) -> bool {
        !self.status.stopped && !self.status.playing.is_empty()
    }

    fn shut_down_engine(&mut self) -> Result<(), String> {
        self.pending_frame = None;
        engine::shut_down(&mut self.engine)?;
        self.properties_id.clear();
        self.properties_model = Value::Null;
        (self.emit)(Event::Properties(json!({ "items": [] }).to_string()));
        self.refresh_engine(false);
        Ok(())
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
        // New intent supersedes any capture scheduled by the previous selection.
        self.pending_frame = None;
        self.clear_home_preview();
        match source {
            "paper" => {
                self.paper.select(id, &self.fit)?;
                // The engine's texture replaces Paper on the native display,
                // so a static choice shuts the engine down entirely: no
                // plugin process stays behind a static wallpaper.
                if self.engine_present && self.engine_running {
                    self.shut_down_engine()?;
                }
                // Paper acknowledged the requested picture, and animated
                // playback has stopped. Publish before reading the library.
                self.paper_current = id.to_owned();
                if let Err(error) = self.activate_color(key) { (self.emit)(Event::Error(error)); }
                self.publish_state();
                self.publish_library();
                self.refresh_paper();
            }
            "engine" => {
                // A captured fallback always uses cover; do not let that
                // overwrite the independent static picture preference.
                if self.app_settings.picture_fit.is_none() {
                    self.app_settings.picture_fit = Some(self.fit.clone());
                    settings::save_app(&self.app_settings)?;
                }
                if !self.engine_running {
                    engine::start_provider(&mut self.engine, true)?;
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
                // Resume before applying: start may restore the previously
                // stored wallpaper, so the explicit apply must be last.
                if self.status.stopped {
                    self.engine.run(&["start"])?;
                }
                self.engine.run(&arguments)?;
                // The apply response confirms the new assignment. Do not
                // wait for additional status/display queries or disk writes
                // before notifying the UI. Older daemons omit playing IDs.
                self.status.stopped = false;
                self.status.playing.retain(|(display, _)| !displays.contains(display));
                self.status.playing.extend(displays.into_iter().map(|d| (d, id.to_owned())));
                let changed = self.app_settings.engine_wallpaper != id;
                self.app_settings.engine_wallpaper = id.to_owned();
                if let Err(error) = self.activate_color(key) { (self.emit)(Event::Error(error)); }
                self.publish_state();
                self.publish_library();
                if changed {
                    settings::save_app(&self.app_settings)?;
                }
                self.pending_frame = self
                    .app_settings
                    .frame_as_picture
                    .then(|| (Instant::now() + FRAME_CAPTURE_DELAY, id.to_owned()));
            }
            _ => return Err(String::from("Invalid wallpaper.")),
        }
        if self.app_settings.recent_keys.first().is_none_or(|recent| recent != key) {
            self.app_settings.recent_keys.retain(|recent| recent != key);
            self.app_settings.recent_keys.insert(0, key.to_owned());
            self.app_settings.recent_keys.truncate(32);
            if let Err(error) = settings::save_app(&self.app_settings) {
                (self.emit)(Event::Error(error));
            }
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
                let (mut items, current, fit) = paper::project_library(&response);
                // The picture made from an animated frame is an implementation
                // detail of the animated wallpaper, not a library entry.
                let frame = &self.app_settings.frame_picture_id;
                items.retain(|item| {
                    item["id"].as_str() != Some(frame.as_str())
                        && !item["name"].as_str().is_some_and(is_frame_picture_name)
                });
                self.paper_items = items;
                self.paper_current = current;
                self.fit = self.app_settings.picture_fit.clone().unwrap_or(fit);
                self.paper_error.clear();
            }
            Err(error) => self.paper_error = error,
        }
    }

    fn refresh_engine(&mut self, library: bool) {
        self.engine_present = engine::provider_present();
        if !self.engine_present {
            self.engine_running = false;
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
        // Waywallen 0.6 reports neither: what this app applied is playing.
        let applied = &self.app_settings.engine_wallpaper;
        if self.status.playing.is_empty() && !self.status.stopped && !applied.is_empty() {
            self.status.playing = self.displays.iter().map(|d| (d["id"].as_str().unwrap_or_default().to_owned(), applied.clone())).collect();
            if self.status.playing.is_empty() {
                self.status.playing.push((String::new(), applied.clone()));
            }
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
            "recentKeys": self.app_settings.recent_keys,
        });
        (self.emit)(Event::State(state.to_string()));
    }

    fn activate_color(&mut self, key: &str) -> Result<(), String> {
        let color = self.app_settings.wallpaper_colors.get(key).copied().unwrap_or_default();
        // Always clear a previous persisted non-neutral adjustment, including
        // after an app restart; never call old compositors for neutral-only use.
        if color != self.applied_color || color != self.app_settings.active_color {
            engine::set_wallpaper_color(color)?;
            self.applied_color = color;
        }
        if self.app_settings.active_color != color {
            self.app_settings.active_color = color;
            settings::save_app(&self.app_settings)?;
        }
        Ok(())
    }

    fn edit_color(&mut self, key: &str, input: &str, persist: bool) -> Result<(), String> {
        if self.find_item(key).is_none() { return Err("Wallpaper is no longer in the library.".into()); }
        let color = serde_json::from_str::<settings::WallpaperColor>(input)
            .ok().filter(|value| value.valid()).ok_or_else(|| String::from("Invalid wallpaper color adjustment."))?;
        let active = self.current_keys().iter().any(|active| active == key);
        if active && color != self.applied_color {
            engine::set_wallpaper_color(color)?;
            self.applied_color = color;
        }
        if persist {
            let mut next = self.app_settings.clone();
            if active { next.active_color = color; }
            if color == settings::WallpaperColor::default() { next.wallpaper_colors.remove(key); }
            else { next.wallpaper_colors.insert(key.to_owned(), color); }
            settings::save_app(&next)?;
            self.app_settings = next;
            self.publish_settings();
        }
        Ok(())
    }

    fn publish_settings(&self) {
        let mut value = if engine::provider_present() { settings::describe_engine() } else { json!({}) };
        value["frameAsPicture"] = json!(self.app_settings.frame_as_picture);
        value["wallpaperColors"] = json!(self.app_settings.wallpaper_colors);
        (self.emit)(Event::Settings(value.to_string()));
    }

    /// Saves `{"changes": {field id: value}, "frameAsPicture": bool}`.
    /// A running engine takes the changes live through its control
    /// protocol, as in Waywallen's own UI; a stopped one only has its file.
    fn save_settings(&mut self, json: &str) -> Result<Option<String>, String> {
        let input: Value = serde_json::from_str(json).map_err(|_| String::from("Invalid settings."))?;
        if let Some(frame_as_picture) = input["frameAsPicture"].as_bool()
            && frame_as_picture != self.app_settings.frame_as_picture
        {
            self.app_settings.frame_as_picture = frame_as_picture;
            settings::save_app(&self.app_settings)?;
            if !frame_as_picture {
                self.pending_frame = None;
            } else if self.engine_playing() && !self.app_settings.engine_wallpaper.is_empty() {
                self.pending_frame = Some((Instant::now() + FRAME_CAPTURE_DELAY, self.app_settings.engine_wallpaper.clone()));
            }
        }
        let requested = input["changes"].as_object();
        if requested.is_some_and(|changes| !changes.is_empty()) && !engine::provider_present() {
            return Err("The animated wallpaper provider is not installed.".into());
        }
        let changes = requested.map(settings::expand_engine_changes).unwrap_or_default();
        if !changes.is_empty() {
            settings::check_engine_changes(&changes)?;
            if self.engine_running {
                let mut connection = crate::control::Connection::open()?;
                let mut live = connection.settings()?;
                settings::apply_engine_changes_live(&mut live, &changes)?;
                connection.set_settings(live)?;
                drop(connection);
                // Renderers take some settings only when they start (the
                // scene renderer can raise its frame rate live but not lower
                // it), so playing ones are restarted, which takes a moment.
                if settings::changes_need_renderer_restart(&changes) && !self.status.stopped {
                    self.engine.run(&["stop"])?;
                    self.engine.run(&["start"])?;
                }
            }
            // The daemon persists what it was sent; writing the same values
            // keeps the page in step even before it does, and is the only
            // store while it is stopped.
            settings::save_engine_changes(&changes)?;
        }
        self.publish_settings();
        Ok(None)
    }

    /// Makes the playing animated wallpaper's current frame the static
    /// desktop picture, replacing the one made for the previous wallpaper.
    fn frame_as_picture(&mut self, engine_id: &str) -> Result<(), String> {
        // Quick switches leave older captures queued: only the wallpaper
        // still playing is captured.
        self.refresh_engine(false);
        if !self.engine_running || self.status.stopped || self.app_settings.engine_wallpaper != engine_id {
            return Ok(());
        }
        let directory = std::env::var_os("XDG_CACHE_HOME")
            .map(std::path::PathBuf::from)
            .filter(|path| path.is_absolute())
            .unwrap_or_else(|| std::path::PathBuf::from(std::env::var_os("HOME").unwrap_or_default()).join(".cache"))
            .join("astrea/wallpapers");
        std::fs::create_dir_all(&directory).map_err(|_| String::from("Could not prepare the frame capture."))?;
        let path = directory.join(format!("{FRAME_PICTURE_NAME}.png"));
        engine::capture_frame(&path)?;
        // Paper names a picture by the SHA-256 of its bytes, so the ID is
        // known before the import instead of being read back afterwards.
        let bytes = std::fs::read(&path).map_err(|_| String::from("Could not read the captured frame."))?;
        let digest = <sha2::Sha256 as sha2::Digest>::digest(&bytes);
        let id = format!("astrea://wallpaper/user/{}", digest.iter().map(|b| format!("{b:02x}")).collect::<String>());
        let result = self.paper.request(
            "set",
            json!({"source": path.to_string_lossy(), "fit": "cover", "kind": "image", "scope": "global"}),
        );
        let _ = std::fs::remove_file(&path);
        result?;
        let previous = std::mem::replace(&mut self.app_settings.frame_picture_id, id.clone());
        if previous != id && !previous.is_empty() {
            self.app_settings.wallpaper_colors.remove(&format!("paper:{previous}"));
        }
        let color = self.app_settings.wallpaper_colors.get(&format!("engine:{engine_id}")).copied().unwrap_or_default();
        let frame_key = format!("paper:{id}");
        if color == settings::WallpaperColor::default() {
            self.app_settings.wallpaper_colors.remove(&frame_key);
        } else {
            self.app_settings.wallpaper_colors.insert(frame_key, color);
        }
        settings::save_app(&self.app_settings)?;
        self.publish_settings();
        // Every other frame picture is stale, including any left by an
        // interrupted earlier capture.
        if let Ok(response) = self.paper.list() {
            let (items, _, _) = paper::project_library(&response);
            for item in items {
                let Some(other) = item["id"].as_str() else { continue };
                let frame = item["name"].as_str().is_some_and(is_frame_picture_name);
                if frame && other != id && paper::is_managed_user_id(other) {
                    let _ = self.paper.remove(other);
                }
            }
        }
        self.refresh_paper();
        self.publish_library();
        self.publish_state();
        Ok(())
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
