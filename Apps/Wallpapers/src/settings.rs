//! Provider-specific settings and independent Wallpapers preferences.
//! Common animated controls are adapted to the currently supported provider;
//! native picture preferences never depend on the provider configuration.
//!
//! Engine settings live in the daemon's `config.toml`. Global fields are
//! described here; renderer fields come from the `[renderers.*.settings]`
//! schema each installed Waywallen plugin declares in its `plugin.toml`, so
//! the app shows the same options as the Waywallen UI. The daemon keeps its
//! configuration in memory and rewrites the file on exit, so the worker
//! edits it only while the daemon is stopped.

use serde_json::{Map, Value, json};
use std::path::{Path, PathBuf};
use toml_edit::{DocumentMut, Item, value};

fn home() -> PathBuf {
    PathBuf::from(std::env::var_os("HOME").unwrap_or_default())
}

fn xdg(variable: &str, fallback: &str) -> PathBuf {
    std::env::var_os(variable)
        .map(PathBuf::from)
        .filter(|path| path.is_absolute())
        .unwrap_or_else(|| home().join(fallback))
}

fn engine_config_path() -> PathBuf {
    std::env::var_os("ASTREA_WAYWALLEN_CONFIG")
        .map(PathBuf::from)
        .unwrap_or_else(|| xdg("XDG_CONFIG_HOME", ".config").join("waywallen/config.toml"))
}

/// Directories holding `<plugin>/plugin.toml`: the plugins bundled with the
/// installed provider, then the user's Waywallen plugins.
fn plugin_dirs() -> Vec<PathBuf> {
    let data = xdg("XDG_DATA_HOME", ".local/share");
    vec![
        data.join("astrea/plugins/org.astrea.wallpaper-engine/native/usr/share/waywallen/plugins"),
        data.join("waywallen/plugins"),
    ]
}

#[derive(Clone, Debug, PartialEq)]
enum Kind {
    Bool,
    /// A toggle stored as one of two strings.
    Flag { on: &'static str, off: &'static str },
    Int { min: i64, max: i64, step: i64, unit: String },
    /// (stored value, label). `numeric` stores the value as an integer.
    Choice { choices: Vec<(String, String)>, numeric: bool },
    Text,
    /// A string array, edited as comma-separated text.
    List,
}

#[derive(Clone, Debug)]
struct Field {
    path: Vec<String>,
    label: String,
    sublabel: String,
    kind: Kind,
    default: Value,
    /// Renderer settings are stored as strings by the daemon.
    as_string: bool,
    /// Shown only while another field has one of these values.
    visible_when: Option<(String, Vec<Value>)>,
    /// A second control on the same row (an auto-replay scope).
    pair: Option<Box<Field>>,
}

impl Field {
    fn new(path: &[&str], label: &str, kind: Kind, default: Value) -> Self {
        Self {
            path: path.iter().map(|part| part.to_string()).collect(),
            label: label.to_owned(),
            sublabel: String::new(),
            kind,
            default,
            as_string: false,
            visible_when: None,
            pair: None,
        }
    }
    fn sub(mut self, text: &str) -> Self {
        self.sublabel = text.to_owned();
        self
    }
    fn when(mut self, id: &str, values: &[Value]) -> Self {
        self.visible_when = Some((id.to_owned(), values.to_vec()));
        self
    }
    fn id(&self) -> String {
        self.path.join("/")
    }

    fn read(&self, document: &DocumentMut) -> Value {
        let mut item: Option<&Item> = Some(document.as_item());
        for part in &self.path {
            item = item.and_then(|item| item.get(part));
        }
        item.and_then(|item| self.normalize(&item_value(item)).ok()).unwrap_or_else(|| self.default.clone())
    }

    /// The value in the form the page edits, or an error if it is invalid.
    fn normalize(&self, input: &Value) -> Result<Value, String> {
        let invalid = || format!("Invalid value for “{}”.", self.label);
        let text = match input {
            Value::String(text) => Some(text.trim().to_owned()),
            Value::Number(number) => Some(number.to_string()),
            Value::Bool(flag) => Some(flag.to_string()),
            _ => None,
        };
        match &self.kind {
            Kind::Bool => input
                .as_bool()
                .or_else(|| text.as_deref().and_then(|t| t.parse().ok()))
                .map(Value::Bool)
                .ok_or_else(invalid),
            Kind::Flag { on, off } => match (input.as_bool(), text.as_deref()) {
                (Some(flag), _) => Ok(Value::Bool(flag)),
                (_, Some(t)) if t == *on => Ok(Value::Bool(true)),
                (_, Some(t)) if t == *off => Ok(Value::Bool(false)),
                _ => Err(invalid()),
            },
            Kind::Int { min, max, .. } => {
                let number = input
                    .as_i64()
                    .or_else(|| input.as_f64().map(|f| f.round() as i64))
                    .or_else(|| text.as_deref().and_then(|t| t.parse().ok()))
                    .ok_or_else(invalid)?;
                if !(*min..=*max).contains(&number) {
                    return Err(invalid());
                }
                Ok(json!(number))
            }
            Kind::Choice { choices, .. } => {
                let text = text.ok_or_else(invalid)?;
                choices.iter().any(|(stored, _)| *stored == text).then(|| json!(text)).ok_or_else(invalid)
            }
            Kind::Text => {
                let text = text.ok_or_else(invalid)?;
                (text.len() <= 512 && !text.contains('\n')).then(|| json!(text)).ok_or_else(invalid)
            }
            Kind::List => {
                let parts: Vec<String> = match input {
                    Value::Array(items) => items.iter().filter_map(Value::as_str).map(str::to_owned).collect(),
                    _ => text.ok_or_else(invalid)?.split(',').map(str::to_owned).collect(),
                };
                let parts: Vec<String> =
                    parts.into_iter().map(|p| p.trim().to_owned()).filter(|p| !p.is_empty()).collect();
                (parts.len() <= 256 && parts.iter().all(|p| p.len() <= 256))
                    .then(|| json!(parts.join(", ")))
                    .ok_or_else(invalid)
            }
        }
    }

