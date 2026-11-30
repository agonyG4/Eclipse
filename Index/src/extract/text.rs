//! Plain text and source code: the first part of the file, when it is text.
use std::io::Read;
use std::path::Path;

use super::{Outcome, truncate};
use crate::store::Extracted;

/// Whether `bytes` look like text: no NUL in the sample and few invalid
/// UTF-8 sequences (Latin-1 files still pass with a few replacements).
pub(crate) fn looks_like_text(bytes: &[u8]) -> bool {
    let sample = &bytes[..bytes.len().min(8192)];
    if sample.contains(&0) {
        return false;
    }
    let decoded = String::from_utf8_lossy(sample);
    let replaced = decoded
        .chars()
        .filter(|c| *c == char::REPLACEMENT_CHARACTER)
        .count();
    replaced * 50 <= decoded.chars().count().max(1)
}

pub fn extract(path: &Path, max_text: usize) -> Outcome {
    let Ok(file) = std::fs::File::open(path) else {
        return Outcome::Failed;
    };
    let mut bytes = Vec::new();
    if file.take(max_text as u64).read_to_end(&mut bytes).is_err() {
        return Outcome::Failed;
    }
    if bytes.is_empty() || !looks_like_text(&bytes) {
        return Outcome::Nothing;
    }
    let body = truncate(String::from_utf8_lossy(&bytes).into_owned(), max_text);
    Outcome::Found(Extracted {
        body: Some(body),
        ..Default::default()
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn text_passes_binary_does_not() {
        assert!(looks_like_text(b"hello world\n"));
        assert!(looks_like_text("acentuação".as_bytes()));
        assert!(!looks_like_text(b"\x7fELF\x02\x01\x01\x00\x00"));
        assert!(!looks_like_text(&[0xff; 100]));
    }
}
