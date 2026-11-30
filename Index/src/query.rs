//! The search language: free words plus Spotlight-style filters.
//!
//! ```text
//! budget 2026                 words in the name, title, tags or contents
//! "annual report"             an exact phrase
//! kind:pdf kind:imagem        kinds (English or Portuguese, see kind::kinds_for)
//! ext:png                     extension
//! name:invoice                a word that must be in the name
//! in:~/Documents              under a folder
//! date:today | modified:week  modified today/yesterday/this week/month/year,
//! modified:>2026-01-01        or before/after a day, month or year
//! created:<2025               same, on the creation date
//! size:>10mb  size:<500k      size bounds
//! tag:red                     a tag (user.xdg.tags)
//! ```
use std::path::Path;

use crate::kind;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Query {
    /// Words that may match the name, title, tags or contents.
    pub words: Vec<String>,
    /// Quoted phrases, matched the same way.
    pub phrases: Vec<String>,
    /// Words that must be in the name.
    pub name_words: Vec<String>,
    pub kinds: Vec<&'static str>,
    pub extensions: Vec<String>,
    pub folders: Vec<String>,
    pub tags: Vec<String>,
    pub modified_after: Option<i64>,
    pub modified_before: Option<i64>,
    pub created_after: Option<i64>,
    pub created_before: Option<i64>,
    pub size_min: Option<i64>,
    pub size_max: Option<i64>,
}

impl Query {
    /// Text that matches names and contents.
    pub fn has_text(&self) -> bool {
        !self.words.is_empty() || !self.phrases.is_empty() || !self.name_words.is_empty()
    }

    pub fn is_empty(&self) -> bool {
        *self == Query::default()
    }
}

/// Seconds since the epoch of local midnight `days_back` days before `now`.
pub fn local_day_start(now: i64, days_back: i64) -> i64 {
    let time = now as libc::time_t;
    let mut parts: libc::tm = unsafe { std::mem::zeroed() };
    // SAFETY: localtime_r and mktime only touch the tm we pass.
    unsafe {
        libc::localtime_r(&time, &mut parts);
        parts.tm_sec = 0;
        parts.tm_min = 0;
        parts.tm_hour = 0;
        parts.tm_mday -= days_back as libc::c_int;
        parts.tm_isdst = -1;
        libc::mktime(&mut parts) as i64
    }
}

fn local_date(year: i32, month: i32, day: i32) -> Option<i64> {
    if !(1..=12).contains(&month) || !(1..=31).contains(&day) {
        return None;
    }
    let mut parts: libc::tm = unsafe { std::mem::zeroed() };
    parts.tm_year = year - 1900;
    parts.tm_mon = month - 1;
    parts.tm_mday = day;
    parts.tm_isdst = -1;
    // SAFETY: mktime only touches the tm we pass.
    let time = unsafe { libc::mktime(&mut parts) };
    (time != -1).then_some(time as i64)
}

/// [start, end) of a date word: today, yesterday, week, month, year (also in
/// Portuguese), YYYY, YYYY-MM or YYYY-MM-DD.
fn date_range(word: &str, now: i64) -> Option<(i64, i64)> {
    let today = local_day_start(now, 0);
    let far = i64::MAX / 2;
    match word {
        "today" | "hoje" => return Some((today, far)),
        "yesterday" | "ontem" => return Some((local_day_start(now, 1), today)),
        "week" | "semana" => return Some((local_day_start(now, 7), far)),
        "month" | "mes" | "mês" => return Some((local_day_start(now, 30), far)),
        "year" | "ano" => return Some((local_day_start(now, 365), far)),
        _ => {}
    }
    let parts: Vec<&str> = word.split('-').collect();
    let numbers: Option<Vec<i32>> = parts.iter().map(|part| part.parse().ok()).collect();
    match numbers?.as_slice() {
        [year] if *year > 1900 => Some((local_date(*year, 1, 1)?, local_date(*year + 1, 1, 1)?)),
        [year, month] => {
            let (next_year, next_month) = if *month == 12 {
                (*year + 1, 1)
            } else {
                (*year, *month + 1)
            };
            Some((
                local_date(*year, *month, 1)?,
                local_date(next_year, next_month, 1)?,
            ))
        }
        [year, month, day] => {
            let start = local_date(*year, *month, *day)?;
            Some((start, start + 86_400))
        }
        _ => None,
    }
}

/// Applies `value` (">x", "<x" or "x") to an (after, before) pair.
fn apply_date(value: &str, now: i64, after: &mut Option<i64>, before: &mut Option<i64>) -> bool {
    let (op, word) = match value.chars().next() {
        Some(op @ ('>' | '<')) => (Some(op), &value[1..]),
        _ => (None, value),
    };
    let Some((start, end)) = date_range(&word.to_lowercase(), now) else {
        return false;
    };
    match op {
        Some('>') => *after = Some(start),
        Some('<') => *before = Some(start),
        _ => {
            *after = Some(start);
            *before = Some(end);
        }
    }
    true
}

fn parse_size(text: &str) -> Option<i64> {
    let text = text.trim().to_lowercase();
    let split = text
        .find(|c: char| !(c.is_ascii_digit() || c == '.'))
        .unwrap_or(text.len());
    let number: f64 = text[..split].parse().ok()?;
    let multiplier = match text[split..].trim_end_matches('b') {
        "" => 1.0,
        "k" => 1024.0,
        "m" => 1024.0 * 1024.0,
        "g" => 1024.0 * 1024.0 * 1024.0,
        "t" => 1024.0 * 1024.0 * 1024.0 * 1024.0,
        _ => return None,
    };
    Some((number * multiplier) as i64)
}