    fn write(&self, document: &mut DocumentMut, normalized: &Value) -> Result<(), String> {
        let layout = || String::from("The engine configuration has an unexpected layout.");
        let (key, tables) = self.path.split_last().ok_or_else(layout)?;
        let mut table = document.as_table_mut();
        for part in tables {
            table = table.entry(part).or_insert(toml_edit::table()).as_table_mut().ok_or_else(layout)?;
        }
        let item = match (&self.kind, normalized) {
            (Kind::Flag { on, off }, Value::Bool(flag)) => value(if *flag { *on } else { *off }),
            (Kind::List, Value::String(text)) => {
                let mut array = toml_edit::Array::new();
                for part in text.split(',').map(str::trim).filter(|p| !p.is_empty()) {
                    array.push(part);
                }
                value(array)
            }
            (_, Value::Bool(flag)) if self.as_string => value(flag.to_string()),
            (_, Value::Bool(flag)) => value(*flag),
            (_, Value::Number(number)) if self.as_string => value(number.to_string()),
            (_, Value::Number(number)) => value(number.as_i64().ok_or_else(layout)?),
            (Kind::Choice { numeric: true, .. }, Value::String(text)) if !self.as_string => {
                value(text.parse::<i64>().map_err(|_| layout())?)
            }
            (_, Value::String(text)) => value(text.as_str()),
            _ => return Err(layout()),
        };
        table.insert(key, item);
        Ok(())
    }

    fn to_json(&self, document: &DocumentMut) -> Value {
        let mut field = json!({
            "id": self.id(),
            "label": self.label,
            "sublabel": self.sublabel,
            "value": self.read(document),
            "default": self.default,
        });
        match &self.kind {
            Kind::Bool | Kind::Flag { .. } => field["type"] = json!("bool"),
            Kind::Int { min, max, step, unit } => {
                field["type"] = json!("int");
                field["min"] = json!(min);
                field["max"] = json!(max);
                field["step"] = json!(step);
                field["unit"] = json!(unit);
            }
            Kind::Choice { choices, .. } => {
                field["type"] = json!("choice");
                field["choices"] =
                    choices.iter().map(|(stored, label)| json!({"value": stored, "label": label})).collect();
            }
            Kind::Text => field["type"] = json!("text"),
            Kind::List => field["type"] = json!("list"),
        }
        if let Some((id, values)) = &self.visible_when {
            field["visibleWhen"] = json!({"id": id, "values": values});
        }
        if let Some(pair) = &self.pair {
            field["pair"] = pair.to_json(document);
        }
        field
    }
}

fn item_value(item: &Item) -> Value {
    if let Some(flag) = item.as_bool() {
        json!(flag)
    } else if let Some(number) = item.as_integer() {
        json!(number)
    } else if let Some(text) = item.as_str() {
        json!(text)
    } else if let Some(array) = item.as_array() {
        Value::Array(array.iter().filter_map(|v| v.as_str().map(|s| json!(s))).collect())
    } else {
        Value::Null
    }
}

fn choices(pairs: &[(&str, &str)]) -> Kind {
    Kind::Choice { choices: pairs.iter().map(|(v, l)| (v.to_string(), l.to_string())).collect(), numeric: false }
}

fn int(min: i64, max: i64, step: i64, unit: &str) -> Kind {
    Kind::Int { min, max, step, unit: unit.to_owned() }
}

#[derive(Clone)]
struct Section {
    title: String,
    note: String,
    fields: Vec<Field>,
}

/// The daemon-wide settings, as grouped in the Waywallen UI.
fn global_sections() -> Vec<Section> {
    let actions = [("none", "Keep playing"), ("mute", "Mute"), ("pause", "Pause"), ("stop", "Stop")];
    let scopes = [("current_display", "This display"), ("all_displays", "All displays")];
    let replay = |key: &str, label: &str, default: &str, scope: Option<&str>| {
        let mut field = Field::new(&["global", "auto_replay", key], label, choices(&actions), json!(default));
        if let Some(scope_default) = scope {
            field.pair = Some(Box::new(Field::new(
                &["global", "auto_replay", &format!("{key}_scope")],
                "Applies to",
                choices(&scopes),
                json!(scope_default),
            )));
        }
        field
    };
    let transition = "global/transition/kind";
    vec![
        Section {
            title: String::from("When"),
            note: String::from("What the animated wallpaper does in each situation."),
            fields: vec![
                replay("any_window", "Any window is open", "none", Some("current_display")),
                replay("focused", "A window has focus", "none", Some("current_display")),
                replay("maximized", "A window is maximized", "stop", Some("all_displays")),
                replay("fullscreen", "A window is fullscreen", "stop", Some("all_displays")),
                replay("session_locked", "The session is locked", "stop", None),
                replay("session_inactive", "The session is inactive", "stop", None),
                replay("gamemode", "GameMode is active", "none", None),
                replay("on_battery", "On battery", "none", None),
                Field::new(&["global", "auto_replay", "resume_delay_ms"], "Resume delay", int(0, 10000, 50, "ms"), json!(250))
                    .sub("Wait before playing again once the situation ends"),
                Field::new(
                    &["global", "auto_replay", "window_exclusions", "application_ids"],
                    "Ignored apps",
                    Kind::List,
                    json!(""),
                )
                .sub("App IDs that never pause the wallpaper, separated by commas"),
            ],
        },
        Section {
            title: String::from("Effect"),
            note: String::new(),
            fields: vec![
                Field::new(&["global", "pause_effect", "kind"], "Blur while paused", Kind::Flag { on: "blur", off: "none" }, json!(false)),
                Field::new(&["global", "pause_effect", "blur", "radius"], "Blur radius", int(1, 100, 1, "px"), json!(30))
                    .when("global/pause_effect/kind", &[json!(true)]),
                Field::new(
                    &["global", "transition", "kind"],
                    "Wallpaper transition",
                    choices(&[("none", "None"), ("fade", "Fade"), ("wipe", "Wipe"), ("grow", "Grow")]),
                    json!("none"),
                ),
                Field::new(&["global", "transition", "duration_ms"], "Transition duration", int(50, 5000, 50, "ms"), json!(500))
                    .when(transition, &[json!("fade"), json!("wipe"), json!("grow")]),
                Field::new(
                    &["global", "transition", "angle"],
                    "Wipe direction",
                    Kind::Choice {
                        choices: [
                            ("0", "Left to right"),
                            ("45", "Top left to bottom right"),
                            ("90", "Top to bottom"),
                            ("135", "Top right to bottom left"),
                            ("180", "Right to left"),
                            ("225", "Bottom right to top left"),
                            ("270", "Bottom to top"),
                            ("315", "Bottom left to top right"),
                        ]
                        .iter()
                        .map(|(v, l)| (v.to_string(), l.to_string()))
                        .collect(),
                        numeric: true,
                    },
                    json!("0"),
                )
                .when(transition, &[json!("wipe")]),
                Field::new(&["global", "transition", "origin", "x"], "Grow center, horizontal", int(0, 100, 1, "%"), json!(50))
                    .when(transition, &[json!("grow")]),
                Field::new(&["global", "transition", "origin", "y"], "Grow center, vertical", int(0, 100, 1, "%"), json!(50))
                    .when(transition, &[json!("grow")]),
            ],
        },
        Section {
            title: String::from("Audio"),
            note: String::new(),
            fields: vec![
                Field::new(&["global", "renderer", "enable_audio"], "Enable audio", Kind::Bool, json!(true)),
                Field::new(&["global", "renderer", "volume"], "Volume", int(0, 100, 1, "%"), json!(100))
                    .when("global/renderer/enable_audio", &[json!(true)]),
                Field::new(&["global", "audio_capture_enabled"], "Audio capture", Kind::Bool, json!(true))
                    .sub("Lets audio-reactive wallpapers follow what is playing"),
                Field::new(&["global", "mute_when_other_audio"], "Mute while other audio plays", Kind::Bool, json!(false)),
                Field::new(&["global", "audio_fade_ms"], "Mute fade", int(0, 5000, 50, "ms"), json!(500))
                    .when("global/mute_when_other_audio", &[json!(true)]),
            ],
        },
        Section {
            title: String::from("Advanced"),
            note: String::new(),
            fields: vec![
                Field::new(&["global", "pointer_forwarding_enabled"], "Mouse forwarding", Kind::Bool, json!(true))
                    .sub("Interactive wallpapers react to the pointer"),
                Field::new(
                    &["global", "duplicate_renderers_for_same_wallpaper"],
                    "Allow duplicate renderers",
                    Kind::Bool,
                    json!(false),
                )
                .sub("One renderer per display even when they show the same wallpaper"),
            ],
        },
    ]
}

