//! Importers: what an item holds beyond its file-system metadata (Spotlight's
//! mdimporters). Each returns text for the content index plus whatever
//! attributes the format carries (title, author, pages, pixel size).
mod office;
mod pdf;
mod text;

use std::path::Path;

use crate::kind;
use crate::store::{ContentJob, Extracted};

#[derive(Debug, PartialEq)]
pub enum Outcome {
    Found(Extracted),
    /// Nothing to index in this file (binary data, unsupported format).
    Nothing,
    /// The importer failed (corrupt file, tool missing or timed out).
    Failed,
}

pub struct Limits {
    /// Text kept per file.
    pub max_text: usize,
    /// Larger files are not opened.
    pub max_file: u64,
}

pub fn extract(job: &ContentJob, limits: &Limits) -> Outcome {
    if job.size as u64 > limits.max_file {
        return Outcome::Nothing;
    }
    let outcome = import(job, limits);
    // Like Spotlight's F_NOCACHE reads: indexing should not push the user's
    // working set out of the page cache. Recently changed files are likely
    // in use, so their pages stay.
    if crate::now() - job.modified > 600 {
        drop_cached_pages(Path::new(&job.path));
    }
    outcome
}

fn drop_cached_pages(path: &Path) {
    if let Ok(file) = std::fs::File::open(path) {
        use std::os::fd::AsRawFd;
        // SAFETY: advisory call on a descriptor we own.
        unsafe { libc::posix_fadvise(file.as_raw_fd(), 0, 0, libc::POSIX_FADV_DONTNEED) };
    }
}

fn import(job: &ContentJob, limits: &Limits) -> Outcome {
    let path = Path::new(&job.path);
    match (job.kind.as_str(), job.ext.as_str()) {
        (kind::IMAGE, "svg" | "svgz") => Outcome::Nothing,
        (kind::IMAGE, _) => match imagesize::size(path) {
            Ok(size) => Outcome::Found(Extracted {
                width: Some(size.width as i64),
                height: Some(size.height as i64),
                ..Default::default()
            }),
            Err(_) => Outcome::Nothing,
        },
        (_, "pdf") => pdf::extract(path, limits.max_text),
        (_, "odt" | "ott" | "ods" | "odp" | "docx" | "xlsx" | "pptx" | "epub") => {
            office::extract(path, &job.ext, limits.max_text)
        }
        (kind::TEXT | kind::CODE, _) | (kind::OTHER, "") => text::extract(path, limits.max_text),
        (kind::SPREADSHEET, "csv" | "tsv") => text::extract(path, limits.max_text),
        _ => Outcome::Nothing,
    }
}

/// Keeps at most `max` bytes of `text`, cut at a character boundary.
pub(crate) fn truncate(mut text: String, max: usize) -> String {
    if text.len() > max {
        let mut end = max;
        while !text.is_char_boundary(end) {
            end -= 1;
        }
        text.truncate(end);
    }
    text
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn truncates_on_character_boundaries() {
        assert_eq!(truncate("ação".to_owned(), 3), "a\u{e7}");
        assert_eq!(truncate("abc".to_owned(), 10), "abc");
    }

    #[test]
    fn reads_image_dimensions() {
        let dir = std::env::temp_dir().join(format!("astrea-index-image-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("one.gif");
        // 3x2 GIF header is all imagesize needs.
        std::fs::write(&path, b"GIF89a\x03\x00\x02\x00\x00\x00\x00;").unwrap();
        let job = ContentJob {
            id: 1,
            path: path.to_string_lossy().into_owned(),
            kind: kind::IMAGE.into(),
            ext: "gif".into(),
            size: 13,
            modified: 0,
        };
        let limits = Limits {
            max_text: 1024,
            max_file: 1 << 20,
        };
        match extract(&job, &limits) {
            Outcome::Found(found) => assert_eq!((found.width, found.height), (Some(3), Some(2))),
            other => panic!("{other:?}"),
        }
        std::fs::remove_dir_all(dir).unwrap();
    }
}
