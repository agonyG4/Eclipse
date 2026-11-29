//! Control client of the optional animated wallpaper engine (Waywallen,
//! which also renders Wallpaper Engine scene/video/web projects). It runs
//! the supported headless `waywallen-switch --json` CLI; no renderer is
//! linked and no shell is ever involved.

use serde_json::{Map, Value, json};
use std::io::Read;
use std::os::unix::fs::MetadataExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

const DEADLINE: Duration = Duration::from_millis(6500);
/// Error text of a request made while the daemon is down.
pub const NOT_RUNNING: &str = "The wallpaper engine is not running.";
const START_DEADLINE: Duration = Duration::from_secs(20);
const MAX_OUTPUT_BYTES: u64 = 8 * 1024 * 1024;
pub const NATIVE_DISPLAY_PREFIX: &str = "Typhon-native-";
const ANIMATED_TYPES: &[&str] = &["scene", "video", "web"];

fn data_home() -> PathBuf {
    std::env::var_os("XDG_DATA_HOME")
        .map(PathBuf::from)
        .filter(|path| path.is_absolute())
        .unwrap_or_else(|| PathBuf::from(std::env::var_os("HOME").unwrap_or_default()).join(".local/share"))
}

fn plugin_root() -> PathBuf {
    data_home().join("astrea/plugins/org.astrea.wallpaper-engine")
}

/// The provider plugin is installed, its daemon socket exists, or a client
/// was configured explicitly. Cheap: spawns nothing.
pub fn provider_present() -> bool {
    std::env::var_os("ASTREA_WAYWALLEN_SWITCH").is_some()
        || plugin_root().join("manifest.json").is_file()
        || crate::paper::runtime_dir().is_some_and(|dir| dir.join("waywallen/display.sock").exists())
}

fn is_executable(path: &Path) -> bool {
    path.metadata().is_ok_and(|meta| meta.is_file() && meta.mode() & 0o111 != 0)
}

/// A file of the per-user plugin installation: a real executable owned by
/// this user, never a symlink or a path taken from metadata.
fn owned_executable(path: PathBuf) -> Option<PathBuf> {
    let meta = std::fs::symlink_metadata(&path).ok()?;
    let uid = unsafe { libc::getuid() };
    (meta.is_file() && meta.mode() & 0o111 != 0 && meta.uid() == uid).then_some(path)
}

/// The plugin's lifecycle helper, which starts and stops its user service.
fn managed_control() -> Option<PathBuf> {
    owned_executable(plugin_root().join("bin/astrea-wallpaper-plugin"))
}

/// Runs the plugin's lifecycle helper and waits for it to finish.
fn run_helper(action: &str) -> Result<(), String> {
    let helper = managed_control().ok_or_else(|| {
        String::from("The animated wallpaper engine is not installed as an Astrea plugin.")
    })?;
    let mut child = Command::new(helper)
        .args(["--json", action])
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
        .map_err(|_| String::from("Could not start the animated wallpaper engine."))?;
    let started = Instant::now();
    loop {
        match child.try_wait() {
            Ok(Some(status)) if status.success() => return Ok(()),
            Ok(Some(_)) => return Err(format!("The animated wallpaper engine failed to {action}.")),
            Ok(None) if started.elapsed() < START_DEADLINE => std::thread::sleep(Duration::from_millis(50)),
            _ => {
                let _ = child.kill();
                let _ = child.wait();
                return Err(format!("The animated wallpaper engine took too long to {action}."));
            }
        }
    }
}

/// Stops the provider service (the daemon saves its state on exit). The
/// helper also turns off its session activation, so nothing of the plugin
/// runs again until an animated wallpaper is chosen.
pub fn stop_provider() -> Result<(), String> {
    run_helper("stop")
}

/// Stops the plugin service, or only playback for a daemon that this app
/// does not manage (started outside the Astrea plugin).
pub fn shut_down(client: &mut EngineClient) -> Result<(), String> {
    if managed_control().is_some() {
        stop_provider()
    } else {
        client.run(&["stop"]).map(|_| ())
    }
}

/// Starts the installed provider service and waits for the daemon to answer.
pub fn start_provider(client: &mut EngineClient, explicit_apply: bool) -> Result<(), String> {
    run_helper(if explicit_apply { "start-for-apply" } else { "start" })?;
    let started = Instant::now();
    while started.elapsed() < START_DEADLINE {
        if client.run(&["status"]).is_ok() {
            return Ok(());
        }
        std::thread::sleep(Duration::from_millis(250));
    }
    Err(String::from("The animated wallpaper engine started but does not answer."))
}