fn choice_label(key: &str, stored: &str) -> String {
    let known = match (key, stored) {
        ("resolution", "-2") => "Automatic",
        ("resolution", "-1") => "Custom",
        ("resolution", "0") => "Original",
        ("resolution", "1") => "720p",
        ("resolution", "2") => "1080p",
        ("resolution", "3") => "1440p",
        ("resolution", "4") => "2160p",
        ("loop_file", "inf") => "Loop",
        ("loop_file", "no") => "Play once",
        (_, "auto") => "Automatic",
        (_, "none") => "Off",
        (_, "vaapi") => "VA-API",
        (_, "vulkan") => "Vulkan",
        _ => "",
    };
    if known.is_empty() { stored.to_owned() } else { known.to_owned() }
}

fn renderer_title(name: &str, renderer: &toml_edit::Table) -> String {
    let labels = renderer.get("type_labels").and_then(Item::as_table_like);
    let types: Vec<String> = renderer
        .get("types")
        .and_then(Item::as_array)
        .map(|types| types.iter().filter_map(|t| t.as_str().map(str::to_owned)).collect())
        .unwrap_or_default();
    let names: Vec<String> = types
        .iter()
        .map(|kind| {
            labels
                .and_then(|labels| labels.get(kind))
                .and_then(|label| label.get("msgid"))
                .and_then(Item::as_str)
                .map(str::to_owned)
                .unwrap_or_else(|| kind.clone())
        })
        .collect();
    if names.is_empty() { name.to_owned() } else { format!("{} wallpapers", names.join(", ")) }
}

/// One section per renderer whose plugin declares a settings schema.
fn renderer_sections(dirs: &[PathBuf]) -> Vec<(i32, Section)> {
    let mut sections = Vec::new();
    let mut seen = std::collections::HashSet::new();
    for dir in dirs {
        let Ok(entries) = std::fs::read_dir(dir) else { continue };
        let mut paths: Vec<PathBuf> = entries.flatten().map(|e| e.path().join("plugin.toml")).collect();
        paths.sort();
        for path in paths {
            let Some(document) = std::fs::read_to_string(&path).ok().and_then(|t| t.parse::<DocumentMut>().ok())
            else {
                continue;
            };
            let Some(renderers) = document.get("renderers").and_then(Item::as_table) else { continue };
            for (name, renderer) in renderers.iter() {
                let Some(renderer) = renderer.as_table() else { continue };
                let Some(schema) = renderer.get("settings").and_then(Item::as_table_like) else { continue };
                if !seen.insert(name.to_owned()) || !name.chars().all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_') {
                    continue;
                }
                let mut fields: Vec<(i64, Field)> = schema
                    .iter()
                    .filter_map(|(key, spec)| renderer_field(name, key, spec))
                    .collect();
                fields.sort_by_key(|(order, _)| *order);
                let types = renderer.get("types").and_then(Item::as_array);
                let has = |kind: &str| types.is_some_and(|t| t.iter().any(|v| v.as_str() == Some(kind)));
                let rank = if has("scene") { 0 } else if has("web") { 1 } else if has("video") { 2 } else if has("image") { 3 } else { 4 };
                sections.push((
                    rank,
                    Section {
                        title: renderer_title(name, renderer),
                        note: document.get("plugin").and_then(|p| p.get("name"))
                            .and_then(Item::as_str).map(|name| format!("Provider: {name}"))
                            .unwrap_or_default(),
                        fields: fields.into_iter().map(|(_, field)| field).collect(),
                    },
                ));
            }
        }
    }
    sections.sort_by_key(|(rank, _)| *rank);
    sections
}

