//! Night Shift configuration shared with Typhon's `astrea-nightshift` daemon.
//!
//! The daemon re-reads `night-shift.json` every few seconds, so Settings only
//! has to persist validated values and make sure the daemon is running.

use serde_json::{Map, Value, json};
use std::fs;
use std::io::Write;
use std::os::unix::fs::{DirBuilderExt, OpenOptionsExt};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

const DAEMON: &str = "astrea-nightshift";

pub fn config_path() -> Result<PathBuf, String> {
    let base = std::env::var_os("XDG_CONFIG_HOME")
        .map(PathBuf::from)
        .filter(|path| path.is_absolute())
        .or_else(|| std::env::var_os("HOME").map(|home| PathBuf::from(home).join(".config")))
        .ok_or_else(|| String::from("neither XDG_CONFIG_HOME nor HOME is set"))?;
    Ok(base.join("AstreaOS/typhon/night-shift.json"))
}

fn defaults() -> Map<String, Value> {
    let Value::Object(map) = json!({
        "enabled": false,
        "schedule": "custom",
        "latitude": null,
        "longitude": null,
        "from": "22:00",
        "to": "07:00",
        "kelvin": 5500.0,
        "transition_minutes": 30.0,
    }) else {
        unreachable!("object literal")
    };
    map
}

/// Stored configuration with defaults filled in.
pub fn load(path: &Path) -> Result<Value, String> {
    let mut config = defaults();
    match fs::read_to_string(path) {
        Ok(text) => {
            let stored: Map<String, Value> = serde_json::from_str(&text)
                .map_err(|error| format!("{}: {error}", path.display()))?;
            config.extend(stored);
        }
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => {}
        Err(error) => return Err(format!("{}: {error}", path.display())),
    }
    Ok(Value::Object(config))
}

fn clock_ok(value: &Value) -> bool {
    let Some((hours, minutes)) = value.as_str().and_then(|text| text.split_once(':')) else {
        return false;
    };
    matches!(
        (hours.parse::<u32>(), minutes.parse::<u32>()),
        (Ok(hours), Ok(minutes)) if hours < 24 && minutes < 60
    )
}

fn number_in(value: &Value, range: std::ops::RangeInclusive<f64>) -> bool {
    value.as_f64().is_some_and(|number| range.contains(&number))
}

/// Validate a full configuration object the way the daemon will read it.
pub fn validate(config: &Value) -> Result<(), String> {
    let Some(map) = config.as_object() else {
        return Err(String::from("Night Shift configuration must be an object"));
    };
    let known = defaults();
    if let Some(key) = map.keys().find(|key| !known.contains_key(*key)) {
        return Err(format!("unknown Night Shift setting {key}"));
    }
    let field = |key: &str| map.get(key).unwrap_or(&Value::Null);
    if !field("enabled").is_boolean() {
        return Err(String::from("enabled must be true or false"));
    }
    let schedule = field("schedule").as_str().unwrap_or_default();
    if !matches!(schedule, "sunset_sunrise" | "custom" | "always") {
        return Err(String::from(
            "schedule must be sunset_sunrise, custom or always",
        ));
    }
    if !number_in(field("kelvin"), 1900.0..=6500.0) {
        return Err(String::from("warmth must be between 1900 K and 6500 K"));
    }
    if !number_in(field("transition_minutes"), 1.0..=180.0) {
        return Err(String::from("transition must be between 1 and 180 minutes"));
    }
    if !clock_ok(field("from")) || !clock_ok(field("to")) {
        return Err(String::from("start and end must be HH:MM"));
    }
    for (key, limit) in [("latitude", 90.0), ("longitude", 180.0)] {
        let value = field(key);
        if !value.is_null() && !number_in(value, -limit..=limit) {
            return Err(format!("{key} is out of range"));
        }
    }
    if field("enabled") == &Value::Bool(true)
        && schedule == "sunset_sunrise"
        && (field("latitude").is_null() || field("longitude").is_null())
    {
        return Err(String::from(
            "sunset to sunrise needs a latitude and longitude",
        ));
    }
    Ok(())
}

/// Persist a validated configuration atomically with private permissions.
pub fn save(path: &Path, config: &Value) -> Result<(), String> {
    let parent = path
        .parent()
        .ok_or_else(|| String::from("invalid config path"))?;
    let mut builder = fs::DirBuilder::new();
    builder.recursive(true).mode(0o700);
    builder
        .create(parent)
        .map_err(|error| format!("{}: {error}", parent.display()))?;
    let temporary = path.with_extension("json.tmp");
    let text = serde_json::to_string_pretty(config).map_err(|error| error.to_string())?;
    let mut file = fs::OpenOptions::new()
        .write(true)
        .create(true)
        .truncate(true)
        .mode(0o600)
        .open(&temporary)
        .map_err(|error| format!("{}: {error}", temporary.display()))?;
    file.write_all(text.as_bytes())
        .and_then(|()| file.write_all(b"\n"))
        .and_then(|()| file.sync_all())
        .map_err(|error| format!("{}: {error}", temporary.display()))?;
    fs::rename(&temporary, path).map_err(|error| format!("{}: {error}", path.display()))
}

/// Start the scheduler if it is not running; it exits at once when another
/// instance holds its lock.
pub fn ensure_daemon() -> Result<(), String> {
    Command::new(DAEMON)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
        .map(|_| ())
        .map_err(|error| format!("could not start {DAEMON}: {error}"))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn valid() -> Value {
        Value::Object(defaults())
    }

    #[test]
    fn defaults_are_valid_and_disabled() {
        let config = valid();
        validate(&config).unwrap();
        assert_eq!(config["enabled"], false);
    }

    #[test]
    fn rejects_bad_values() {
        let mut config = valid();
        config["kelvin"] = json!(800.0);
        assert!(validate(&config).is_err());
        let mut config = valid();
        config["from"] = json!("25:00");
        assert!(validate(&config).is_err());
        let mut config = valid();
        config["extra"] = json!(1);
        assert!(validate(&config).is_err());
        let mut config = valid();
        config["enabled"] = json!(true);
        config["schedule"] = json!("sunset_sunrise");
        assert!(
            validate(&config).is_err(),
            "solar schedule needs coordinates"
        );
        config["latitude"] = json!(-23.5);
        config["longitude"] = json!(-46.6);
        validate(&config).unwrap();
    }

    #[test]
    fn save_then_load_round_trips_with_private_permissions() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("AstreaOS/typhon/night-shift.json");
        let mut config = valid();
        config["enabled"] = json!(true);
        config["schedule"] = json!("always");
        save(&path, &config).unwrap();
        assert_eq!(load(&path).unwrap(), config);
        let mode =
            std::os::unix::fs::PermissionsExt::mode(&fs::metadata(&path).unwrap().permissions());
        assert_eq!(mode & 0o777, 0o600);
    }
}
