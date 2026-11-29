//! The QML-facing QObject. It forwards commands to the worker and projects
//! the worker's JSON snapshots as properties; QML owns presentation only.

use crate::worker::{Command, Event, Worker, new_group_id};
use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::QString;
use std::pin::Pin;

#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    extern "RustQt" {
        #[qobject]
        #[qml_element]
        #[qml_singleton]
        #[qproperty(QString, library_json, cxx_name = "libraryJson", READ, NOTIFY = library_changed)]
        #[qproperty(QString, state_json, cxx_name = "stateJson", READ, NOTIFY = state_changed)]
        #[qproperty(QString, preview_json, cxx_name = "previewJson", READ, NOTIFY = preview_changed)]
        #[qproperty(QString, groups_json, cxx_name = "groupsJson", READ, NOTIFY = groups_changed)]
        #[qproperty(QString, properties_json, cxx_name = "propertiesJson", READ, NOTIFY = properties_changed)]
        #[qproperty(QString, settings_json, cxx_name = "settingsJson", READ, NOTIFY = settings_changed)]
        #[qproperty(QString, last_error, cxx_name = "lastError", READ, NOTIFY = error_changed)]
        #[qproperty(QString, notice, READ, NOTIFY = notice_changed)]
        #[qproperty(bool, busy, READ, NOTIFY = busy_changed)]
        #[qproperty(bool, start_hidden, cxx_name = "startHidden", READ, CONSTANT)]
        type Wallpapers = super::WallpapersRust;
    }

    unsafe extern "RustQt" {
        #[qsignal]
        #[cxx_name = "libraryChanged"]
        fn library_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "stateChanged"]
        fn state_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "previewChanged"]
        fn preview_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "groupsChanged"]
        fn groups_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "propertiesChanged"]
        fn properties_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "settingsChanged"]
        fn settings_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "errorChanged"]
        fn error_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "noticeChanged"]
        fn notice_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "busyChanged"]
        fn busy_changed(self: Pin<&mut Wallpapers>);
        #[qsignal]
        #[cxx_name = "applyFinished"]
        fn apply_finished(self: Pin<&mut Wallpapers>, request: i32, success: bool);
        #[qsignal]
        #[cxx_name = "colorFinished"]
        fn color_finished(self: Pin<&mut Wallpapers>, key: QString, request: QString, success: bool);
        /// Another launch asked this instance to show its window.
        #[qsignal]
        #[cxx_name = "showRequested"]
        fn show_requested(self: Pin<&mut Wallpapers>);

        #[qinvokable]
        fn refresh(self: &Wallpapers);
        #[qinvokable]
        #[cxx_name = "setHomePreview"]
        fn set_home_preview(self: &Wallpapers, key: &QString, play: bool);
        /// Applies a library item by key ("paper:<id>" or "engine:<id>").
        #[qinvokable]
        fn apply(self: &Wallpapers, key: &QString, request: i32);
        /// Adds image files (JSON array of paths or file URLs) to Paper.
        #[qinvokable]
        #[cxx_name = "importFiles"]
        fn import_files(self: &Wallpapers, paths_json: &QString);
        #[qinvokable]
        #[cxx_name = "removeStatic"]
        fn remove_static(self: &Wallpapers, id: &QString);
        #[qinvokable]
        #[cxx_name = "setFit"]
        fn set_fit(self: &Wallpapers, fit: &QString);
        /// Engine target display; empty means every native display.
        #[qinvokable]
        #[cxx_name = "setDisplay"]
        fn set_display(self: &Wallpapers, id: &QString);
        /// pause, resume, mute, unmute, stop, start, next or previous.
        #[qinvokable]
        #[cxx_name = "engineAction"]
        fn engine_action(self: &Wallpapers, action: &QString);
        /// Saves engine settings and app preferences (JSON, as in settingsJson).
        #[qinvokable]
        #[cxx_name = "saveSettings"]
        fn save_settings(self: &Wallpapers, json: &QString);
        #[qinvokable]
        #[cxx_name = "setWallpaperColor"]
        fn set_wallpaper_color(self: &Wallpapers, key: &QString, json: &QString, persist: bool, request: &QString);
        #[qinvokable]
        #[cxx_name = "loadProperties"]
        fn load_properties(self: &Wallpapers, id: &QString);
        #[qinvokable]
        #[cxx_name = "setWallpaperProperty"]
        fn set_property(self: &Wallpapers, id: &QString, key: &QString, value: &QString);
        #[qinvokable]
        #[cxx_name = "resetWallpaperProperty"]
        fn reset_property(self: &Wallpapers, id: &QString, key: &QString);
        #[qinvokable]
        #[cxx_name = "resetWallpaperProperties"]
        fn reset_properties(self: &Wallpapers, id: &QString);
        /// Creates a group, optionally seeded with one item; returns its ID.
        #[qinvokable]
        #[cxx_name = "createGroup"]
        fn create_group(self: &Wallpapers, name: &QString, first_item: &QString) -> QString;
        #[qinvokable]
        #[cxx_name = "renameGroup"]
        fn rename_group(self: &Wallpapers, id: &QString, name: &QString);
        #[qinvokable]
        #[cxx_name = "deleteGroup"]
        fn delete_group(self: &Wallpapers, id: &QString);
        #[qinvokable]
        #[cxx_name = "addToGroup"]
        fn add_to_group(self: &Wallpapers, group: &QString, key: &QString);
        #[qinvokable]
        #[cxx_name = "removeFromGroup"]
        fn remove_from_group(self: &Wallpapers, group: &QString, key: &QString);
        #[qinvokable]
        #[cxx_name = "moveInGroup"]
        fn move_in_group(self: &Wallpapers, group: &QString, from: i32, to: i32);
        #[qinvokable]
        #[cxx_name = "setGroupInterval"]
        fn set_group_interval(self: &Wallpapers, group: &QString, minutes: i32);
        #[qinvokable]
        #[cxx_name = "setGroupShuffle"]
        fn set_group_shuffle(self: &Wallpapers, group: &QString, shuffle: bool);
        #[qinvokable]
        #[cxx_name = "startGroup"]
        fn start_group(self: &Wallpapers, group: &QString);
        #[qinvokable]
        #[cxx_name = "stopRotation"]
        fn stop_rotation(self: &Wallpapers);
        /// Moves the playing group by +1 (next) or -1 (previous).
        #[qinvokable]
        #[cxx_name = "stepRotation"]
        fn step_rotation(self: &Wallpapers, step: i32);
        #[qinvokable]
        #[cxx_name = "clearMessages"]
        fn clear_messages(self: Pin<&mut Wallpapers>);
    }

    impl cxx_qt::Threading for Wallpapers {}
    impl cxx_qt::Initialize for Wallpapers {}
}