fn render_node_choices() -> Vec<(String, String)> {
    use std::os::unix::fs::FileTypeExt;
    let mut choices = vec![(String::new(), String::from("Automatic"))];
    if let Ok(entries) = std::fs::read_dir("/dev/dri") {
        let mut nodes: Vec<_> = entries.flatten().filter(|entry| {
            entry.file_name().to_str().is_some_and(|name| name.strip_prefix("renderD")
                .is_some_and(|minor| !minor.is_empty() && minor.bytes().all(|b| b.is_ascii_digit())))
                && entry.metadata().is_ok_and(|meta| meta.file_type().is_char_device())
        }).collect();
        nodes.sort_by_key(|entry| entry.file_name());
        for entry in nodes {
            let name = entry.file_name();
            let device = Path::new("/sys/class/drm").join(&name).join("device");
            let vendor = std::fs::read_to_string(device.join("vendor")).unwrap_or_default();
            let vendor = match vendor.trim() { "0x10de" => "NVIDIA", "0x1002" => "AMD", "0x8086" => "Intel", _ => "GPU" };
            let path = entry.path().to_string_lossy().into_owned();
            choices.push((path, format!("{vendor} · {}", name.to_string_lossy())));
        }
    }
    choices
}

fn renderer_field(renderer: &str, key: &str, spec: &Item) -> Option<(i64, Field)> {
    if !key.chars().all(|c| c.is_ascii_alphanumeric() || c == '_') {
        return None;
    }
    let get = |name: &str| spec.get(name);
    let kind_name = get("type")?.as_str()?;
    let integer = |name: &str| get(name).and_then(Item::as_integer);
    let label = get("label")
        .and_then(|label| label.get("msgid"))
        .and_then(Item::as_str)
        .map(str::to_owned)
        .unwrap_or_else(|| key.replace('_', " "));
    let choice_values: Option<Vec<String>> = get("choices")
        .and_then(Item::as_array)
        .map(|values| values.iter().filter_map(|v| v.as_str().map(str::to_owned)).collect());
    let default = get("default").map(item_value).unwrap_or(Value::Null);
    let (kind, default) = match (kind_name, choice_values) {
        ("bool", _) => (Kind::Bool, json!(default.as_bool().unwrap_or(false))),
        (_, Some(values)) if !values.is_empty() => {
            let choices = values.iter().map(|v| (v.clone(), choice_label(key, v))).collect();
            let default = match &default {
                Value::String(text) => json!(text),
                other => json!(other.to_string()),
            };
            (Kind::Choice { choices, numeric: kind_name != "string" }, default)
        }
        ("u32" | "i32" | "u64" | "i64", _) => {
            let min = integer("min").unwrap_or(if kind_name.starts_with('u') { 0 } else { i64::from(i32::MIN) });
            let max = integer("max").unwrap_or(i64::from(i32::MAX));
            let unit = if key == "fps" { "fps" } else if key == "volume" { "%" } else if key.ends_with("extent") { "px" } else { "" };
            (int(min, max, integer("step").unwrap_or(1).max(1), unit), json!(default.as_i64().unwrap_or(min)))
        }
        ("string", _) => (Kind::Text, json!(default.as_str().unwrap_or_default())),
        _ => return None,
    };
    let mut field = Field::new(&["plugin", renderer, key], &label, kind, default);
    field.as_string = true;
    if key == "custom_extent" {
        field = field.when(&format!("plugin/{renderer}/resolution"), &[json!("-1")]);
    }
    if key == "render_node" {
        field.kind = Kind::Choice { choices: render_node_choices(), numeric: false };
        field.label = "Render device".into();
        field = field.sub("Automatic selects the default GPU");
    }
    Some((integer("order").unwrap_or(1000), field))
}

fn sections() -> Vec<Section> {
    let mut all = global_sections();
    all.extend(renderer_sections(&plugin_dirs()).into_iter().map(|(_, section)| section));
    all
}

fn find<'a>(sections: &'a [Section], id: &str) -> Option<&'a Field> {
    sections.iter().flat_map(|s| &s.fields).find_map(|field| {
        if field.id() == id {
            Some(field)
        } else {
            field.pair.as_deref().filter(|pair| pair.id() == id)
        }
    })
}

/// `config.toml` with `changes` ({field id: value}) written in; everything
/// else in the file is kept as it is.
fn apply_changes(sections: &[Section], text: &str, changes: &Map<String, Value>) -> Result<String, String> {
    let mut document = text
        .parse::<DocumentMut>()
        .map_err(|_| String::from("The engine configuration file is not valid TOML."))?;
    for (id, input) in changes {
        let field = find(sections, id).ok_or_else(|| String::from("Unknown engine setting."))?;
        let normalized = field.normalize(input)?;
        field.write(&mut document, &normalized)?;
    }
    Ok(document.to_string())
}

/// One frame rate for every renderer, as Wallpaper Engine has.
const FPS_ID: &str = "quality/fps";
/// Anti-aliasing of scene wallpapers.
const MSAA_ID: &str = "quality/msaa";
const SCENE_MSAA_ID: &str = "plugin/wescene-renderer/msaa";

