//! Engine settings that live in Waywallen's own `config.toml` (frame rate,
//! audio and the auto-pause behaviour), plus this app's preferences.
//!
//! The daemon keeps its configuration in memory and saves it itself, so
//! the file is only edited while the daemon is stopped; the worker stops
//! and restarts it around a save. Edits keep the rest of the file intact.

use serde_json::{Value, json};
use std::path::PathBuf;
use toml_edit::{DocumentMut, Item, value};

/// Frame-rate choices offered by the app (the renderers accept 1-240).
pub const FRAME_RATES: &[i64] = &[15, 24, 30, 60, 75, 120, 144, 165, 240];
/// Window situations the daemon reacts to, in display order.
pub const BEHAVIOR_KEYS: &[&str] = &["fullscreen", "maximized", "focused", "on_battery"];
/// What the daemon does in one of those situations.
pub const ACTIONS: &[&str] = &["none", "pause", "stop"];
/// Renderer plugins whose `fps` setting follows the chosen frame rate.
const RENDERERS: &[&str] =
    &["wescene-renderer", "weweb-renderer", "waywallen-video", "waywallen-image", "waywallen-gltf"];

fn config_home() -> PathBuf {
    std::env::var_os("XDG_CONFIG_HOME")
        .map(PathBuf::from)
        .filter(|path| path.is_absolute())
        .unwrap_or_else(|| PathBuf::from(std::env::var_os("HOME").unwrap_or_default()).join(".config"))
}

fn engine_config_path() -> PathBuf {
    std::env::var_os("ASTREA_WAYWALLEN_CONFIG")
        .map(PathBuf::from)
        .unwrap_or_else(|| config_home().join("waywallen/config.toml"))
}

#[derive(Clone, Debug, PartialEq)]
pub struct EngineSettings {
    pub fps: i64,
    pub audio: bool,
    pub volume: i64,
    /// (situation, action) for every key of `BEHAVIOR_KEYS`.
    pub behavior: Vec<(String, String)>,
}

impl Default for EngineSettings {
    fn default() -> Self {
        Self {
            fps: 30,
            audio: true,
            volume: 100,
            behavior: BEHAVIOR_KEYS
                .iter()
                .map(|key| {
                    let action = if matches!(*key, "fullscreen" | "maximized") { "stop" } else { "none" };
                    (key.to_string(), action.to_string())
                })
                .collect(),
        }
    }
}

fn integer(item: Option<&Item>) -> Option<i64> {
    let item = item?;
    item.as_integer().or_else(|| item.as_str().and_then(|text| text.trim().parse().ok()))
}

fn boolean(item: Option<&Item>) -> Option<bool> {
    let item = item?;
    item.as_bool().or_else(|| item.as_str().and_then(|text| text.trim().parse().ok()))
}

impl EngineSettings {
    pub fn parse(text: &str) -> Self {
        let mut settings = Self::default();
        let Ok(document) = text.parse::<DocumentMut>() else {
            return settings;
        };
        let plugin = document.get("plugin");
        if let Some(fps) = RENDERERS
            .iter()
            .find_map(|name| integer(plugin.and_then(|p| p.get(name)).and_then(|t| t.get("fps"))))
        {
            settings.fps = fps.clamp(1, 240);
        }
        let global = document.get("global");
        let renderer = global.and_then(|g| g.get("renderer"));
        settings.audio = boolean(renderer.and_then(|r| r.get("enable_audio"))).unwrap_or(true);
        settings.volume = integer(renderer.and_then(|r| r.get("volume"))).unwrap_or(100).clamp(0, 100);
        let replay = global.and_then(|g| g.get("auto_replay"));
        for (key, action) in &mut settings.behavior {
            if let Some(found) = replay.and_then(|r| r.get(key.as_str())).and_then(Item::as_str)
                && ACTIONS.contains(&found)
            {
                *action = found.to_owned();
            }
        }
        settings
    }

    /// The file with these settings written in, everything else untouched.
    pub fn apply_to(&self, text: &str) -> Result<String, String> {
        let mut document = text
            .parse::<DocumentMut>()
            .map_err(|_| String::from("The engine configuration file is not valid TOML."))?;
        let table = |document: &mut DocumentMut, path: &[&str]| -> Result<(), String> {
            let mut current = document.as_table_mut();
            for part in path {
                current = current
                    .entry(part)
                    .or_insert(toml_edit::table())
                    .as_table_mut()
                    .ok_or_else(|| String::from("The engine configuration has an unexpected layout."))?;
            }
            Ok(())
        };
        table(&mut document, &["global", "renderer"])?;
        table(&mut document, &["global", "auto_replay"])?;
        {
            let renderer = &mut document["global"]["renderer"];
            renderer["enable_audio"] = value(self.audio);
            renderer["volume"] = value(self.volume.clamp(0, 100));
        }
        for (key, action) in &self.behavior {
            if ACTIONS.contains(&action.as_str()) {
                document["global"]["auto_replay"][key.as_str()] = value(action.as_str());
            }
        }
        // Renderer settings are stored as strings by the daemon.
        let fps = self.fps.clamp(1, 240).to_string();
        for name in RENDERERS {
            table(&mut document, &["plugin", name])?;
            document["plugin"][name]["fps"] = value(fps.as_str());
        }
        Ok(document.to_string())
    }

    pub fn to_json(&self) -> Value {
        json!({
            "fps": self.fps,
            "audio": self.audio,
            "volume": self.volume,
            "behavior": self.behavior.iter().map(|(k, a)| (k.clone(), json!(a))).collect::<serde_json::Map<_, _>>(),
        })
    }

