//! Freedesktop desktop-entry parsing, with Qt projection at the ABI boundary.
use core::{ffi::c_void, slice};
use std::collections::{BTreeMap, HashSet};

const MAX_ACTIONS: usize = 64;
const MAX_ACTION_FIELD: usize = 4096;

#[derive(Default)]
struct Action {
    strings: BTreeMap<String, String>,
}
#[derive(Default)]
struct Record {
    strings: BTreeMap<String, String>,
    lists: BTreeMap<String, Vec<String>>,
    actions: Vec<(String, Action)>,
}

fn trimmed(s: &str) -> &str {
    s.trim_matches(|ch: char| matches!(ch as u32, 0x0009..=0x000d | 0x0020 | 0x0085 | 0x00a0 | 0x1680 | 0x2000..=0x200a | 0x2028 | 0x2029 | 0x202f | 0x205f | 0x3000))
}

fn escape(ch: char, list: bool) -> Option<char> {
    match ch {
        's' => Some(' '),
        'n' => Some('\n'),
        't' => Some('\t'),
        'r' => Some('\r'),
        '\\' => Some('\\'),
        ';' if list => Some(';'),
        _ => None,
    }
}

fn decode(s: &str, list: bool) -> Vec<String> {
    let mut values = Vec::new();
    let mut current = String::with_capacity(s.len());
    let mut chars = s.chars();
    while let Some(ch) = chars.next() {
        match ch {
            '\\' => match chars.next() {
                Some(ch) => match escape(ch, list) {
                    Some(value) => current.push(value),
                    None => {
                        current.push('\\');
                        current.push(ch);
                    }
                },
                None => current.push('\\'),
            },
            ';' if list => {
                let item = trimmed(&current);
                if !item.is_empty() {
                    values.push(item.to_owned());
                }
                current.clear();
            }
            _ => current.push(ch),
        }
    }
    if list {
        let item = trimmed(&current);
        if !item.is_empty() {
            values.push(item.to_owned());
        }
    } else {
        values.push(current);
    }
    values
}

fn string(s: &str) -> String {
    decode(s, false).pop().unwrap_or_default()
}
fn locale<'a>(key: &'a str, base: &str) -> Option<&'a str> {
    key.strip_prefix(base)?.strip_prefix('[')?.strip_suffix(']')
}