/// The settings page in two levels: the few choices most people make, as
/// in Wallpaper Engine's own settings, and everything else under Advanced.
fn layout(all: &[Section]) -> (Vec<Section>, Vec<Section>) {
    let pick = |id: &str, label: &str, sublabel: &str| {
        find(all, id).cloned().map(|mut field| {
            if !label.is_empty() {
                field.label = label.to_owned();
            }
            field.sublabel = sublabel.to_owned();
            field.pair = None;
            field
        })
    };
    let section = |title: &str, note: &str, fields: Vec<Option<Field>>| Section {
        title: title.to_owned(),
        note: note.to_owned(),
        fields: fields.into_iter().flatten().collect(),
    };
    let mut quality = Vec::new();
    if synthetic_targets(all, FPS_ID).is_some_and(|targets| !targets.is_empty()) {
        quality.push(Some(
            Field::new(&["quality", "fps"], "Frame rate", int(1, 240, 1, "fps"), json!(30))
                .sub("Applies to all supported renderers. Lower frame rates use less power."),
        ));
    }
    if find(all, SCENE_MSAA_ID).is_some() {
        quality.push(Some(Field::new(
            &["quality", "msaa"],
            "Anti-aliasing",
            Kind::Choice {
                choices: [("1", "Off"), ("2", "2×"), ("4", "4×"), ("8", "8×")]
                    .iter()
                    .map(|(v, l)| (v.to_string(), l.to_string()))
                    .collect(),
                numeric: true,
            },
            json!("1"),
        )));
    }
    let simple = vec![
        section(
            "Playback",
            "",
            vec![
                pick("global/auto_replay/focused", "Another app is focused", ""),
                pick("global/auto_replay/maximized", "Another app is maximized", ""),
                pick("global/auto_replay/fullscreen", "Another app is fullscreen", ""),
                pick("global/mute_when_other_audio", "Mute when other apps play sound", ""),
            ],
        ),
        section("Quality", "", quality),
        section(
            "Audio",
            "",
            vec![pick("global/renderer/enable_audio", "Sound", ""), pick("global/renderer/volume", "", "")],
        ),
    ];
    let scope = |key: &str, label: &str| pick(&format!("global/auto_replay/{key}_scope"), label, "");
    let mut advanced = vec![
        section(
            "More situations",
            "",
            vec![
                pick("global/auto_replay/any_window", "Any window is open", ""),
                pick("global/auto_replay/session_locked", "", ""),
                pick("global/auto_replay/session_inactive", "", ""),
                pick("global/auto_replay/gamemode", "", ""),
                pick("global/auto_replay/on_battery", "", ""),
                pick("global/auto_replay/resume_delay_ms", "", "Wait before playing again once the situation ends"),
                pick(
                    "global/auto_replay/window_exclusions/application_ids",
                    "",
                    "App IDs that never pause the wallpaper, separated by commas",
                ),
            ],
        ),
        section(
            "Displays affected",
            "Whether a situation on one display also affects the others.",
            vec![
                scope("any_window", "Any window is open"),
                scope("focused", "Another app is focused"),
                scope("maximized", "Another app is maximized"),
                scope("fullscreen", "Another app is fullscreen"),
            ],
        ),
        section(
            "Effects",
            "",
            [
                "global/pause_effect/kind",
                "global/pause_effect/blur/radius",
                "global/transition/kind",
                "global/transition/duration_ms",
                "global/transition/angle",
                "global/transition/origin/x",
                "global/transition/origin/y",
            ]
            .iter()
            .map(|id| find(all, id).cloned())
            .collect(),
        ),
        section(
            "Sound",
            "",
            vec![
                pick("global/audio_capture_enabled", "", "Lets audio-reactive wallpapers follow what is playing"),
                pick("global/audio_fade_ms", "", ""),
            ],
        ),
        section(
            "System",
            "",
            vec![
                pick("global/pointer_forwarding_enabled", "", "Interactive wallpapers react to the pointer"),
                pick(
                    "global/duplicate_renderers_for_same_wallpaper",
                    "",
                    "One renderer per display even when they show the same wallpaper",
                ),
            ],
        ),
    ];
    advanced.extend(all.iter().skip(global_sections().len()).cloned());
    (simple, advanced)
}

/// The renderer settings a synthetic field stands for.
fn synthetic_targets(all: &[Section], id: &str) -> Option<Vec<String>> {
    match id {
        FPS_ID => Some(
            all.iter()
                .flat_map(|s| &s.fields)
                .filter(|f| f.path.len() == 3 && f.path[0] == "plugin" && f.path[2] == "fps")
                .map(Field::id)
                .collect(),
        ),
        MSAA_ID => Some(find(all, SCENE_MSAA_ID).map(Field::id).into_iter().collect()),
        _ => None,
    }
}

fn describe_page(all: &[Section], page: &[Section], document: &DocumentMut) -> Value {
    Value::Array(
        page.iter()
            .filter(|section| !section.fields.is_empty())
            .map(|section| {
                let fields: Vec<Value> = section
                    .fields
                    .iter()
                    .map(|field| {
                        let mut json = field.to_json(document);
                        let target = synthetic_targets(all, &field.id())
                            .and_then(|targets| targets.first().and_then(|id| find(all, id)).cloned());
                        if let Some(target) = target {
                            let stored = target.read(document);
                            json["value"] = field.normalize(&stored).unwrap_or_else(|_| field.default.clone());
                            if field.id() == FPS_ID {
                                let mixed = synthetic_targets(all, FPS_ID).into_iter().flatten()
                                    .filter_map(|id| find(all, &id))
                                    .any(|other| other.read(document) != stored);
                                json["mixed"] = json!(mixed);
                            }
                        }
                        json
                    })
                    .collect();
                json!({"title": section.title, "note": section.note, "fields": fields})
            })
            .collect(),
    )
}

fn describe_layout(all: &[Section], text: &str) -> Value {
    let document = text.parse::<DocumentMut>().unwrap_or_default();
    let (simple, advanced) = layout(all);
    let mut common = simple;
    let mut provider = Vec::new();
    // Anti-aliasing is a scene renderer feature, not a general animated policy.
    for section in &mut common {
        section.fields.retain(|field| {
            if field.id() == MSAA_ID {
                // Exposed by the scene renderer's declared MSAA setting below.
                false
            } else { true }
        });
    }
    let mut common_advanced = Vec::new();
    for section in advanced {
        if section.fields.iter().any(|f| f.path.first().is_some_and(|p| p == "plugin"))
            || section.title == "System" {
            provider.push(section);
        } else {
            common_advanced.push(section);
        }
    }
    json!({
        "animated": describe_page(all, &common, &document),
        "animatedAdvanced": describe_page(all, &common_advanced, &document),
        "provider": describe_page(all, &provider, &document),
    })
}

/// Provider adapter: common animated policies and provider-specific controls.
/// The general Wallpapers page is independent of this schema.
pub fn describe_engine() -> Value {
    let text = std::fs::read_to_string(engine_config_path()).unwrap_or_default();
    describe_layout(&sections(), &text)
}

/// Replaces page-only fields (one frame rate for all renderers) with the
/// engine settings they stand for.
pub fn expand_engine_changes(changes: &Map<String, Value>) -> Map<String, Value> {
    let all = sections();
    let mut expanded = Map::new();
    for (id, value) in changes {
        match synthetic_targets(&all, id) {
            Some(targets) => {
                for target in targets {
                    expanded.insert(target, value.clone());
                }
            }
            None => {
                expanded.insert(id.clone(), value.clone());
            }
        }
    }
    expanded
}