/// Splits on whitespace, keeping "quoted phrases" (and key:"quoted values")
/// together. Quoted pieces come back with their quotes.
fn tokens(input: &str) -> Vec<String> {
    let mut out = Vec::new();
    let mut current = String::new();
    let mut quoted = false;
    for c in input.chars() {
        if c == '"' {
            quoted = !quoted;
            current.push(c);
        } else if c.is_whitespace() && !quoted {
            if !current.is_empty() {
                out.push(std::mem::take(&mut current));
            }
        } else {
            current.push(c);
        }
    }
    if !current.is_empty() {
        out.push(current);
    }
    out
}

fn unquote(text: &str) -> &str {
    text.trim_matches('"')
}

pub fn parse(input: &str, now: i64, home: &Path) -> Query {
    let mut query = Query::default();
    for token in tokens(input) {
        if token.starts_with('"') {
            let phrase = unquote(&token).trim();
            if !phrase.is_empty() {
                query.phrases.push(phrase.to_owned());
            }
            continue;
        }
        let handled = match token.split_once(':') {
            Some((key, value)) if !value.is_empty() => {
                let value = unquote(value);
                match key.to_lowercase().as_str() {
                    "kind" | "type" | "tipo" => {
                        let kinds = kind::kinds_for(value);
                        for kind in kinds {
                            if !query.kinds.contains(kind) {
                                query.kinds.push(kind);
                            }
                        }
                        !kinds.is_empty()
                    }
                    "ext" | "extension" => {
                        query
                            .extensions
                            .push(value.trim_start_matches('.').to_lowercase());
                        true
                    }
                    "name" | "nome" => {
                        query.name_words.push(value.to_owned());
                        true
                    }
                    "in" | "em" | "path" => {
                        let folder = crate::config::expand(value, home);
                        query
                            .folders
                            .push(folder.to_string_lossy().trim_end_matches('/').to_owned());
                        true
                    }
                    "tag" => {
                        query.tags.push(value.to_lowercase());
                        true
                    }
                    "date" | "data" | "modified" | "modificado" => apply_date(
                        value,
                        now,
                        &mut query.modified_after,
                        &mut query.modified_before,
                    ),
                    "created" | "criado" => apply_date(
                        value,
                        now,
                        &mut query.created_after,
                        &mut query.created_before,
                    ),
                    "size" | "tamanho" => {
                        if let Some(bound) = value.strip_prefix('>') {
                            query.size_min = parse_size(bound);
                            query.size_min.is_some()
                        } else if let Some(bound) = value.strip_prefix('<') {
                            query.size_max = parse_size(bound);
                            query.size_max.is_some()
                        } else {
                            false
                        }
                    }
                    _ => false,
                }
            }
            _ => false,
        };
        if !handled {
            query.words.push(token);
        }
    }
    query
}

#[cfg(test)]
mod tests {
    use super::*;

    const NOW: i64 = 1_790_000_000; // 2026-09-21

    fn q(input: &str) -> Query {
        parse(input, NOW, Path::new("/home/u"))
    }

    #[test]
    fn words_phrases_and_filters() {
        let query = q("budget \"annual report\" kind:pdf ext:.PNG in:~/Docs tag:Red name:inv");
        assert_eq!(query.words, ["budget"]);
        assert_eq!(query.phrases, ["annual report"]);
        assert_eq!(query.kinds, [kind::PDF]);
        assert_eq!(query.extensions, ["png"]);
        assert_eq!(query.folders, ["/home/u/Docs"]);
        assert_eq!(query.tags, ["red"]);
        assert_eq!(query.name_words, ["inv"]);
        assert!(query.has_text());
    }

    #[test]
    fn unknown_filters_and_bare_colons_are_words() {
        let query = q("http://x color:blue kind:nonsense 10:30");
        assert_eq!(
            query.words,
            ["http://x", "color:blue", "kind:nonsense", "10:30"]
        );
    }

    #[test]
    fn dates_and_sizes() {
        let today = local_day_start(NOW, 0);
        let query = q("date:today size:>10mb size:<1g");
        assert_eq!(query.modified_after, Some(today));
        assert_eq!(query.size_min, Some(10 * 1024 * 1024));
        assert_eq!(query.size_max, Some(1024 * 1024 * 1024));
        assert!(!query.has_text());

        let yesterday = q("modificado:ontem");
        assert_eq!(yesterday.modified_after, Some(local_day_start(NOW, 1)));
        assert_eq!(yesterday.modified_before, Some(today));

        let year = q("created:2025");
        assert_eq!(year.created_after, local_date(2025, 1, 1));
        assert_eq!(year.created_before, local_date(2026, 1, 1));

        let after = q("modified:>2026-01-15");
        assert_eq!(after.modified_after, local_date(2026, 1, 15));
        assert_eq!(after.modified_before, None);

        let december = q("date:2025-12");
        assert_eq!(december.modified_before, local_date(2026, 1, 1));
    }

    #[test]
    fn portuguese_kinds() {
        assert_eq!(q("tipo:imagens").kinds, [kind::IMAGE]);
        assert_eq!(q("kind:pastas").kinds, [kind::FOLDER]);
    }
}
