//! Qt-free policy extracted from `DownloadStore`: validation, aggregation,
//! identity, ordering, and retained metadata accounting.
//!
//! The surrounding adapter is responsible for JSON parsing and emitting the
//! version-1 response objects. Input values intentionally retain JSON's basic
//! value kinds so malformed producer snapshots can be rejected here.

use std::cmp::Ordering;
use std::collections::BTreeMap;

pub const MAX_DOWNLOADS: usize = 4096;
pub const MAX_STORED_BYTES: usize = 1024 * 1024;
const MAX_SAFE_INTEGER: f64 = 9_007_199_254_740_991.0;

#[derive(Clone, Debug, PartialEq)]
pub enum InputValue {
    Null,
    Bool(bool),
    Number(f64),
    String(String),
    Array,
    Object,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Download {
    pub source: String,
    pub id: String,
    pub filename: String,
    pub state: String,
    pub received_bytes: u64,
    pub total_bytes: Option<u64>,
    pub progress: Option<f64>,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PolicyError {
    pub code: &'static str,
    pub message: &'static str,
}

#[derive(Clone, Debug, Default)]
pub struct DownloadStore {
    downloads: Vec<Download>,
    stored_bytes: usize,
}

impl DownloadStore {
    /// Validates and retains a complete producer snapshot, replacing the same
    /// `(source, id)` entry only when the new record fits the metadata budget.
    pub fn update(
        &mut self,
        snapshot: &BTreeMap<String, InputValue>,
    ) -> Result<Download, PolicyError> {
        let invalid = || {
            PolicyError {
            code: "invalid_download",
            message: "Expected source, id, filename, state, receivedBytes and totalBytes (nonnegative safe integers; totalBytes may be null)",
        }
        };
        let source = required_text(snapshot.get("source"), 128).ok_or_else(invalid)?;
        let id = required_text(snapshot.get("id"), 256).ok_or_else(invalid)?;
        let filename = required_text(snapshot.get("filename"), 4096).ok_or_else(invalid)?;
        let state = match snapshot.get("state") {
            Some(InputValue::String(value))
                if ["downloading", "paused", "completed", "cancelled", "failed"]
                    .contains(&value.as_str()) =>
            {
                value.clone()
            }
            _ => return Err(invalid()),
        };
        let received_bytes =
            required_safe_integer(snapshot.get("receivedBytes")).ok_or_else(invalid)?;
        let total_bytes = match snapshot.get("totalBytes") {
            Some(InputValue::Null) => None,
            value => Some(required_safe_integer(value).ok_or_else(invalid)?),
        };

        let progress = if state == "completed" {
            Some(1.0)
        } else {
            total_bytes
                .filter(|total| *total > 0)
                .map(|total| (received_bytes as f64 / total as f64).clamp(0.0, 1.0))
        };
        let download = Download {
            source,
            id,
            filename,
            state,
            received_bytes,
            total_bytes,
            progress,
        };

        let existing = self
            .downloads
            .iter()
            .position(|item| item.source == download.source && item.id == download.id);
        if existing.is_none() && self.downloads.len() >= MAX_DOWNLOADS {
            return Err(PolicyError {
                code: "capacity",
                message: "Remove retained downloads before adding another",
            });
        }
        let previous_bytes =
            existing.map_or(0, |index| serialized_item_len(&self.downloads[index]));
        let next_bytes = serialized_item_len(&download);
        if self.stored_bytes - previous_bytes + next_bytes > MAX_STORED_BYTES {
            return Err(PolicyError {
                code: "capacity",
                message: "Retained download metadata exceeds the 1 MiB limit",
            });
        }

        if let Some(index) = existing {
            self.downloads[index] = download.clone();
        } else {
            self.downloads.push(download.clone());
        }
        self.stored_bytes = self.stored_bytes - previous_bytes + next_bytes;
        Ok(download)
    }

    /// Returns entries in the same UTF-16 composite-key order as Qt's QMap.
    pub fn list(&self) -> Vec<Download> {
        let mut result = self.downloads.clone();
        result.sort_by(|left, right| identity_cmp(left, right));
        result
    }

    /// Removes an exact source/id pair and frees its serialized metadata budget.
    pub fn remove(&mut self, source: &str, id: &str) -> bool {
        let Some(index) = self
            .downloads
            .iter()
            .position(|item| item.source == source && item.id == id)
        else {
            return false;
        };
        self.stored_bytes -= serialized_item_len(&self.downloads[index]);
        self.downloads.remove(index);
        true
    }
}

fn required_text(value: Option<&InputValue>, max_utf16_units: usize) -> Option<String> {
    let InputValue::String(text) = value? else {
        return None;
    };
    if text.trim().is_empty()
        || text.contains('\0')
        || text.encode_utf16().count() > max_utf16_units
    {
        return None;
    }
    Some(text.clone())
}

fn required_safe_integer(value: Option<&InputValue>) -> Option<u64> {
    let InputValue::Number(number) = value? else {
        return None;
    };
    if !number.is_finite() || *number < 0.0 || *number > MAX_SAFE_INTEGER || number.fract() != 0.0 {
        return None;
    }
    Some(*number as u64)
}

fn identity_cmp(left: &Download, right: &Download) -> Ordering {
    let left_key = left
        .source
        .encode_utf16()
        .chain([0])
        .chain(left.id.encode_utf16());
    let right_key = right
        .source
        .encode_utf16()
        .chain([0])
        .chain(right.id.encode_utf16());
    left_key.cmp(right_key)
}

// QJsonDocument compact output counts a trailing newline for each retained
// object in DownloadStore's existing 1 MiB accounting rule.
fn serialized_item_len(item: &Download) -> usize {
    let mut bytes = 2; // braces
    let mut field = |key: &str, value_len: usize| {
        if bytes > 2 {
            bytes += 1; // comma
        }
        bytes += json_string_len(key) + 1 + value_len; // key + colon + value
    };
    field("filename", json_string_len(&item.filename));
    field("id", json_string_len(&item.id));
    field(
        "progress",
        item.progress.map_or(4, |value| value.to_string().len()),
    );
    field("receivedBytes", item.received_bytes.to_string().len());
    field("source", json_string_len(&item.source));
    field("state", json_string_len(&item.state));
    field(
        "totalBytes",
        item.total_bytes.map_or(4, |value| value.to_string().len()),
    );
    bytes + 1 // trailing newline included by the C++ accounting code
}

fn json_string_len(text: &str) -> usize {
    2 + text
        .chars()
        .map(|character| match character {
            '"' | '\\' | '\n' | '\r' | '\t' => 2,
            '\u{0008}' | '\u{000c}' => 2,
            value if value <= '\u{001f}' => 6,
            value => value.len_utf8(),
        })
        .sum::<usize>()
}

#[cfg(test)]
mod tests {
    use super::{Download, DownloadStore, InputValue, MAX_DOWNLOADS, MAX_STORED_BYTES};
    use std::collections::BTreeMap;

    fn snapshot(source: &str, id: &str) -> BTreeMap<String, InputValue> {
        BTreeMap::from([
            ("source".into(), InputValue::String(source.into())),
            ("id".into(), InputValue::String(id.into())),
            ("filename".into(), InputValue::String("arquivo.zip".into())),
            ("state".into(), InputValue::String("downloading".into())),
            ("receivedBytes".into(), InputValue::Number(62.0)),
            ("totalBytes".into(), InputValue::Number(100.0)),
        ])
    }

    #[test]
    fn update_aggregates_progress_and_keeps_producer_state() {
        let mut store = DownloadStore::default();
        let result = store.update(&snapshot("brave:default", "123")).unwrap();
        assert_eq!(
            result,
            Download {
                source: "brave:default".into(),
                id: "123".into(),
                filename: "arquivo.zip".into(),
                state: "downloading".into(),
                received_bytes: 62,
                total_bytes: Some(100),
                progress: Some(0.62),
            }
        );
    }

    #[test]
    fn nullable_zero_and_completed_totals_match_progress_contract() {
        let mut store = DownloadStore::default();
        let mut input = snapshot("zen:profile", "1");
        input.insert("totalBytes".into(), InputValue::Null);
        assert_eq!(store.update(&input).unwrap().progress, None);
        input.insert("totalBytes".into(), InputValue::Number(0.0));
        assert_eq!(store.update(&input).unwrap().progress, None);
        input.insert("state".into(), InputValue::String("completed".into()));
        assert_eq!(store.update(&input).unwrap().progress, Some(1.0));
    }

    #[test]
    fn invalid_replacement_is_atomic() {
        let mut store = DownloadStore::default();
        store.update(&snapshot("zen:profile", "1")).unwrap();
        let before = store.list();
        let mut invalid = snapshot("zen:profile", "1");
        invalid.insert("receivedBytes".into(), InputValue::Number(-1.0));
        assert_eq!(store.update(&invalid).unwrap_err().code, "invalid_download");
        assert_eq!(store.list(), before);
    }

    #[test]
    fn utf16_lengths_and_safe_integer_bounds_are_enforced() {
        let mut store = DownloadStore::default();
        let mut input = snapshot("s", "1");
        input.insert("source".into(), InputValue::String("😀".repeat(64)));
        assert!(store.update(&input).is_ok());
        input.insert("source".into(), InputValue::String("😀".repeat(65)));
        assert_eq!(store.update(&input).unwrap_err().code, "invalid_download");
        input.insert("source".into(), InputValue::String("s".into()));
        input.insert(
            "receivedBytes".into(),
            InputValue::Number(9_007_199_254_740_992.0),
        );
        assert_eq!(store.update(&input).unwrap_err().code, "invalid_download");
    }

    #[test]
    fn identities_are_source_scoped_and_removal_frees_capacity() {
        let mut store = DownloadStore::default();
        assert!(store.update(&snapshot("zen", "7")).is_ok());
        assert!(store.update(&snapshot("brave", "7")).is_ok());
        assert_eq!(store.list().len(), 2);
        assert!(store.remove("zen", "7"));
        assert!(!store.remove("zen", "7"));
        assert_eq!(store.list()[0].source, "brave");
    }

    #[test]
    fn retained_count_and_serialized_metadata_limits_are_bounded() {
        assert_eq!(MAX_DOWNLOADS, 4096);
        assert_eq!(MAX_STORED_BYTES, 1024 * 1024);
        let mut store = DownloadStore::default();
        for index in 0..MAX_DOWNLOADS {
            assert!(store.update(&snapshot("s", &index.to_string())).is_ok());
        }
        assert_eq!(
            store.update(&snapshot("s", "overflow")).unwrap_err().code,
            "capacity"
        );
    }
}
