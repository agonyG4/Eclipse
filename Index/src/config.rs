//! What gets indexed: roots, exclusions and content limits.
//!
//! Read from `$XDG_CONFIG_HOME/astrea/index.toml` (all keys optional):
//!
//! ```toml
//! roots = ["~"]                       # folders to index
//! exclude = ["Games", "~/Downloads/iso"] # a bare name excludes that name anywhere,
//!                                     # a path (with / or ~) excludes that subtree
//! index_hidden = false                # dot files and folders
//! content = true                      # index text inside documents
//! ```
//!
//! Like Spotlight, a folder whose name ends in `.noindex` or that contains a
//! `.metadata_never_index` file is skipped, and so is a folder holding a
//! `CACHEDIR.TAG` (the cache directory convention Cargo and others follow).
use std::path::{Path, PathBuf};

use serde::Deserialize;

/// Folder names never worth indexing: dependencies and build output.
pub const DEFAULT_EXCLUDED_NAMES: &[&str] = &[
    "node_modules",
    "target",
    "build",
    "__pycache__",
    "venv",
    "site-packages",
    "lost+found",
];

#[derive(Clone, Debug)]
pub struct Config {
    pub roots: Vec<PathBuf>,
    pub exclude_names: Vec<String>,
    pub exclude_paths: Vec<PathBuf>,
    pub index_hidden: bool,
    pub content: bool,
    /// Text kept per file for the content index.
    pub max_content_bytes: usize,
    /// Files larger than this get metadata only.
    pub max_extract_file_bytes: u64,
}

#[derive(Debug, Default, Deserialize)]
#[serde(default, deny_unknown_fields)]
struct FileConfig {
    roots: Option<Vec<String>>,
    exclude: Option<Vec<String>>,
    index_hidden: Option<bool>,
    content: Option<bool>,
    max_content_kib: Option<usize>,
    max_extract_file_mib: Option<u64>,
}

pub fn home_dir() -> PathBuf {
    std::env::var_os("HOME")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from("/"))
}

fn xdg_dir(variable: &str, fallback: &str) -> PathBuf {
    match std::env::var_os(variable) {
        Some(dir) if Path::new(&dir).is_absolute() => PathBuf::from(dir),
        _ => home_dir().join(fallback),
    }
}

pub fn default_config_path() -> PathBuf {
    xdg_dir("XDG_CONFIG_HOME", ".config").join("astrea/index.toml")
}

pub fn default_database_path() -> PathBuf {
    xdg_dir("XDG_STATE_HOME", ".local/state").join("AstreaOS/index.sqlite")
}

/// `~` and `~/x` relative to `home`; other relative paths too.
pub fn expand(path: &str, home: &Path) -> PathBuf {
    let path = path.trim();
    if path == "~" {
        home.to_path_buf()
    } else if let Some(rest) = path.strip_prefix("~/") {
        home.join(rest)
    } else if Path::new(path).is_absolute() {
        PathBuf::from(path)
    } else {
        home.join(path)
    }
}

impl Default for Config {
    fn default() -> Self {
        Self::with_roots(vec![home_dir()])
    }
}

impl Config {
    pub fn with_roots(roots: Vec<PathBuf>) -> Self {
        Self {
            roots,
            exclude_names: DEFAULT_EXCLUDED_NAMES
                .iter()
                .map(|name| (*name).to_owned())
                .collect(),
            exclude_paths: Vec::new(),
            index_hidden: false,
            content: true,
            max_content_bytes: 256 * 1024,
            max_extract_file_bytes: 128 * 1024 * 1024,
        }
    }

    /// The defaults with whatever the file sets; a missing file is the defaults.
    pub fn load(path: &Path) -> Result<Self, String> {
        let text = match std::fs::read_to_string(path) {
            Ok(text) => text,
            Err(error) if error.kind() == std::io::ErrorKind::NotFound => {
                return Ok(Self::default());
            }
            Err(error) => return Err(format!("{}: {error}", path.display())),
        };
        Self::parse(&text, &home_dir()).map_err(|error| format!("{}: {error}", path.display()))
    }

    pub fn parse(text: &str, home: &Path) -> Result<Self, String> {
        let file: FileConfig = toml::from_str(text).map_err(|error| error.to_string())?;
        let mut config = Self::with_roots(vec![home.to_path_buf()]);
        if let Some(roots) = file.roots {
            config.roots = roots.iter().map(|root| expand(root, home)).collect();
        }
        for entry in file.exclude.unwrap_or_default() {
            if entry.contains('/') || entry.starts_with('~') {
                config.exclude_paths.push(expand(&entry, home));
            } else if !entry.trim().is_empty() {
                config.exclude_names.push(entry.trim().to_owned());
            }
        }
        if let Some(hidden) = file.index_hidden {
            config.index_hidden = hidden;
        }
        if let Some(content) = file.content {
            config.content = content;
        }
        if let Some(kib) = file.max_content_kib {
            config.max_content_bytes = kib.clamp(4, 16 * 1024) * 1024;
        }
        if let Some(mib) = file.max_extract_file_mib {
            config.max_extract_file_bytes = mib.max(1) * 1024 * 1024;
        }
        Ok(config)
    }