/// Renderers read some of their settings only when they start.
pub fn changes_need_renderer_restart(changes: &Map<String, Value>) -> bool {
    changes.keys().any(|id| id.starts_with("plugin/"))
}

/// Validates the changes without writing them.
pub fn check_engine_changes(changes: &Map<String, Value>) -> Result<(), String> {
    let text = std::fs::read_to_string(engine_config_path()).unwrap_or_default();
    apply_changes(&sections(), &text, changes).map(|_| ())
}

/// Writes the changes atomically. The daemon must not be running.
pub fn save_engine_changes(changes: &Map<String, Value>) -> Result<(), String> {
    let path = engine_config_path();
    let current = std::fs::read_to_string(&path).unwrap_or_default();
    let updated = apply_changes(&sections(), &current, changes)?;
    if updated != current {
        write_atomic(&path, updated.as_bytes())?;
    }
    Ok(())
}

/// Applies the changes to the daemon's live settings (as read with
/// `SettingsGet`), leaving every other setting as it is.
pub fn apply_engine_changes_live(
    live: &mut crate::control::pb::SettingsGetResponse,
    changes: &Map<String, Value>,
) -> Result<(), String> {
    use crate::control::pb;
    let sections = sections();
    for (id, input) in changes {
        let field = find(&sections, id).ok_or_else(|| String::from("Unknown engine setting."))?;
        let normalized = field.normalize(input)?;
        let path: Vec<&str> = field.path.iter().map(String::as_str).collect();
        if let ["plugin", renderer, key] = path.as_slice() {
            let text = match &normalized {
                Value::String(text) => text.clone(),
                other => other.to_string(),
            };
            live.plugins.entry(renderer.to_string()).or_default().values.insert(key.to_string(), text);
            continue;
        }
        let unknown = || String::from("Unknown engine setting.");
        let flag = normalized.as_bool();
        let number = normalized.as_i64().map(|n| n as u32);
        let text = normalized.as_str().unwrap_or_default();
        let action = |name: &str| match name {
            "mute" => pb::AutoAction::Mute,
            "pause" => pb::AutoAction::Pause,
            "stop" => pb::AutoAction::Stop,
            _ => pb::AutoAction::None,
        } as i32;
        let scope = |name: &str| {
            (if name == "all_displays" { pb::AutoScope::AllDisplays } else { pb::AutoScope::CurrentDisplay }) as i32
        };
        let global = live.global.get_or_insert_with(Default::default);
        match path.as_slice() {
            ["global", "auto_replay", rest @ ..] => {
                let replay = global.auto_replay.get_or_insert_with(Default::default);
                match rest {
                    ["any_window"] => replay.any_window = action(text),
                    ["focused"] => replay.focused = action(text),
                    ["maximized"] => replay.maximized = action(text),
                    ["fullscreen"] => replay.fullscreen = action(text),
                    ["session_locked"] => replay.session_locked = action(text),
                    ["session_inactive"] => replay.session_inactive = action(text),
                    ["gamemode"] => replay.gamemode = action(text),
                    ["on_battery"] => replay.on_battery = action(text),
                    ["any_window_scope"] => replay.any_window_scope = scope(text),
                    ["focused_scope"] => replay.focused_scope = scope(text),
                    ["maximized_scope"] => replay.maximized_scope = scope(text),
                    ["fullscreen_scope"] => replay.fullscreen_scope = scope(text),
                    ["resume_delay_ms"] => replay.resume_delay_ms = number,
                    ["window_exclusions", "application_ids"] => {
                        replay.window_exclusions.get_or_insert_with(Default::default).application_ids =
                            text.split(',').map(str::trim).filter(|p| !p.is_empty()).map(str::to_owned).collect();
                    }
                    _ => return Err(unknown()),
                }
            }
            ["global", "pause_effect", "kind"] => {
                global.pause_effect.get_or_insert_with(Default::default).kind = (if flag == Some(true) {
                    pb::PauseEffectKind::Blur
                } else {
                    pb::PauseEffectKind::None
                }) as i32;
            }
            ["global", "pause_effect", "blur", "radius"] => {
                global.pause_effect.get_or_insert_with(Default::default).blur.get_or_insert_with(Default::default).radius =
                    number.unwrap_or(30);
            }
            ["global", "transition", rest @ ..] => {
                let transition = global.transition.get_or_insert_with(Default::default);
                match rest {
                    ["kind"] => {
                        transition.kind = match text {
                            "fade" => pb::TransitionKind::Fade,
                            "wipe" => pb::TransitionKind::Wipe,
                            "grow" => pb::TransitionKind::Grow,
                            _ => pb::TransitionKind::None,
                        } as i32
                    }
                    ["duration_ms"] => transition.duration_ms = number.unwrap_or(500),
                    ["angle"] => transition.angle = text.parse().unwrap_or(0),
                    ["origin", "x"] => transition.origin_x = number.unwrap_or(50),
                    ["origin", "y"] => transition.origin_y = number.unwrap_or(50),
                    _ => return Err(unknown()),
                }
            }
            ["global", "renderer", "enable_audio"] => {
                global.renderer.get_or_insert_with(Default::default).enable_audio = flag
            }
            ["global", "renderer", "volume"] => global.renderer.get_or_insert_with(Default::default).volume = number,
            ["global", "audio_capture_enabled"] => global.audio_capture_enabled = flag.unwrap_or(true),
            ["global", "mute_when_other_audio"] => global.mute_when_other_audio = flag,
            ["global", "audio_fade_ms"] => global.audio_fade_ms = number.unwrap_or(500),
            ["global", "pointer_forwarding_enabled"] => global.pointer_forwarding_enabled = flag.unwrap_or(true),
            ["global", "duplicate_renderers_for_same_wallpaper"] => {
                global.duplicate_renderers_for_same_wallpaper = flag.unwrap_or(false)
            }
            _ => return Err(unknown()),
        }
    }
    Ok(())
}

