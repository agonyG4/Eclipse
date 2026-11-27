//! Fallback desktop-entry matching for the Dock; exact catalog lookups stay indexed.
use std::slice;
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Text {
    data: *const u16,
    size: usize,
}
impl Text {
    unsafe fn read<'a>(self) -> &'a [u16] {
        if self.data.is_null() || self.size == 0 || self.size > isize::MAX as usize / 2 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(self.data, self.size) }
        }
    }
}
type Key = Vec<u16>;
const SUFFIX: &[u16] = &[46, 100, 101, 115, 107, 116, 111, 112];
fn normalize(lower: &[u16]) -> Key {
    lower
        .strip_suffix(SUFFIX)
        .unwrap_or(lower)
        .iter()
        .map(|&c| if c == 95 { 45 } else { c })
        .collect()
}
fn executable(exec: &[u16]) -> Key {
    let exec = String::from_utf16_lossy(exec);
    for part in exec.split(' ').filter(|s| !s.is_empty()) {
        let token = part.replace('"', "");
        if token == "env" || token.contains('=') || token.starts_with('%') {
            continue;
        }
        return token
            .rsplit('/')
            .next()
            .unwrap_or("")
            .to_lowercase()
            .encode_utf16()
            .collect();
    }
    vec![]
}
#[repr(C)]
pub struct Row {
    file: Text,
    folded_id: Text,
    lower_id: Text,
    wm_class: Text,
    folded_wm: Text,
    exec: Text,
    visible: u8,
}
struct Entry {
    file: Key,
    folded_id: Key,
    normalized: Key,
    wm: Key,
    folded_wm: Key,
    executable: Key,
    visible: bool,
}
pub struct Matcher(Vec<Entry>);
#[repr(C)]
#[derive(Debug, PartialEq, Eq)]
pub struct Match {
    index: i32,
    confidence: u8,
}
impl Matcher {
    fn find(&self, app: &[u16], folded_app: &[u16], folded_id: &[u16], lower_id: &[u16]) -> Match {
        let normalized = normalize(lower_id);
        let tail = normalized.rsplit(|&c| c == 46).next().unwrap_or(&[]);
        let mut best: Option<(usize, u8)> = None;
        for (i, e) in self.0.iter().enumerate() {
            let confidence = if e.folded_id == folded_id {
                3
            } else if !e.wm.is_empty() && e.wm == app {
                4
            } else if !e.folded_wm.is_empty() && e.folded_wm == folded_app {
                5
            } else if e.normalized == normalized {
                6
            } else if !e.normalized.is_empty()
                && normalized
                    .strip_suffix(e.normalized.as_slice())
                    .is_some_and(|p| p.last() == Some(&46))
            {
                7
            } else if !e.executable.is_empty()
                && (e.executable == normalized || e.executable == tail)
            {
                8
            } else {
                continue;
            };
            if best.is_none_or(|(j, rank)| {
                (confidence, !e.visible, &e.file) < (rank, !self.0[j].visible, &self.0[j].file)
            }) {
                best = Some((i, confidence));
            }
        }
        best.map_or(
            Match {
                index: -1,
                confidence: 0,
            },
            |(i, confidence)| Match {
                index: i as i32,
                confidence,
            },
        )
    }
}
/// Borrowed rows are copied before returning.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_matcher_new(rows: *const Row, count: usize) -> *mut Matcher {
    let rows = if rows.is_null()
        || count == 0
        || count > i32::MAX as usize
        || count > isize::MAX as usize / size_of::<Row>()
    {
        &[]
    } else {
        unsafe { slice::from_raw_parts(rows, count) }
    };
    Box::into_raw(Box::new(Matcher(
        rows.iter()
            .map(|r| unsafe {
                Entry {
                    file: r.file.read().to_vec(),
                    folded_id: r.folded_id.read().to_vec(),
                    normalized: normalize(r.lower_id.read()),
                    wm: r.wm_class.read().to_vec(),
                    folded_wm: r.folded_wm.read().to_vec(),
                    executable: executable(r.exec.read()),
                    visible: r.visible != 0,
                }
            })
            .collect(),
    )))
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_matcher_drop(m: *mut Matcher) {
    if !m.is_null() {
        drop(unsafe { Box::from_raw(m) });
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_dock_matcher_find(
    m: *const Matcher,
    app: Text,
    folded_app: Text,
    folded_id: Text,
    lower_id: Text,
) -> Match {
    let Some(m) = (unsafe { m.as_ref() }) else {
        return Match {
            index: -1,
            confidence: 0,
        };
    };
    unsafe {
        m.find(
            app.read(),
            folded_app.read(),
            folded_id.read(),
            lower_id.read(),
        )
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    fn t(s: &str) -> Key {
        s.encode_utf16().collect()
    }
    #[test]
    fn ranking_respects_confidence_visibility_and_filename() {
        let mk = |file: &str, visible| Entry {
            file: t(file),
            folded_id: t("other"),
            normalized: t("other"),
            wm: t("Class"),
            folded_wm: t("class"),
            executable: t("class"),
            visible,
        };
        let m = Matcher(vec![
            mk("a.desktop", false),
            mk("z.desktop", true),
            mk("b.desktop", true),
        ]);
        assert_eq!(
            m.find(&t("Class"), &t("class"), &t("class"), &t("class")),
            Match {
                index: 2,
                confidence: 4
            }
        );
        assert_eq!(
            m.find(
                &t("local.class"),
                &t("local.class"),
                &t("local.class"),
                &t("local.class")
            )
            .confidence,
            8
        );
    }
}