pub struct WallpapersRust {
    library_json: QString,
    state_json: QString,
    preview_json: QString,
    groups_json: QString,
    properties_json: QString,
    settings_json: QString,
    last_error: QString,
    notice: QString,
    busy: bool,
    start_hidden: bool,
    worker: Option<Worker>,
}

impl Default for WallpapersRust {
    fn default() -> Self {
        Self {
            library_json: QString::from(r#"{"pictures":[],"animated":[]}"#),
            state_json: QString::from("{}"),
            preview_json: QString::from("{}"),
            groups_json: QString::from(r#"{"groups":[]}"#),
            properties_json: QString::from(r#"{"items":[]}"#),
            settings_json: QString::from("{}"),
            last_error: QString::default(),
            notice: QString::default(),
            busy: false,
            start_hidden: crate::START_HIDDEN.get().copied().unwrap_or(false),
            worker: None,
        }
    }
}

fn text(value: &QString) -> String {
    String::from(value)
}

impl qobject::Wallpapers {
    fn send(&self, command: Command) {
        if let Some(worker) = &self.rust().worker {
            worker.send(command);
        }
    }

    fn set_home_preview(&self, key: &QString, play: bool) {
        self.send(Command::HomePreview { key: text(key), play });
    }
    fn refresh(&self) {
        self.send(Command::Refresh);
    }
    fn apply(&self, key: &QString, request: i32) {
        self.send(Command::Apply { key: text(key), request });
    }
    fn import_files(&self, paths_json: &QString) {
        let paths: Vec<String> = serde_json::from_str(&text(paths_json)).unwrap_or_default();
        if !paths.is_empty() {
            self.send(Command::Import(paths));
        }
    }
    fn remove_static(&self, id: &QString) {
        self.send(Command::RemoveStatic(text(id)));
    }
    fn set_fit(&self, fit: &QString) {
        self.send(Command::SetFit(text(fit)));
    }
    fn set_display(&self, id: &QString) {
        self.send(Command::SetDisplay(text(id)));
    }
    fn engine_action(&self, action: &QString) {
        self.send(Command::Engine(text(action)));
    }
    fn set_wallpaper_color(&self, key: &QString, json: &QString, persist: bool, request: &QString) {
        self.send(Command::Color { key: text(key), json: text(json), persist, request: text(request) });
    }
    fn save_settings(&self, json: &QString) {
        self.send(Command::SaveSettings(text(json)));
    }
    fn load_properties(&self, id: &QString) {
        self.send(Command::LoadProperties(text(id)));
    }
    fn set_property(&self, id: &QString, key: &QString, value: &QString) {
        self.send(Command::SetProperty { id: text(id), key: text(key), value: text(value) });
    }
    fn reset_property(&self, id: &QString, key: &QString) {
        self.send(Command::ResetProperty { id: text(id), key: text(key) });
    }
    fn reset_properties(&self, id: &QString) {
        self.send(Command::ResetProperties(text(id)));
    }
    fn create_group(&self, name: &QString, first_item: &QString) -> QString {
        let id = new_group_id();
        self.send(Command::CreateGroup { id: id.clone(), name: text(name), first_item: text(first_item) });
        QString::from(&id)
    }
    fn rename_group(&self, id: &QString, name: &QString) {
        self.send(Command::RenameGroup { id: text(id), name: text(name) });
    }
    fn delete_group(&self, id: &QString) {
        self.send(Command::DeleteGroup(text(id)));
    }
    fn add_to_group(&self, group: &QString, key: &QString) {
        self.send(Command::AddToGroup { group: text(group), key: text(key) });
    }
    fn remove_from_group(&self, group: &QString, key: &QString) {
        self.send(Command::RemoveFromGroup { group: text(group), key: text(key) });
    }
    fn move_in_group(&self, group: &QString, from: i32, to: i32) {
        if from >= 0 && to >= 0 {
            self.send(Command::MoveInGroup { group: text(group), from: from as usize, to: to as usize });
        }
    }
    fn set_group_interval(&self, group: &QString, minutes: i32) {
        if minutes >= 0 {
            self.send(Command::SetGroupInterval { group: text(group), minutes: minutes as u32 });
        }
    }
    fn set_group_shuffle(&self, group: &QString, shuffle: bool) {
        self.send(Command::SetGroupShuffle { group: text(group), shuffle });
    }
    fn start_group(&self, group: &QString) {
        self.send(Command::StartGroup(text(group)));
    }
    fn stop_rotation(&self) {
        self.send(Command::StopRotation);
    }
    fn step_rotation(&self, step: i32) {
        self.send(Command::Step(i64::from(step.signum())));
    }
    fn clear_messages(mut self: Pin<&mut Self>) {
        self.as_mut().set_text(Field::Error, String::new());
        self.as_mut().set_text(Field::Notice, String::new());
    }

    fn set_text(mut self: Pin<&mut Self>, field: Field, value: String) {
        let value = QString::from(&value);
        let mut rust = self.as_mut().rust_mut();
        let slot = match field {
            Field::Library => &mut rust.library_json,
            Field::State => &mut rust.state_json,
            Field::Preview => &mut rust.preview_json,
            Field::Groups => &mut rust.groups_json,
            Field::Properties => &mut rust.properties_json,
            Field::Settings => &mut rust.settings_json,
            Field::Error => &mut rust.last_error,
            Field::Notice => &mut rust.notice,
        };
        if *slot == value {
            return;
        }
        *slot = value;
        match field {
            Field::Library => self.library_changed(),
            Field::State => self.state_changed(),
            Field::Preview => self.preview_changed(),
            Field::Groups => self.groups_changed(),
            Field::Properties => self.properties_changed(),
            Field::Settings => self.settings_changed(),
            Field::Error => self.error_changed(),
            Field::Notice => self.notice_changed(),
        }
    }

    fn handle(mut self: Pin<&mut Self>, event: Event) {
        match event {
            Event::Library(json) => self.set_text(Field::Library, json),
            Event::State(json) => self.set_text(Field::State, json),
            Event::Preview(json) => self.set_text(Field::Preview, json),
            Event::Groups(json) => self.set_text(Field::Groups, json),
            Event::Properties(json) => self.set_text(Field::Properties, json),
            Event::Settings(json) => self.set_text(Field::Settings, json),
            Event::Error(message) => {
                self.as_mut().set_text(Field::Notice, String::new());
                self.set_text(Field::Error, message);
            }
            Event::Notice(message) => {
                self.as_mut().set_text(Field::Error, String::new());
                self.set_text(Field::Notice, message);
            }
            Event::Busy(busy) => {
                if self.rust().busy != busy {
                    self.as_mut().rust_mut().busy = busy;
                    self.busy_changed();
                }
            }
            Event::ApplyFinished { request, success } => self.apply_finished(request, success),
            Event::ColorFinished { key, request, success } => self.color_finished(QString::from(&key), QString::from(&request), success),
            Event::Show => self.show_requested(),
        }
    }
}

#[derive(Clone, Copy)]
enum Field {
    Library,
    State,
    Preview,
    Groups,
    Properties,
    Settings,
    Error,
    Notice,
}

impl cxx_qt::Initialize for qobject::Wallpapers {
    fn initialize(mut self: Pin<&mut Self>) {
        let qt_thread = self.qt_thread();
        let worker = Worker::spawn(move |event| {
            let _ = qt_thread.queue(move |object| object.handle(event));
        });
        if let Some(worker) = &worker {
            crate::instance::serve(worker.sender());
        } else {
            self.as_mut().set_text(Field::Error, String::from("The wallpaper worker could not start."));
        }
        self.as_mut().rust_mut().worker = worker;
    }
}
