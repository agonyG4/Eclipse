//! Client of the Shell-owned Paper control socket (static wallpapers). A
//! request is one line, `wallpaper <action> <json>`, answered by one JSON
//! line once the operation has completed.

use serde_json::{Map, Value, json};
use std::io::{BufRead, BufReader, Read, Write};
use std::os::unix::net::UnixStream;
use std::path::PathBuf;
use std::time::Duration;

const OPERATION_DEADLINE: Duration = Duration::from_secs(6);
const MAX_REQUEST_BYTES: usize = 4096;
const MAX_RESPONSE_BYTES: u64 = 1024 * 1024;
pub const FITS: &[&str] = &["cover", "contain", "stretch", "center", "tile"];

/// Matches astrea::sessionScopedName: a secondary Typhon session suffixes
/// per-user endpoints with the sanitized ASTREA_SESSION_INSTANCE.
pub fn session_scoped(base: &str) -> String {
    let instance: String = std::env::var("ASTREA_SESSION_INSTANCE")
        .unwrap_or_default()
        .trim()
        .chars()
        .map(|c| if c.is_alphanumeric() || c == '-' || c == '_' { c } else { '_' })
        .collect();
    if instance.is_empty() { base.to_owned() } else { format!("{base}-{instance}") }
}

pub fn runtime_dir() -> Option<PathBuf> {
    std::env::var_os("XDG_RUNTIME_DIR").map(PathBuf::from).filter(|path| path.is_absolute())
}

pub fn default_endpoint() -> Option<PathBuf> {
    if let Some(path) = std::env::var_os("ASTREA_PAPER_ENDPOINT") {
        return Some(PathBuf::from(path));
    }
    runtime_dir().map(|dir| dir.join("astrea-shell").join(format!("{}.sock", session_scoped("wallpaper"))))
}

pub struct PaperClient {
    endpoint: Option<PathBuf>,
}

impl PaperClient {
    pub fn new(endpoint: Option<PathBuf>) -> Self {
        Self { endpoint }
    }

    /// Sends one request. Transport and protocol failures are errors; a
    /// completed reply with `ok: false` is returned as an error message too.
    pub fn request(&self, action: &str, argument: Value) -> Result<Map<String, Value>, String> {
        let endpoint = self
            .endpoint
            .as_ref()
            .ok_or_else(|| String::from("The wallpaper service endpoint is unavailable."))?;
        let mut stream = UnixStream::connect(endpoint).map_err(|_| {
            String::from("Could not reach the Astrea wallpaper service. Is the shell running?")
        })?;
        stream.set_read_timeout(Some(OPERATION_DEADLINE)).ok();
        stream.set_write_timeout(Some(OPERATION_DEADLINE)).ok();
        let line = format!("wallpaper {action} {argument}\n");
        if line.len() > MAX_REQUEST_BYTES {
            return Err(String::from("The wallpaper request is too large."));
        }
        stream
            .write_all(line.as_bytes())
            .map_err(|_| String::from("The wallpaper request was rejected."))?;
        let mut reply = String::new();
        BufReader::new(stream.take(MAX_RESPONSE_BYTES))
            .read_line(&mut reply)
            .map_err(|_| String::from("The wallpaper service did not answer in time."))?;
        if !reply.ends_with('\n') {
            return Err(String::from("The wallpaper service reply was incomplete."));
        }
        let Ok(Value::Object(object)) = serde_json::from_str::<Value>(&reply) else {
            return Err(String::from("The wallpaper service returned invalid data."));
        };
        if object.get("ok").and_then(Value::as_bool) != Some(true) {
            let message = object
                .get("message")
                .and_then(Value::as_str)
                .unwrap_or("The wallpaper request failed.");
            return Err(message.to_owned());
        }
        Ok(object)
    }

    pub fn list(&self) -> Result<Map<String, Value>, String> {
        self.request("list", json!({}))
    }

    pub fn select(&self, id: &str, fit: &str) -> Result<Map<String, Value>, String> {
        self.request("set", json!({"id": id, "fit": fit, "kind": "image", "scope": "global"}))
    }

    pub fn add(&self, path: &str, display_name: &str) -> Result<Map<String, Value>, String> {
        self.request("add", json!({"path": path, "displayName": display_name}))
    }

    pub fn remove(&self, id: &str) -> Result<Map<String, Value>, String> {
        self.request("remove", json!({"id": id}))
    }
}