#[derive(Default)]
pub struct EngineClient {
    cached: Option<(PathBuf, PathBuf, PathBuf)>, // (/proc/N/exe, daemon target, client)
}

impl EngineClient {
    fn executable(&mut self) -> Option<PathBuf> {
        if let Some(configured) = std::env::var_os("ASTREA_WAYWALLEN_SWITCH") {
            let path = PathBuf::from(configured);
            return (path.is_absolute() && is_executable(&path)).then_some(path);
        }
        // An AppImage daemon mounts under a transient name: reuse the
        // discovered client only while that same daemon is still running.
        if let Some((proc_exe, target, client)) = &self.cached
            && std::fs::read_link(proc_exe).ok().as_ref() == Some(target)
            && is_executable(client)
        {
            return Some(client.clone());
        }
        self.cached = None;
        // The client shipped inside the installed provider works whether or
        // not its daemon runs, so a stopped engine still answers "stopped".
        if let Some(client) = owned_executable(plugin_root().join("native/usr/bin/waywallen-switch")) {
            return Some(client);
        }
        if let Some(path) = std::env::var_os("PATH") {
            for dir in std::env::split_paths(&path) {
                let candidate = dir.join("waywallen-switch");
                if is_executable(&candidate) {
                    return Some(candidate);
                }
            }
        }
        // Only the sibling of a same-UID running daemon, never arbitrary files.
        let uid = unsafe { libc::getuid() };
        for entry in std::fs::read_dir("/proc").ok()?.flatten() {
            let name = entry.file_name();
            if !name.to_string_lossy().bytes().all(|b| b.is_ascii_digit()) {
                continue;
            }
            if entry.metadata().map_or(true, |meta| meta.uid() != uid) {
                continue;
            }
            let proc_exe = entry.path().join("exe");
            let Ok(target) = std::fs::read_link(&proc_exe) else { continue };
            if target.file_name().is_none_or(|name| name != "waywallen") {
                continue;
            }
            let client = target.with_file_name("waywallen-switch");
            if is_executable(&client) {
                self.cached = Some((proc_exe, target, client.clone()));
                return Some(client);
            }
        }
        None
    }