    /// Whether an entry is left out by its name or path (not by its contents).
    pub fn excluded(&self, path: &Path, name: &str, is_dir: bool) -> bool {
        if !self.index_hidden && name.starts_with('.') {
            return true;
        }
        if is_dir && name.ends_with(".noindex") {
            return true;
        }
        if self.exclude_names.iter().any(|excluded| excluded == name) {
            return true;
        }
        self.exclude_paths
            .iter()
            .any(|excluded| path.starts_with(excluded))
    }

    /// A folder that asks not to be indexed by what it holds.
    pub fn opted_out(dir: &Path) -> bool {
        dir.join(".metadata_never_index").exists() || dir.join("CACHEDIR.TAG").exists()
    }

    /// The root `path` is under, if any.
    pub fn root_of(&self, path: &Path) -> Option<&Path> {
        self.roots
            .iter()
            .map(PathBuf::as_path)
            .filter(|root| path.starts_with(root))
            .max_by_key(|root| root.as_os_str().len())
    }

    /// Whether `path` would be indexed, checking every component below its root.
    pub fn covers(&self, path: &Path) -> bool {
        let Some(root) = self.root_of(path) else {
            return false;
        };
        let Ok(relative) = path.strip_prefix(root) else {
            return false;
        };
        let mut current = root.to_path_buf();
        let components: Vec<_> = relative.components().collect();
        for (index, component) in components.iter().enumerate() {
            current.push(component);
            let name = component.as_os_str().to_string_lossy();
            let is_dir = index + 1 < components.len() || current.is_dir();
            if self.excluded(&current, &name, is_dir) {
                return false;
            }
        }
        true
    }
}

/// The user-facing settings in `index.toml`, as the settings UI edits them.
/// Paths under the home folder are written as `~/...`.
#[derive(Clone, Debug, PartialEq)]
pub struct Settings {
    pub roots: Vec<String>,
    /// User exclusions: bare names and paths (the built-in names are separate).
    pub exclude: Vec<String>,
    pub index_hidden: bool,
    pub content: bool,
}

/// A change to some of the settings; `None` keeps the current value.
#[derive(Clone, Debug, Default)]
pub struct SettingsUpdate {
    pub roots: Option<Vec<String>>,
    pub exclude: Option<Vec<String>>,
    pub index_hidden: Option<bool>,
    pub content: Option<bool>,
}

/// `~` and `~/x` for paths in `home`; other entries unchanged.
pub fn abbreviate(entry: &str, home: &Path) -> String {
    let entry = entry.trim();
    let trimmed = entry.trim_end_matches('/');
    let path = Path::new(trimmed);
    if !path.is_absolute() {
        return entry.to_owned();
    }
    match path.strip_prefix(home) {
        Ok(rest) if rest.as_os_str().is_empty() => "~".to_owned(),
        Ok(rest) => format!("~/{}", rest.display()),
        Err(_) => trimmed.to_owned(),
    }
}

fn read_table(path: &Path) -> Result<toml::Table, String> {
    match std::fs::read_to_string(path) {
        Ok(text) => text
            .parse::<toml::Table>()
            .map_err(|error| format!("{}: {error}", path.display())),
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => Ok(toml::Table::new()),
        Err(error) => Err(format!("{}: {error}", path.display())),
    }
}

fn strings(table: &toml::Table, key: &str) -> Option<Vec<String>> {
    table.get(key)?.as_array().map(|values| {
        values
            .iter()
            .filter_map(|value| value.as_str().map(str::to_owned))
            .collect()
    })
}

impl Settings {
    pub fn read(path: &Path, home: &Path) -> Result<Self, String> {
        let table = read_table(path)?;
        Ok(Self {
            roots: strings(&table, "roots")
                .unwrap_or_else(|| vec!["~".to_owned()])
                .iter()
                .map(|root| abbreviate(root, home))
                .collect(),
            exclude: strings(&table, "exclude").unwrap_or_default(),
            index_hidden: table
                .get("index_hidden")
                .and_then(toml::Value::as_bool)
                .unwrap_or(false),
            content: table
                .get("content")
                .and_then(toml::Value::as_bool)
                .unwrap_or(true),
        })
    }