fn write_atomic(path: &Path, bytes: &[u8]) -> Result<(), String> {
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

/// Native wallpaper-only color controls. Percentages are integer wire
/// values so the compositor can atomically publish an entire adjustment.
#[derive(Clone, Copy, Debug, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct WallpaperColor {
    pub brightness:i16, pub contrast:i16, pub saturation:i16,
    pub hue:i16, pub gamma:i16, pub temperature:i16,
}
impl Default for WallpaperColor {
    fn default() -> Self { Self {brightness:100,contrast:100,saturation:100,hue:0,gamma:100,temperature:0} }
}
impl WallpaperColor {
    pub(crate) fn valid(self) -> bool {
        (0..=200).contains(&self.brightness) && (0..=200).contains(&self.contrast)
            && (0..=200).contains(&self.saturation) && (-180..=180).contains(&self.hue)
            && (25..=300).contains(&self.gamma) && (-100..=100).contains(&self.temperature)
    }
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
    /// The animated wallpaper this app last applied. The daemon does not
    /// report what it plays, so this is how the app knows.
    pub engine_wallpaper: String,
    pub picture_fit: Option<String>,
    pub(crate) wallpaper_colors: std::collections::BTreeMap<String, WallpaperColor>,
    pub(crate) active_color: WallpaperColor,
    pub(crate) recent_keys: Vec<String>,
}

impl Default for AppSettings {
    fn default() -> Self {
        Self { frame_as_picture: true, frame_picture_id: String::new(), engine_wallpaper: String::new(), picture_fit: None, wallpaper_colors: Default::default(), active_color: WallpaperColor::default(), recent_keys: Vec::new() }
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
        engine_wallpaper: value["engineWallpaper"].as_str().unwrap_or_default().to_owned(),
        picture_fit: value["pictureFit"].as_str().filter(|fit| crate::paper::FITS.contains(fit)).map(str::to_owned),
        wallpaper_colors: value["wallpaperColors"].as_object().into_iter().flat_map(|m| m.iter())
            .filter_map(|(key,value)| {
                let color: WallpaperColor = serde_json::from_value(value.clone()).ok()?;
                (color.valid() && color != WallpaperColor::default()).then(|| (key.clone(),color))
            }).collect(),
        recent_keys: value["recentKeys"].as_array().into_iter().flatten().filter_map(Value::as_str)
            .filter(|key| key.len() <= 512 && (key.starts_with("paper:") || key.starts_with("engine:")))
            .take(32).map(str::to_owned).collect(),
        active_color: serde_json::from_value::<WallpaperColor>(value["activeColor"].clone()).ok()
            .filter(|color| color.valid()).unwrap_or_default(),
    }
}

pub fn save_app(settings: &AppSettings) -> Result<(), String> {
    let value = json!({
        "frameAsPicture": settings.frame_as_picture,
        "framePictureId": settings.frame_picture_id,
        "engineWallpaper": settings.engine_wallpaper,
        "pictureFit": settings.picture_fit,
        "wallpaperColors": settings.wallpaper_colors,
        "activeColor": settings.active_color,
        "recentKeys": settings.recent_keys,
    });
    write_atomic(&app_settings_path(), value.to_string().as_bytes())
}

#[cfg(test)]
mod tests {
    use super::*;

    const CONFIG: &str = r#"[global]
last_wallpaper = "31"
mute_when_other_audio = false

[global.renderer]
enable_audio = true
volume = 100

[global.auto_replay]
maximized = "stop"
maximized_scope = "all_displays"
resume_delay_ms = 250

[global.auto_replay.window_exclusions]
application_ids = []

[global.pause_effect]
kind = "none"

[global.transition]
kind = "none"
angle = 0

[plugin.wescene-renderer]
fps = "30"
resolution = "-2"

[display.Typhon-native-1]
last_wallpaper = "31"
"#;

    const PLUGIN: &str = r#"[renderers.wescene-renderer]
types = ["scene"]
type_labels = { scene = { msgid = "Scene" } }

[renderers.wescene-renderer.settings]
fps = { type = "u32", default = 30, min = 1, max = 240, step = 1, label = { msgid = "Frame rate" }, order = 20 }
hwdec = { type = "string", default = "auto", choices = ["auto", "vaapi", "none"], label = { msgid = "Hardware decoding" }, order = 10 }
resolution = { type = "i32", default = -2, choices = ["-2", "-1", "2"], label = { msgid = "Resolution" }, order = 22 }
custom_extent = { type = "u32", default = 1080, min = 1, max = 8192, label = { msgid = "Custom resolution" }, order = 23 }
enable_audio = { type = "bool", default = true, label = { msgid = "Enable audio" }, order = 5 }
msaa = { type = "u32", default = 1, min = 1, max = 16, label = { msgid = "MSAA" }, order = 25 }
"#;

    fn fixture() -> Vec<Section> {
        let dir = tempfile::tempdir().unwrap();
        let plugin = dir.path().join("org.example.scene");
        std::fs::create_dir_all(&plugin).unwrap();
        std::fs::write(plugin.join("plugin.toml"), PLUGIN).unwrap();
        let mut all = global_sections();
        all.extend(renderer_sections(&[dir.path().to_path_buf()]).into_iter().map(|(_, s)| s));
        all
    }