fn parse(text: &str) -> Option<Record> {
    let mut record = Record::default();
    let mut actions = BTreeMap::<String, Action>::new();
    let mut declared = Vec::new();
    let mut section = false;
    let mut action_group: Option<String> = None;
    let mut type_seen = false;
    for raw in text.split('\n') {
        let line = trimmed(raw);
        if line.starts_with('[') && line.ends_with(']') {
            section = line == "[Desktop Entry]";
            action_group = line
                .strip_prefix("[Desktop Action ")
                .and_then(|s| s.strip_suffix(']'))
                .map(trimmed)
                .filter(|id| !id.is_empty() && id.encode_utf16().count() <= MAX_ACTION_FIELD)
                .map(str::to_owned);
            if let Some(id) = &action_group {
                actions.insert(id.clone(), Action::default());
            }
            continue;
        }
        if (!section && action_group.is_none()) || line.is_empty() || line.starts_with('#') {
            continue;
        }
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        if key.is_empty() {
            continue;
        }
        let key = trimmed(key);
        let value = trimmed(value);
        if let Some(id) = &action_group {
            let value = string(value);
            if value.encode_utf16().count() <= MAX_ACTION_FIELD
                && (matches!(key, "Name" | "Icon" | "Exec") || locale(key, "Name").is_some())
            {
                if let Some(action) = actions.get_mut(id) {
                    action.strings.insert(key.to_owned(), value);
                }
            }
            continue;
        }
        match key {
            "Type" => {
                type_seen = true;
                if string(value) != "Application" {
                    return None;
                }
            }
            "Actions" => declared = decode(value, true),
            "Keywords" | "Categories" | "OnlyShowIn" | "NotShowIn" => {
                record.lists.insert(key.to_owned(), decode(value, true));
            }
            "Terminal" | "NoDisplay" | "Hidden" => {
                record.strings.insert(
                    key.to_owned(),
                    if value.eq_ignore_ascii_case("true") {
                        "true"
                    } else {
                        "false"
                    }
                    .to_owned(),
                );
            }
            "Name" | "GenericName" | "Comment" | "Icon" | "Exec" | "TryExec" | "StartupWMClass" => {
                record.strings.insert(key.to_owned(), string(value));
            }
            _ if locale(key, "Keywords").is_some() => {
                record.lists.insert(key.to_owned(), decode(value, true));
            }
            _ if ["Name", "GenericName", "Comment"]
                .iter()
                .any(|base| locale(key, base).is_some()) =>
            {
                record.strings.insert(key.to_owned(), string(value));
            }
            _ => {}
        }
    }
    if !type_seen || record.strings.get("Name").is_none_or(String::is_empty) {
        return None;
    }
    let mut seen = HashSet::new();
    for id in declared {
        if !seen.insert(id.clone()) {
            continue;
        }
        let Some(action) = actions.remove(&id) else {
            continue;
        };
        if action.strings.get("Name").is_none_or(String::is_empty)
            || action.strings.get("Exec").is_none_or(String::is_empty)
        {
            continue;
        }
        record.actions.push((id, action));
        if record.actions.len() >= MAX_ACTIONS {
            break;
        }
    }
    Some(record)
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Utf8 {
    data: *const u8,
    size: usize,
}
impl Utf8 {
    fn view(s: &str) -> Self {
        Self {
            data: s.as_ptr(),
            size: s.len(),
        }
    }
}

// Event codes: scalar, list start, list value, action start, action scalar.
type Emit = extern "C" fn(*mut c_void, u8, Utf8, Utf8);

/// # Safety
/// The input is readable UTF-16 for this call. The callback copies each
/// borrowed UTF-8 view synchronously; it must not unwind across the ABI.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_parse_desktop_entry(
    data: *const u16,
    size: usize,
    emit: Emit,
    ctx: *mut c_void,
) -> bool {
    if data.is_null() || size == 0 || size > isize::MAX as usize / 2 {
        return false;
    }
    let units = unsafe { slice::from_raw_parts(data, size) };
    let text = String::from_utf16_lossy(units);
    let Some(record) = parse(&text) else {
        return false;
    };
    for (key, value) in &record.strings {
        emit(ctx, 0, Utf8::view(key), Utf8::view(value));
    }
    for (key, list) in &record.lists {
        emit(ctx, 1, Utf8::view(key), Utf8::view(""));
        for value in list {
            emit(ctx, 2, Utf8::view(key), Utf8::view(value));
        }
    }
    for (id, action) in &record.actions {
        emit(ctx, 3, Utf8::view(id), Utf8::view(""));
        for (key, value) in &action.strings {
            emit(ctx, 4, Utf8::view(key), Utf8::view(value));
        }
    }
    true
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn escaped_localized_and_ordered_actions() {
        let r = parse("[Desktop Entry]\nType=Application\nName=App\\sName\nName[pt_BR]=Aplicativo\nKeywords=one\\;two;three;\nActions=Second;First;Second;Missing;\n[Desktop Action First]\nName=First\nExec=app first\n[Desktop Action Second]\nName=Second\nExec=app second\n").unwrap();
        assert_eq!(r.strings["Name"], "App Name");
        assert_eq!(r.strings["Name[pt_BR]"], "Aplicativo");
        assert_eq!(r.lists["Keywords"], ["one;two", "three"]);
        assert_eq!(
            r.actions
                .iter()
                .map(|(id, _)| id.as_str())
                .collect::<Vec<_>>(),
            ["Second", "First"]
        );
    }
    #[test]
    fn rejects_non_application_and_missing_name() {
        assert!(parse("[Desktop Entry]\nType=Link\nName=App").is_none());
        assert!(parse("[Desktop Entry]\nType=Application").is_none());
    }
    #[test]
    fn preserves_unknown_escapes_and_replaces_duplicate_groups() {
        let r = parse("[Desktop Entry]\nType=Application\nName=app\\q\nActions=One;\n[Desktop Action One]\nName=Old\nExec=old\n[Desktop Action One]\nName=New\nExec=new").unwrap();
        assert_eq!(r.strings["Name"], "app\\q");
        assert_eq!(r.actions[0].1.strings["Exec"], "new");
    }
}