pub fn is_managed_user_id(id: &str) -> bool {
    id.strip_prefix("astrea://wallpaper/user/").is_some_and(|hash| {
        hash.len() == 64 && hash.bytes().all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b))
    })
}

/// A local file preview URL for QML, or empty. Resources in another
/// process (qrc) and remote URLs cannot be shown here.
pub fn preview_url(source: &str) -> String {
    let source = source.trim();
    if source.starts_with('/') {
        return file_url(source);
    }
    if let Some(rest) = source.strip_prefix("file://") {
        return file_url(rest);
    }
    String::new()
}

pub fn file_url(path: &str) -> String {
    let mut url = String::from("file://");
    for byte in path.bytes() {
        match byte {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'/' | b'-' | b'_' | b'.' | b'~' => {
                url.push(byte as char)
            }
            _ => url.push_str(&format!("%{byte:02X}")),
        }
    }
    url
}

/// Paper library entries projected to the app's common item shape.
pub fn project_library(response: &Map<String, Value>) -> (Vec<Value>, String, String) {
    let snapshot = response.get("snapshot").cloned().unwrap_or_default();
    let effective_id = snapshot["effective"]["logicalId"].as_str().unwrap_or_default().to_owned();
    let configured_id = snapshot["configured"]["logicalId"].as_str().unwrap_or_default().to_owned();
    let fit = snapshot["configured"]["fit"]
        .as_str()
        .or_else(|| snapshot["effective"]["fit"].as_str())
        .filter(|fit| FITS.contains(fit))
        .unwrap_or("cover")
        .to_owned();
    let items = response
        .get("wallpapers")
        .and_then(Value::as_array)
        .map(|entries| {
            entries
                .iter()
                .filter_map(|entry| {
                    let id = entry["logicalId"].as_str().filter(|id| !id.is_empty())?;
                    let preview = [&entry["previewSource"], &entry["resolvedSource"], &entry["source"]]
                        .iter()
                        .filter_map(|value| value.as_str())
                        .map(preview_url)
                        .find(|url| !url.is_empty())
                        .unwrap_or_default();
                    let origin = entry["origin"].as_str().unwrap_or_default().to_lowercase();
                    let managed = origin == "user" && is_managed_user_id(id);
                    let name = entry["displayName"].as_str().filter(|name| !name.trim().is_empty());
                    Some(json!({
                        "key": format!("paper:{id}"),
                        "source": "paper",
                        "id": id,
                        "name": name.unwrap_or("Wallpaper"),
                        "preview": preview,
                        "type": "image",
                        "kind": entry["kind"].as_str().unwrap_or("image"),
                        "origin": origin,
                        "removable": managed && id != effective_id && id != configured_id,
                    }))
                })
                .collect()
        })
        .unwrap_or_default();
    (items, effective_id, fit)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn file_urls_are_percent_encoded() {
        assert_eq!(file_url("/a b/ç.png"), "file:///a%20b/%C3%A7.png");
        assert_eq!(preview_url(":/assets/default.jpg"), "");
        assert_eq!(preview_url("file:///x.png"), "file:///x.png");
    }

    #[test]
    fn managed_ids_are_exact() {
        let id = format!("astrea://wallpaper/user/{}", "a".repeat(64));
        assert!(is_managed_user_id(&id));
        assert!(!is_managed_user_id(&id.replace('a', "A")));
        assert!(!is_managed_user_id("astrea://wallpaper/system/x"));
    }

    #[test]
    fn projects_library_and_current_fit() {
        let user = format!("astrea://wallpaper/user/{}", "b".repeat(64));
        let response = json!({
            "ok": true,
            "snapshot": {"effective": {"logicalId": "sys", "fit": "contain"}, "configured": null},
            "wallpapers": [
                {"logicalId": "sys", "displayName": "Default", "origin": "system", "source": "/w/a.jpg"},
                {"logicalId": user, "displayName": "", "origin": "user", "previewSource": "/w/b.jpg"},
                {"displayName": "no id"}
            ]
        });
        let (items, effective, fit) = project_library(response.as_object().unwrap());
        assert_eq!(effective, "sys");
        assert_eq!(fit, "contain");
        assert_eq!(items.len(), 2);
        assert_eq!(items[0]["removable"], false);
        assert_eq!(items[1]["removable"], true);
        assert_eq!(items[1]["name"], "Wallpaper");
        assert_eq!(items[1]["preview"], "file:///w/b.jpg");
    }
}
