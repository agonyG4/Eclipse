//! PDF through Poppler's command-line tools (pdftotext, pdfinfo), run as
//! child processes with a time limit so a hostile or broken file cannot
//! hang or crash the daemon.
use std::io::Read;
use std::path::Path;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

use super::{Outcome, truncate};
use crate::store::Extracted;

const TIME_LIMIT: Duration = Duration::from_secs(20);
/// Pages read for text; enough to find a document by what it is about.
const PAGES: &str = "60";

/// Runs a tool and returns up to `max` bytes of its standard output, or
/// None when it fails, is missing or runs past the time limit.
fn run(program: &str, arguments: &[&std::ffi::OsStr], max: usize) -> Option<String> {
    let mut child = Command::new(program)
        .args(arguments)
        .stdin(Stdio::null())
        .stdout(Stdio::piped())
        .stderr(Stdio::null())
        .spawn()
        .ok()?;
    let mut stdout = child.stdout.take()?;
    let reader = std::thread::spawn(move || {
        let mut bytes = Vec::new();
        let _ = (&mut stdout).take(max as u64).read_to_end(&mut bytes);
        // Drain the rest so the tool is not blocked on a full pipe.
        let _ = std::io::copy(&mut stdout, &mut std::io::sink());
        bytes
    });
    let started = Instant::now();
    let status = loop {
        match child.try_wait() {
            Ok(Some(status)) => break Some(status),
            Ok(None) if started.elapsed() < TIME_LIMIT => {
                std::thread::sleep(Duration::from_millis(20))
            }
            _ => {
                let _ = child.kill();
                let _ = child.wait();
                break None;
            }
        }
    };
    let bytes = reader.join().ok()?;
    status.filter(|status| status.success())?;
    Some(truncate(String::from_utf8_lossy(&bytes).into_owned(), max))
}

fn field(info: &str, key: &str) -> Option<String> {
    info.lines()
        .find_map(|line| line.strip_prefix(key)?.strip_prefix(':'))
        .map(|value| value.trim().to_owned())
        .filter(|value| !value.is_empty())
}

pub fn extract(path: &Path, max_text: usize) -> Outcome {
    let file = path.as_os_str();
    let info = run("pdfinfo", &[file], 64 * 1024);
    let body = run(
        "pdftotext",
        &[
            "-q".as_ref(),
            "-enc".as_ref(),
            "UTF-8".as_ref(),
            "-l".as_ref(),
            PAGES.as_ref(),
            file,
            "-".as_ref(),
        ],
        max_text,
    );
    if info.is_none() && body.is_none() {
        return Outcome::Failed;
    }
    let info = info.unwrap_or_default();
    Outcome::Found(Extracted {
        body: body.filter(|body| !body.trim().is_empty()),
        title: field(&info, "Title"),
        author: field(&info, "Author"),
        pages: field(&info, "Pages").and_then(|pages| pages.parse().ok()),
        ..Default::default()
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_pdfinfo_fields() {
        let info = "Title:           Annual Report\nAuthor:          \nPages:           12\n";
        assert_eq!(field(info, "Title").as_deref(), Some("Annual Report"));
        assert_eq!(field(info, "Author"), None);
        assert_eq!(field(info, "Pages").as_deref(), Some("12"));
    }

    #[test]
    fn a_broken_pdf_fails_instead_of_hanging() {
        let dir = std::env::temp_dir().join(format!("astrea-index-pdf-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("broken.pdf");
        std::fs::write(&path, b"%PDF-1.4 not really").unwrap();
        assert_eq!(extract(&path, 4096), Outcome::Failed);
        std::fs::remove_dir_all(dir).unwrap();
    }
}