    pub fn run(&mut self, arguments: &[&str]) -> Result<Map<String, Value>, String> {
        let program = self.executable().ok_or_else(|| {
            String::from(
                "The animated wallpaper engine is not running. Install or start the Astrea Wallpaper Engine plugin.",
            )
        })?;
        let mut command = Command::new(&program);
        command
            .args(["--json", "--timeout", "5"])
            .args(arguments)
            .stdin(Stdio::null())
            .stdout(Stdio::piped())
            .stderr(Stdio::null());
        // The AppImage client needs its bundled libraries.
        if program.starts_with("/tmp")
            && let Some(lib) = program.parent().and_then(Path::parent).map(|usr| usr.join("lib"))
            && lib.is_dir()
        {
            let previous = std::env::var("LD_LIBRARY_PATH").unwrap_or_default();
            let value = if previous.is_empty() {
                lib.display().to_string()
            } else {
                format!("{}:{previous}", lib.display())
            };
            command.env("LD_LIBRARY_PATH", value);
        }
        let mut child = command
            .spawn()
            .map_err(|_| String::from("Could not start the wallpaper engine client."))?;
        let mut stdout = child.stdout.take().expect("piped stdout");
        let reader = std::thread::spawn(move || {
            let mut output = Vec::new();
            let _ = (&mut stdout).take(MAX_OUTPUT_BYTES + 1).read_to_end(&mut output);
            output
        });
        let started = Instant::now();
        let status = loop {
            match child.try_wait() {
                Ok(Some(status)) => break Some(status),
                Ok(None) if started.elapsed() < DEADLINE => std::thread::sleep(Duration::from_millis(10)),
                _ => {
                    let _ = child.kill();
                    let _ = child.wait();
                    break None;
                }
            }
        };
        let output = reader.join().unwrap_or_default();
        let Some(status) = status else {
            return Err(String::from("The wallpaper engine did not answer in time."));
        };
        if output.len() as u64 > MAX_OUTPUT_BYTES {
            return Err(String::from("The wallpaper engine reply was too large."));
        }
        if !status.success() {
            return Err(match status.code() {
                Some(2) => String::from("The wallpaper engine rejected the command."),
                Some(3) => String::from(NOT_RUNNING),
                Some(4) => serde_json::from_slice::<Value>(&output).ok()
                    .and_then(|reply| ["message", "error"].iter().find_map(|key| reply[*key].as_str().filter(|text| !text.is_empty()).map(str::to_owned)))
                    .map(|message| message.chars().take(300).collect())
                    .unwrap_or_else(|| String::from("The wallpaper engine reported an error.")),
                Some(5) => String::from("The wallpaper engine did not answer in time."),
                code => format!("The wallpaper engine request failed ({}).", code.unwrap_or(-1)),
            });
        }
        match serde_json::from_slice::<Value>(&output) {
            Ok(Value::Object(object)) => Ok(object),
            _ if output.iter().all(u8::is_ascii_whitespace) => Ok(Map::new()),
            _ => Err(String::from("The wallpaper engine returned invalid data.")),
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Status {
    pub paused: bool,
    pub muted: bool,
    pub stopped: bool,
    /// Wallpaper IDs currently playing, by display ID.
    pub playing: Vec<(String, String)>,
}

fn string_of(value: &Value) -> Option<String> {
    match value {
        Value::String(text) if !text.is_empty() && text != "0" => Some(text.clone()),
        Value::Number(number) if number.as_u64() != Some(0) => Some(number.to_string()),
        _ => None,
    }
}

pub fn parse_status(response: &Map<String, Value>) -> Status {
    let playing = response
        .get("playback")
        .and_then(|playback| playback["displays"].as_array())
        .map(|displays| {
            displays
                .iter()
                .filter_map(|display| {
                    let wallpaper = string_of(&display["wallpaper_id"])?;
                    let id = string_of(&display["id"])
                        .or_else(|| string_of(&display["display_id"]))
                        .unwrap_or_default();
                    Some((id, wallpaper))
                })
                .collect()
        })
        .unwrap_or_default();
    Status {
        paused: response.get("paused").and_then(Value::as_bool).unwrap_or(false),
        muted: response.get("muted").and_then(Value::as_bool).unwrap_or(false),
        stopped: response.get("stopped").and_then(Value::as_bool).unwrap_or(false),
        playing,
    }
}

/// Selectable displays registered by Typhon's native wallpaper consumer.
pub fn parse_displays(response: &Map<String, Value>) -> Vec<Value> {
    response
        .get("displays")
        .and_then(Value::as_array)
        .map(|displays| {
            displays
                .iter()
                .filter(|display| {
                    display["selectable"].as_bool() == Some(true)
                        && display["name"].as_str().is_some_and(|name| name.starts_with(NATIVE_DISPLAY_PREFIX))
                })
                .filter_map(|display| {
                    let id = string_of(&display["id"])?;
                    let name = display["name"].as_str().unwrap_or_default();
                    let alias = display["alias"].as_str().filter(|alias| !alias.is_empty());
                    Some(json!({
                        "id": id,
                        "name": alias.unwrap_or(name),
                        "width": display["width"],
                        "height": display["height"],
                        "wallpaperId": string_of(&display["wallpaper_id"]).unwrap_or_default(),
                    }))
                })
                .collect()
        })
        .unwrap_or_default()
}

/// Native desktop-picture adjustment, independent of Waywallen.
pub(crate) fn set_wallpaper_color(color: crate::settings::WallpaperColor) -> Result<(), String> {
    let args = serde_json::to_string(&color).map_err(|e| e.to_string())?;
    let output = Command::new("astreactl").args(["--json", "wallframe", "color", &args])
        .stdin(Stdio::null()).stderr(Stdio::null()).output()
        .map_err(|_| String::from("Could not reach Typhon's wallpaper color controls."))?;
    if !output.status.success() { return Err(String::from("Wallpaper color adjustment requires the updated Typhon compositor.")); }
    Ok(())
}

/// Asks Typhon to write the animated wallpaper's current frame to `path`
/// as PNG and waits for the file. The frame comes from the compositor's
/// copy of the engine output, so windows and the shell are not in it.
pub(crate) fn live_preview(path: &Path, stop: bool) -> bool {
    let action = if stop { "preview-stop" } else { "preview" };
    let Ok(output) = Command::new("astreactl").args(["--json","wallframe",action])
        .arg(path).stdin(Stdio::null()).stderr(Stdio::null()).output() else { return false };
    output.status.success() && serde_json::from_slice::<Value>(&output.stdout).ok()
        .is_some_and(|value| value["active"] == true)
}

pub fn capture_frame(path: &Path) -> Result<(), String> {
    let failure = || String::from("Could not capture the animated wallpaper frame.");
    let _ = std::fs::remove_file(path);
    let output = Command::new("astreactl")
        .args(["--json", "wallframe", "snapshot"])
        .arg(path)
        .stdin(Stdio::null())
        .stderr(Stdio::null())
        .output()
        .map_err(|_| failure())?;
    let reply: Value = serde_json::from_slice(&output.stdout).unwrap_or_default();
    if !output.status.success() || reply["active"].as_bool() != Some(true) {
        return Err(failure());
    }
    let started = Instant::now();
    while started.elapsed() < Duration::from_secs(4) {
        if path.is_file() {
            return Ok(());
        }
        std::thread::sleep(Duration::from_millis(50));
    }
    Err(failure())
}

/// The animated library as the engine last indexed it, read straight from
/// its catalog (read-only), so it can be browsed while the engine is
/// stopped. IDs are the ones `wallpaper apply` takes.
pub fn offline_library() -> Result<Vec<Value>, String> {
    let path = std::env::var_os("ASTREA_WAYWALLEN_DB")
        .map(PathBuf::from)
        .unwrap_or_else(|| data_home().join("waywallen/waywallen-v2.db"));
    if !path.is_file() {
        return Ok(Vec::new());
    }
    read_catalog(&path).map_err(|_| String::from("Could not read the animated wallpaper library."))
}

fn read_catalog(path: &Path) -> rusqlite::Result<Vec<Value>> {
    use rusqlite::{Connection, OpenFlags};
    let connection = Connection::open_with_flags(
        path,
        OpenFlags::SQLITE_OPEN_READ_ONLY | OpenFlags::SQLITE_OPEN_NO_MUTEX,
    )?;
    connection.busy_timeout(Duration::from_millis(500))?;
    let mut statement = connection.prepare(
        "SELECT item.id, item.type, item.display_name, item.preview_path, item.description,
                item.external_id, item.web_url, item.width, item.height, library.path, item.path
         FROM item JOIN library ON library.id = item.library_id
         WHERE NOT item.hidden
           AND (item.type IN ('scene', 'video', 'web')
                OR (item.type = 'image' AND COALESCE(item.external_id, '') <> ''))
         ORDER BY item.display_name COLLATE NOCASE
         LIMIT 5000",
    )?;
    let rows = statement.query_map([], |row| {
        let root: String = row.get(9)?;
        let preview = row
            .get::<_, Option<String>>(3)?
            .filter(|relative| !relative.is_empty())
            .map(|relative| if relative.starts_with('/') { relative } else { format!("{root}/{relative}") });
        let resource: String = row.get(10)?;
        let resource = if resource.starts_with('/') { resource } else { format!("{root}/{resource}") };
        Ok(json!({
            "resource": resource,
            "id": row.get::<_, i64>(0)?,
            "type": row.get::<_, String>(1)?,
            "name": row.get::<_, String>(2)?,
            "preview": preview,
            "description": row.get::<_, Option<String>>(4)?,
            "external_id": row.get::<_, Option<String>>(5)?,
            "web_url": row.get::<_, Option<String>>(6)?,
            "width": row.get::<_, Option<i64>>(7)?,
            "height": row.get::<_, Option<i64>>(8)?,
        }))
    })?;
    let wallpapers: Vec<Value> = rows.filter_map(Result::ok).collect();
    let mut response = Map::new();
    response.insert(String::from("wallpapers"), Value::Array(wallpapers));
    Ok(project_library(&response))
}

/// Animated library entries (scene, video and web projects, plus Steam
/// Workshop images, which Paper does not know about).
pub fn project_library(response: &Map<String, Value>) -> Vec<Value> {
    response
        .get("wallpapers")
        .and_then(Value::as_array)
        .map(|entries| {
            entries
                .iter()
                .filter(|entry| entry["hidden"].as_bool() != Some(true))
                .filter_map(|entry| {
                    let id = string_of(&entry["id"])?;
                    let kind = entry["type"].as_str().unwrap_or_default();
                    let workshop = entry["external_id"].as_str().is_some_and(|id| !id.is_empty());
                    if !ANIMATED_TYPES.contains(&kind) && !(kind == "image" && workshop) {
                        return None;
                    }
                    let preview = entry["preview"].as_str().map(crate::paper::preview_url).unwrap_or_default();
                    Some(json!({
                        "key": format!("engine:{id}"),
                        "source": "engine",
                        "id": id,
                        "name": entry["name"].as_str().filter(|name| !name.trim().is_empty()).unwrap_or("Wallpaper"),
                        "preview": preview,
                        "animatedPreview": preview.to_lowercase().ends_with(".gif"),
                        "type": kind,
                        "resource": entry["resource"],
                        "description": entry["description"].as_str().unwrap_or_default(),
                        "tags": entry["tags"].clone(),
                        "workshopUrl": entry["web_url"].as_str().unwrap_or_default(),
                        "width": entry["width"],
                        "height": entry["height"],
                        "removable": false,
                    }))
                })
                .collect()
        })
        .unwrap_or_default()
}

fn strip_markup(text: &str) -> String {
    let mut result = String::new();
    let mut rest = text;
    // Drop <style>/<script> blocks entirely, then any remaining tag.
    loop {
        let lower = rest.to_ascii_lowercase();
        let block = ["<style", "<script"].iter().filter_map(|tag| lower.find(tag).map(|i| (i, *tag))).min();
        let Some((start, tag)) = block else { break };
        result.push_str(&rest[..start]);
        let close = format!("</{}>", &tag[1..]);
        rest = match lower[start..].find(&close) {
            Some(end) => &rest[start + end + close.len()..],
            None => "",
        };
    }
    result.push_str(rest);
    let mut plain = String::new();
    let mut in_tag = false;
    for c in result.chars() {
        match c {
            '<' => in_tag = true,
            '>' if in_tag => in_tag = false,
            _ if !in_tag => plain.push(c),
            _ => {}
        }
    }
    plain.lines().map(str::trim).filter(|line| !line.is_empty()).collect::<Vec<_>>().join(" ")
}

fn wire_value(value: &Value) -> String {
    value.as_str().map(str::to_owned).unwrap_or_else(|| value.to_string())
}

fn effective_equal(kind: &str, left: &Value, right: &Value) -> bool {
    fn boolean(v: &Value) -> Option<bool> {
        match wire_value(v).as_str() { "true" | "1" => Some(true), "false" | "0" => Some(false), _ => None }
    }
    fn scalar(v: &Value) -> Option<f64> {
        v.as_f64().or_else(|| v.as_str()?.parse().ok()).filter(|n| n.is_finite())
    }
    fn color(v: &Value) -> Option<Vec<f64>> {
        let mut parts: Vec<f64> = if let Some(values) = v.as_array() {
            values.iter().map(scalar).collect::<Option<_>>()?
        } else {
            v.as_str()?.split_whitespace().map(|p| p.parse().ok()).collect::<Option<_>>()?
        };
        if parts.len() == 3 { parts.push(1.0); }
        if parts.len() != 4 || !parts.iter().all(|n| n.is_finite()) { return None; }
        Some(parts)
    }
    if left == right { return true; }
    match kind {
        "bool" => boolean(left).zip(boolean(right)).is_some_and(|(a,b)| a == b),
        "slider" => scalar(left).zip(scalar(right)).is_some_and(|(a,b)| (a-b).abs() <= 1e-9 * a.abs().max(b.abs()).max(1.0)),
        "color" => color(left).zip(color(right)).is_some_and(|(a,b)| a.iter().zip(b).all(|(x,y)| (x-y).abs() <= 0.00005)),
        _ => wire_value(left) == wire_value(right),
    }
}

pub(crate) fn validate_property_edit(item: &Value, value: &str) -> bool {
    if item["supported"] != true || value.len() > 65536 || value.contains('\0') { return false; }
    match item["type"].as_str().unwrap_or("") {
        "bool" => matches!(value, "true" | "false"),
        "slider" => value.parse::<f64>().is_ok_and(|v| v.is_finite()
            && v >= item["min"].as_f64().unwrap_or(0.0)
            && v <= item["max"].as_f64().unwrap_or(1.0)),
        "combo" => item["options"].as_array().is_some_and(|options| options.iter().any(|o| wire_value(&o["value"]) == value)),
        "color" => {
            let values = value.split_whitespace().map(str::parse::<f64>).collect::<Result<Vec<_>, _>>();
            values.is_ok_and(|v| (3..=4).contains(&v.len()) && v.iter().all(|n| n.is_finite() && (0.0..=1.0).contains(n)))
        }
        "file" => value.is_empty() || Path::new(value).is_file(),
        "directory" => value.is_empty() || Path::new(value).is_dir(),
        "textinput" => true,
        _ => false,
    }
}

/// User-editable properties of a wallpaper, as a stable list for QML.
pub fn parse_properties(wallpaper_id: &str, response: &Map<String, Value>) -> Value {
    let schema: Map<String, Value> = response
        .get("schema_json")
        .and_then(Value::as_str)
        .and_then(|text| serde_json::from_str(text).ok())
        .unwrap_or_default();
    let overrides: Map<String, Value> = response
        .get("overrides_json")
        .and_then(Value::as_str)
        .and_then(|text| serde_json::from_str(text).ok())
        .unwrap_or_default();
    let mut items: Vec<(f64, String, Value)> = schema
        .iter()
        .filter_map(|(key, spec)| {
            if !spec.is_object() { return None; }
            let kind = spec["type"].as_str().filter(|v| !v.is_empty()).unwrap_or("text");
            let supported = matches!(kind, "bool" | "slider" | "color" | "textinput" | "file" | "directory")
                || (kind == "combo" && spec["options"].as_array().is_some_and(|v| !v.is_empty()));
            let mut text = strip_markup(spec["text"].as_str().unwrap_or(key));
            // Built-ins follow the app language; arbitrary author labels are preserved.
            if key == "waywallen.scheme_color" { text = "Color scheme".into(); }
            if key == "weather" && text == "Time" && spec["options"].as_array().is_some_and(|options|
                options.iter().any(|o| o["label"].as_str().is_some_and(|l| l.eq_ignore_ascii_case("night")))) {
                text = "Time of day".into();
            }
            if matches!(kind, "text" | "label") && text.is_empty() { return None; }
            let value = overrides.get(key).cloned().unwrap_or_else(|| spec["value"].clone());
            let value = match (kind, &value) {
                ("bool", Value::String(text)) => match text.as_str() {
                    "true" | "1" => Value::Bool(true),
                    "false" | "0" => Value::Bool(false),
                    _ => spec["value"].clone(),
                },
                ("bool", Value::Number(n)) => Value::Bool(n.as_i64() == Some(1)),
                ("slider", Value::String(text)) => text.parse::<f64>().ok().filter(|n| n.is_finite()).map_or(spec["value"].clone(), |n| json!(n)),
                ("combo", _) => spec["options"].as_array().and_then(|options| options.iter().find(|o| wire_value(&o["value"]) == wire_value(&value))).map_or(value, |o| o["value"].clone()),
                _ => value,
            };
            let order = if key.starts_with("waywallen.") { -100.0 + spec["order"].as_f64().unwrap_or(0.0) } else { spec["order"].as_f64().or_else(|| spec["index"].as_f64()).unwrap_or(f64::MAX) };
            let value = if kind == "color" {
                value.as_array().and_then(|parts| parts.iter().map(|p| p.as_f64().map(|n| n.to_string())).collect::<Option<Vec<_>>>())
                    .map(|parts| json!(parts.join(" "))).unwrap_or(value)
            } else { value };
            let min = spec["min"].as_f64().unwrap_or(0.0);
            let max = spec["max"].as_f64().unwrap_or(1.0).max(min);
            let precision = if spec["fraction"].as_bool() == Some(false) { 0 }
                else { spec["precision"].as_u64().unwrap_or_else(|| {
                    let step = spec["step"].as_f64().unwrap_or(0.0);
                    if step > 0.0 { format!("{step:.10}").trim_end_matches('0').trim_end_matches('.').split_once('.').map_or(0, |(_, d)| d.len() as u64) }
                    else if max <= 10.0 || spec["fraction"].as_bool() == Some(true) { 3 } else { 0 }
                }).min(15) };
            let step = spec["step"].as_f64().filter(|v| *v > 0.0).unwrap_or(if precision == 0 { 1.0 } else { 0.0 });
            Some((
                order,
                key.clone(),
                json!({
                    "key": key,
                    "wallpaperId": wallpaper_id,
                    "text": if text.is_empty() { key.clone() } else { text },
                    "type": kind,
                    "value": value,
                    "default": spec["value"],
                    "overridden": supported && overrides.contains_key(key),
                    "modified": supported && overrides.contains_key(key) && !effective_equal(kind, &value, &spec["value"]),
                    "supported": supported,
                    "condition": spec["condition"],
                    "min": min,
                    "max": max,
                    "step": step,
                    "precision": precision,
                    "suffix": spec["suffix"],
                    "options": spec["options"],
                    "fileType": spec["fileType"],
                }),
            ))
        })
        .collect();
    items.sort_by(|a, b| a.0.total_cmp(&b.0).then_with(|| a.1.cmp(&b.1)));
    json!({
        "wallpaperId": wallpaper_id,
        "items": items.into_iter().map(|(_, _, item)| item).collect::<Vec<_>>(),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn filters_native_displays() {
        let response = json!({"displays": [
            {"id": "13", "name": "Typhon-native-1", "selectable": true, "alias": ""},
            {"id": "2", "name": "DP-1", "selectable": true},
            {"id": "3", "name": "Typhon-native-2", "selectable": false}
        ]});
        let displays = parse_displays(response.as_object().unwrap());
        assert_eq!(displays.len(), 1);
        assert_eq!(displays[0]["id"], "13");
    }

    #[test]
    fn keeps_animated_and_workshop_images_only() {
        let response = json!({"wallpapers": [
            {"id": "1", "type": "image", "name": "Air", "external_id": ""},
            {"id": "2", "type": "image", "name": "Workshop", "external_id": "99"},
            {"id": "3", "type": "scene", "name": "Arsenal", "preview": "/p/preview.jpg"},
            {"id": "4", "type": "video", "name": "Stars", "preview": "/p/preview.gif"},
            {"id": "5", "type": "web", "hidden": true}
        ]});
        let items = project_library(response.as_object().unwrap());
        let ids: Vec<_> = items.iter().map(|item| item["id"].as_str().unwrap()).collect();
        assert_eq!(ids, ["2", "3", "4"]);
        assert_eq!(items[2]["animatedPreview"], true);
        assert_eq!(items[1]["key"], "engine:3");
    }

    #[test]
    fn status_reads_playing_wallpapers() {
        let response = json!({"paused": true, "stopped": false,
            "playback": {"displays": [{"id": "13", "wallpaper_id": "32"}, {"id": "14", "wallpaper_id": "0"}]}});
        let status = parse_status(response.as_object().unwrap());
        assert!(status.paused);
        assert_eq!(status.playing, vec![(String::from("13"), String::from("32"))]);
    }

    #[test]
    fn properties_merge_overrides_and_strip_markup() {
        let schema = json!({
            "waywallen.playback_speed": {"type": "slider", "text": "Playback speed", "value": 100, "min": 10, "max": 400},
            "scheme": {"type": "color", "text": "<style>\n img {}\n</style>\nColor scheme", "value": "0.2 0.1 0.1"},
            "audio": {"type": "bool", "text": "Enable audio", "value": true}
        });
        let response = json!({
            "schema_json": schema.to_string(),
            "overrides_json": json!({"audio": "false", "waywallen.playback_speed": "50"}).to_string(),
        });
        let parsed = parse_properties("10", response.as_object().unwrap());
        let items = parsed["items"].as_array().unwrap();
        let find = |key: &str| items.iter().find(|item| item["key"] == key).unwrap();
        assert_eq!(find("scheme")["text"], "Color scheme");
        assert_eq!(find("audio")["value"], false);
        assert_eq!(find("audio")["overridden"], true);
        assert_eq!(find("waywallen.playback_speed")["value"], 50.0);
    }

    #[test]
    fn reset_only_when_effective_value_differs_from_default() {
        assert!(effective_equal("slider", &json!("100"), &json!(100)));
        assert!(effective_equal("bool", &json!("1"), &json!(true)));
        assert!(effective_equal("color", &json!("1.0000 0.5 0.0 1"), &json!([1.0, 0.5, 0.0])));
        assert!(!effective_equal("slider", &json!("110"), &json!(100)));
        assert!(!effective_equal("combo", &json!("1"), &json!("0")));
        let schema = json!({"speed":{"type":"slider","value":100,"min":10,"max":400},
            "parallax":{"type":"bool","value":true}});
        let response = json!({"schema_json":schema.to_string(),"overrides_json":json!({"speed":"100","parallax":"false"}).to_string()});
        let model = parse_properties("56", response.as_object().unwrap());
        let items = model["items"].as_array().unwrap();
        let speed = items.iter().find(|item| item["key"] == "speed").unwrap();
        let parallax = items.iter().find(|item| item["key"] == "parallax").unwrap();
        assert_eq!(speed["overridden"], true);
        assert_eq!(speed["modified"], false);
        assert_eq!(parallax["modified"], true);
    }

    #[test]
    fn night_combo_groups_precision_and_readonly_controls() {
        let schema = json!({
            "night": {"type":"group","text":"Night","order":100},
            "weather": {"type":"combo","text":"Time","order":100.01,"value":"0","options":[{"label":"SunSet","value":"0"},{"label":"Night","value":"1"}]},
            "brightness":{"type":"slider","value":0.5,"min":0,"max":1,"precision":4,"step":0.001,"order":100.02,"condition":"weather.value == 1"},
            "description":{"type":"text","text":"Information","value":false,"order":101},
            "shortcut":{"type":"usershortcut","value":"","order":102},
            "file":{"type":"file","value":"","fileType":"image","order":103}
        });
        let response = json!({"schema_json":schema.to_string(),"overrides_json":json!({"weather":"1"}).to_string()});
        let parsed = parse_properties("56", response.as_object().unwrap());
        let items = parsed["items"].as_array().unwrap();
        let find = |key: &str| items.iter().find(|item| item["key"] == key).unwrap();
        assert_eq!(items[0]["key"], "night");
        assert_eq!(items[1]["key"], "weather");
        assert_eq!(find("weather")["options"][1]["label"], "Night");
        assert_eq!(find("weather")["value"], "1");
        assert!(validate_property_edit(find("weather"), "0"));
        assert!(!validate_property_edit(find("weather"), "2"));
        assert_eq!(find("brightness")["precision"], 4);
        assert_eq!(find("brightness")["condition"], "weather.value == 1");
        assert!(!validate_property_edit(find("brightness"), "NaN"));
        assert!(!validate_property_edit(find("brightness"), "2"));
        assert!(!validate_property_edit(find("description"), "false"));
        assert!(!validate_property_edit(find("shortcut"), "Ctrl+S"));
        assert_eq!(find("file")["fileType"], "image");
    }

    #[test]
    fn offline_catalog_lists_animated_items_with_absolute_previews() {
        let dir = std::env::temp_dir().join(format!("astrea-wallpapers-catalog-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("catalog.db");
        let _ = std::fs::remove_file(&path);
        let connection = rusqlite::Connection::open(&path).unwrap();
        connection
            .execute_batch(
                "CREATE TABLE library (id INTEGER PRIMARY KEY, plugin_id INTEGER, path TEXT, name TEXT);
                 CREATE TABLE item (id INTEGER PRIMARY KEY, plugin_id INTEGER, library_id INTEGER, path TEXT,
                     type TEXT, display_name TEXT, preview_path TEXT, description TEXT, external_id TEXT,
                     width INTEGER, height INTEGER, web_url TEXT, hidden BOOLEAN NOT NULL DEFAULT FALSE);
                 INSERT INTO library VALUES (1, 4, '/steam', 'Steam'), (2, 2, '/usr/share/wallpapers', 'wallpapers');
                 INSERT INTO item VALUES
                     (10, 4, 1, 'a/scene.json', 'scene', 'Beach', 'a/preview.gif', NULL, NULL, 1920, 1080, NULL, 0),
                     (11, 4, 1, 'b/video.mp4', 'video', 'Hidden', NULL, NULL, NULL, NULL, NULL, NULL, 1),
                     (12, 2, 2, 'Air/metadata.json', 'image', 'Air', NULL, NULL, NULL, NULL, NULL, NULL, 0),
                     (13, 4, 1, 'c/img.png', 'image', 'Workshop', '/abs/p.jpg', NULL, '123', NULL, NULL, NULL, 0);",
            )
            .unwrap();
        drop(connection);
        let items = read_catalog(&path).unwrap();
        let _ = std::fs::remove_dir_all(&dir);
        let keys: Vec<_> = items.iter().map(|item| item["key"].as_str().unwrap().to_owned()).collect();
        assert_eq!(keys, ["engine:10", "engine:13"]);
        assert!(items[0]["preview"].as_str().unwrap().ends_with("/steam/a/preview.gif"));
        assert_eq!(items[0]["animatedPreview"], json!(true));
        assert!(items[1]["preview"].as_str().unwrap().ends_with("/abs/p.jpg"));
    }
}