    fn field<'a>(page: &'a Value, id: &str) -> &'a Value {
        page.as_array()
            .unwrap()
            .iter()
            .flat_map(|s| s["fields"].as_array().unwrap())
            .find_map(|f| {
                if f["id"] == id {
                    Some(f)
                } else {
                    f.get("pair").filter(|p| p["id"] == id)
                }
            })
            .unwrap_or_else(|| panic!("missing {id}"))
    }

    #[test]
    fn describes_global_and_renderer_settings() {
        let all = fixture();
        let layout = describe_layout(&all, CONFIG);
        let page = json!(layout["animated"].as_array().unwrap().iter().chain(layout["animatedAdvanced"].as_array().unwrap()).chain(layout["provider"].as_array().unwrap()).collect::<Vec<_>>());
        assert_eq!(field(&page, "global/auto_replay/maximized")["value"], "stop");
        assert_eq!(field(&page, "global/auto_replay/maximized_scope")["value"], "all_displays");
        assert_eq!(field(&page, "global/auto_replay/focused")["value"], "none");
        assert_eq!(field(&page, "global/pause_effect/kind")["value"], false);
        assert_eq!(field(&page, "plugin/wescene-renderer/fps")["value"], 30);
        assert_eq!(field(&page, "plugin/wescene-renderer/hwdec")["value"], "auto");
        assert_eq!(field(&page, "plugin/wescene-renderer/resolution")["choices"][0]["label"], "Automatic");
        assert_eq!(field(&page, "plugin/wescene-renderer/custom_extent")["visibleWhen"]["values"][0], "-1");
        let scene = page.as_array().unwrap().iter().find(|s| s["title"] == "Scene wallpapers").unwrap();
        assert_eq!(scene["fields"][0]["id"], "plugin/wescene-renderer/enable_audio");
        // The simple page: one frame rate read from the renderers, actions
        // without their scope.
        assert_eq!(field(&page, "quality/fps")["value"], 30);
        assert_eq!(field(&layout["provider"], "plugin/wescene-renderer/msaa")["value"], 1);
        assert!(field(&layout["animated"], "global/auto_replay/maximized").get("pair").is_none());
        let ids: Vec<String> = page
            .as_array()
            .unwrap()
            .iter()
            .flat_map(|s| s["fields"].as_array().unwrap())
            .map(|f| f["id"].as_str().unwrap().to_owned())
            .collect();
        let unique: std::collections::HashSet<_> = ids.iter().collect();
        assert_eq!(unique.len(), ids.len(), "a setting appears twice");
    }

    #[test]
    fn page_categories_separate_provider_specific_controls() {
        let all = fixture();
        let page = describe_layout(&all, CONFIG);
        for section in page["animated"].as_array().unwrap().iter()
            .chain(page["animatedAdvanced"].as_array().unwrap()) {
            for field in section["fields"].as_array().unwrap() {
                assert!(!field["id"].as_str().unwrap().starts_with("plugin/"));
            }
        }
        assert_eq!(field(&page["provider"], "plugin/wescene-renderer/fps")["value"], 30);
        let no_renderers = describe_layout(&global_sections(), "");
        assert!(!no_renderers["animated"].as_array().unwrap().iter().flat_map(|s| s["fields"].as_array().unwrap()).any(|f| f["id"] == FPS_ID));
    }

    #[test]
    fn page_fields_expand_to_every_renderer() {
        let all = fixture();
        let changes = json!({"quality/fps": 60, "global/renderer/volume": 40});
        let mut expanded = Map::new();
        for (id, value) in changes.as_object().unwrap() {
            match synthetic_targets(&all, id) {
                Some(targets) => targets.into_iter().for_each(|t| {
                    expanded.insert(t, value.clone());
                }),
                None => {
                    expanded.insert(id.clone(), value.clone());
                }
            }
        }
        assert_eq!(expanded["plugin/wescene-renderer/fps"], 60);
        assert_eq!(expanded["global/renderer/volume"], 40);
        assert!(!expanded.contains_key("quality/fps"));
        assert!(changes_need_renderer_restart(&expanded));
    }

    #[test]
    fn writes_changes_in_the_daemon_types_and_keeps_the_rest() {
        let sections = fixture();
        let changes = json!({
            "plugin/wescene-renderer/fps": 60,
            "plugin/wescene-renderer/enable_audio": false,
            "global/auto_replay/maximized": "pause",
            "global/pause_effect/kind": true,
            "global/transition/angle": "90",
            "global/renderer/volume": 40,
            "global/auto_replay/window_exclusions/application_ids": "steam, org.kde.kate",
        });
        let written = apply_changes(&sections, CONFIG, changes.as_object().unwrap()).unwrap();
        assert!(written.contains("fps = \"60\""));
        assert!(written.contains("enable_audio = \"false\""));
        assert!(written.contains("maximized = \"pause\""));
        assert!(written.contains("kind = \"blur\""));
        assert!(written.contains("angle = 90"));
        assert!(written.contains("volume = 40"));
        assert!(written.contains("application_ids = [\"steam\", \"org.kde.kate\"]"));
        assert!(written.contains("[display.Typhon-native-1]\nlast_wallpaper = \"31\""));
        assert!(written.contains("resume_delay_ms = 250"));
        let layout = describe_layout(&sections, &written);
        let page = json!(layout["animated"].as_array().unwrap().iter().chain(layout["animatedAdvanced"].as_array().unwrap()).chain(layout["provider"].as_array().unwrap()).collect::<Vec<_>>());
        assert_eq!(field(&page, "global/auto_replay/window_exclusions/application_ids")["value"], "steam, org.kde.kate");
        assert_eq!(field(&page, "global/transition/angle")["value"], "90");
    }

    #[test]
    fn every_global_field_maps_to_the_live_protocol() {
        let mut changes = Map::new();
        for field in global_sections().iter().flat_map(|s| &s.fields) {
            for f in std::iter::once(field).chain(field.pair.as_deref()) {
                changes.insert(f.id(), f.default.clone());
            }
        }
        changes.insert("global/auto_replay/maximized".into(), json!("pause"));
        changes.insert("global/transition/kind".into(), json!("wipe"));
        changes.insert("global/transition/angle".into(), json!("90"));
        let mut live = crate::control::pb::SettingsGetResponse::default();
        apply_engine_changes_live(&mut live, &changes).unwrap();
        let global = live.global.unwrap();
        assert_eq!(global.auto_replay.as_ref().unwrap().maximized, crate::control::pb::AutoAction::Pause as i32);
        assert_eq!(global.transition.as_ref().unwrap().angle, 90);
        assert_eq!(global.renderer.unwrap().volume, Some(100));
    }

    #[test]
    fn rejects_unknown_or_invalid_changes() {
        let sections = fixture();
        let reject = |changes: Value| apply_changes(&sections, CONFIG, changes.as_object().unwrap()).is_err();
        assert!(reject(json!({"global/last_wallpaper": "1"})));
        assert!(reject(json!({"plugin/wescene-renderer/fps": 0})));
        assert!(reject(json!({"plugin/wescene-renderer/hwdec": "cuda"})));
        assert!(reject(json!({"global/auto_replay/focused": "explode"})));
        assert!(reject(json!({"plugin/wescene-renderer/render_node": "x"})));
    }
}