    pub fn from_json(input: &Value) -> Result<Self, String> {
        let mut settings = Self::default();
        let fps = input["fps"].as_i64().ok_or_else(|| String::from("Invalid frame rate."))?;
        if !(1..=240).contains(&fps) {
            return Err(String::from("Invalid frame rate."));
        }
        settings.fps = fps;
        settings.audio = input["audio"].as_bool().unwrap_or(true);
        settings.volume = input["volume"].as_i64().unwrap_or(100).clamp(0, 100);
        for (key, action) in &mut settings.behavior {
            if let Some(found) = input["behavior"][key.as_str()].as_str() {
                if !ACTIONS.contains(&found) {
                    return Err(String::from("Invalid behaviour."));
                }
                *action = found.to_owned();
            }
        }
        Ok(settings)
    }
}

pub fn load_engine() -> EngineSettings {
    std::fs::read_to_string(engine_config_path()).map(|text| EngineSettings::parse(&text)).unwrap_or_default()
}

/// Writes the settings atomically. The daemon must not be running.
pub fn save_engine(settings: &EngineSettings) -> Result<(), String> {
    let path = engine_config_path();
    let current = std::fs::read_to_string(&path).unwrap_or_default();
    let updated = settings.apply_to(&current)?;
    if updated == current {
        return Ok(());
    }
    write_atomic(&path, updated.as_bytes())
}

fn write_atomic(path: &std::path::Path, bytes: &[u8]) -> Result<(), String> {
    let failure = || String::from("Could not save the settings.");
    if let Some(parent) = path.parent() {
        std::fs::create_dir_all(parent).map_err(|_| failure())?;
    }
    let temporary = path.with_extension("tmp-astrea");
    std::fs::write(&temporary, bytes).map_err(|_| failure())?;
    std::fs::rename(&temporary, path).map_err(|_| {
        let _ = std::fs::remove_file(&temporary);
        failure()
    })
}

/// Preferences of this app, next to the groups file.
#[derive(Clone, Debug, PartialEq)]
pub struct AppSettings {
    /// After an animated wallpaper is applied, its rendered frame becomes
    /// the static desktop picture (as Wallpaper Engine does on Windows), so
    /// the lock screen, overview and a stopped engine all match it.
    pub frame_as_picture: bool,
    /// The Paper picture made from the last frame, removed when replaced.
    pub frame_picture_id: String,
}

impl Default for AppSettings {
    fn default() -> Self {
        Self { frame_as_picture: true, frame_picture_id: String::new() }
    }
}

fn app_settings_path() -> PathBuf {
    crate::groups::default_path().with_file_name("settings.json")
}

pub fn load_app() -> AppSettings {
    let Ok(text) = std::fs::read_to_string(app_settings_path()) else {
        return AppSettings::default();
    };
    let value: Value = serde_json::from_str(&text).unwrap_or_default();
    AppSettings {
        frame_as_picture: value["frameAsPicture"].as_bool().unwrap_or(true),
        frame_picture_id: value["framePictureId"].as_str().unwrap_or_default().to_owned(),
    }
}

pub fn save_app(settings: &AppSettings) -> Result<(), String> {
    let value = json!({
        "frameAsPicture": settings.frame_as_picture,
        "framePictureId": settings.frame_picture_id,
    });
    write_atomic(&app_settings_path(), value.to_string().as_bytes())
}

#[cfg(test)]
mod tests {
    use super::*;

    const SAMPLE: &str = r#"[global]
last_wallpaper = "31"
rotation_secs = 0

[global.renderer]
enable_audio = true
volume = 100
audio_output = ""

[global.auto_replay]
any_window = "none"
focused = "none"
maximized = "stop"
fullscreen = "stop"
on_battery = "none"
resume_delay_ms = 250

[plugin.wescene-renderer]
render_node = ""
fps = "30"

[plugin.waywallen-video]
fps = "30"
hwdec = "auto"

[display.Typhon-native-1]
last_wallpaper = "31"
"#;

    #[test]
    fn reads_engine_settings() {
        let settings = EngineSettings::parse(SAMPLE);
        assert_eq!(settings.fps, 30);
        assert!(settings.audio);
        assert_eq!(settings.volume, 100);
        assert!(settings.behavior.contains(&("maximized".into(), "stop".into())));
        assert!(settings.behavior.contains(&("focused".into(), "none".into())));
    }

    #[test]
    fn writes_only_the_managed_keys() {
        let mut settings = EngineSettings::parse(SAMPLE);
        settings.fps = 60;
        settings.audio = false;
        settings.volume = 40;
        settings.behavior.iter_mut().find(|(k, _)| k == "maximized").unwrap().1 = "pause".into();
        let written = settings.apply_to(SAMPLE).unwrap();
        assert!(written.contains("[display.Typhon-native-1]\nlast_wallpaper = \"31\""));
        assert!(written.contains("resume_delay_ms = 250"));
        assert!(written.contains("hwdec = \"auto\""));
        assert!(written.contains("render_node = \"\"\nfps = \"60\""));
        assert!(written.contains("[plugin.weweb-renderer]"));
        assert_eq!(EngineSettings::parse(&written), settings);
    }

    #[test]
    fn rejects_out_of_range_input() {
        assert!(EngineSettings::from_json(&json!({"fps": 0})).is_err());
        assert!(EngineSettings::from_json(&json!({"fps": 60, "behavior": {"focused": "explode"}})).is_err());
        let parsed = EngineSettings::from_json(&json!({"fps": 60, "volume": 400, "behavior": {"focused": "pause"}}))
            .unwrap();
        assert_eq!(parsed.volume, 100);
        assert!(parsed.behavior.contains(&("focused".into(), "pause".into())));
    }
}