    /// Applies `update` to the file, keeping its other keys. The result must
    /// parse as a valid configuration; it replaces the file atomically.
    pub fn write(path: &Path, home: &Path, update: &SettingsUpdate) -> Result<Self, String> {
        let mut table = read_table(path)?;
        let list = |entries: &[String]| {
            let mut seen = Vec::<String>::new();
            for entry in entries.iter().map(|entry| abbreviate(entry, home)) {
                if !entry.is_empty() && !seen.contains(&entry) {
                    seen.push(entry);
                }
            }
            toml::Value::Array(seen.into_iter().map(toml::Value::String).collect())
        };
        if let Some(roots) = &update.roots {
            if roots.iter().all(|root| root.trim().is_empty()) {
                return Err("at least one folder must be indexed".into());
            }
            table.insert("roots".into(), list(roots));
        }
        if let Some(exclude) = &update.exclude {
            table.insert("exclude".into(), list(exclude));
        }
        if let Some(hidden) = update.index_hidden {
            table.insert("index_hidden".into(), toml::Value::Boolean(hidden));
        }
        if let Some(content) = update.content {
            table.insert("content".into(), toml::Value::Boolean(content));
        }
        let text = toml::to_string(&table).map_err(|error| error.to_string())?;
        Config::parse(&text, home)?;
        if let Some(parent) = path.parent() {
            std::fs::create_dir_all(parent)
                .map_err(|error| format!("{}: {error}", parent.display()))?;
        }
        let staging = path.with_extension("toml.new");
        std::fs::write(&staging, text)
            .and_then(|()| std::fs::rename(&staging, path))
            .map_err(|error| format!("{}: {error}", path.display()))?;
        Self::read(path, home)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn settings_round_trip_keeps_other_keys() {
        let dir =
            std::env::temp_dir().join(format!("astrea-index-settings-{}", std::process::id()));
        let path = dir.join("astrea/index.toml");
        let home = Path::new("/home/u");
        let defaults = Settings::read(&path, home).unwrap();
        assert_eq!(defaults.roots, ["~"]);
        assert!(defaults.content && !defaults.index_hidden && defaults.exclude.is_empty());

        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(&path, "max_content_kib = 64\n").unwrap();
        let written = Settings::write(
            &path,
            home,
            &SettingsUpdate {
                exclude: Some(vec![
                    "/home/u/Games/".into(),
                    "Steam".into(),
                    "~/Games".into(),
                ]),
                content: Some(false),
                ..Default::default()
            },
        )
        .unwrap();
        assert_eq!(written.exclude, ["~/Games", "Steam"]);
        assert!(!written.content);
        let config = Config::load(&path).unwrap();
        assert_eq!(config.max_content_bytes, 64 * 1024);
        assert!(!config.content);

        let refused = SettingsUpdate {
            roots: Some(vec![]),
            ..Default::default()
        };
        assert!(Settings::write(&path, home, &refused).is_err());
        assert_eq!(Settings::read(&path, home).unwrap(), written);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn parses_roots_and_exclusions() {
        let home = Path::new("/home/u");
        let config = Config::parse(
            "roots = [\"~\", \"/mnt/data\"]\nexclude = [\"Games\", \"~/Downloads/iso\"]\ncontent = false\n",
            home,
        )
        .unwrap();
        assert_eq!(
            config.roots,
            [PathBuf::from("/home/u"), PathBuf::from("/mnt/data")]
        );
        assert!(config.exclude_names.contains(&"Games".to_owned()));
        assert_eq!(
            config.exclude_paths,
            [PathBuf::from("/home/u/Downloads/iso")]
        );
        assert!(!config.content);
        assert!(Config::parse("bogus = 1", home).is_err());
    }

    #[test]
    fn excludes_hidden_dependencies_noindex_and_paths() {
        let mut config = Config::with_roots(vec![PathBuf::from("/home/u")]);
        config.exclude_paths.push(PathBuf::from("/home/u/Secret"));
        assert!(config.excluded(Path::new("/home/u/.cache"), ".cache", true));
        assert!(config.excluded(Path::new("/home/u/p/node_modules"), "node_modules", true));
        assert!(config.excluded(Path::new("/home/u/Photos.noindex"), "Photos.noindex", true));
        assert!(config.excluded(Path::new("/home/u/Secret/a.txt"), "a.txt", false));
        assert!(!config.excluded(Path::new("/home/u/Documents"), "Documents", true));
        assert!(config.covers(Path::new("/home/u/Documents/a.txt")));
        assert!(!config.covers(Path::new("/home/u/.config/a.txt")));
        assert!(!config.covers(Path::new("/etc/passwd")));
    }
}
