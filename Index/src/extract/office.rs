//! Zip-based documents: OpenDocument (odt, ods, odp), Office Open XML
//! (docx, xlsx, pptx) and EPUB. Text comes from the XML parts; title and
//! author from the format's metadata part.
use std::io::Read;
use std::path::Path;

use quick_xml::Reader;
use quick_xml::events::Event;

use super::{Outcome, truncate};
use crate::store::Extracted;

/// Bytes read from any one part: a guard against zip bombs.
const MAXIMUM_PART: u64 = 32 * 1024 * 1024;

/// Elements that end a line of text (paragraphs, cells, rows, slides).
fn breaks_line(local_name: &[u8]) -> bool {
    matches!(
        local_name,
        b"p" | b"h"
            | b"tr"
            | b"tc"
            | b"td"
            | b"li"
            | b"br"
            | b"div"
            | b"title"
            | b"si"
            | b"table-row"
            | b"table-cell"
            | b"page"
    )
}

fn local(name: &[u8]) -> &[u8] {
    name.rsplit(|byte| *byte == b':').next().unwrap_or(name)
}

/// The text of an XML part, one line per paragraph-like element, stopping
/// once `max` bytes are collected.
pub(crate) fn xml_text(xml: &[u8], max: usize) -> String {
    let mut reader = Reader::from_reader(xml);
    let mut out = String::new();
    let mut buffer = Vec::new();
    let mut skip_depth = 0usize;
    loop {
        if out.len() >= max {
            break;
        }
        match reader.read_event_into(&mut buffer) {
            Ok(Event::Start(element)) => {
                let name = element.name();
                // Style and script blocks in EPUB/HTML hold no prose.
                if skip_depth > 0 || matches!(local(name.as_ref()), b"style" | b"script") {
                    skip_depth += 1;
                }
            }
            Ok(Event::End(element)) => {
                if skip_depth > 0 {
                    skip_depth -= 1;
                } else if breaks_line(local(element.name().as_ref())) && !out.ends_with('\n') {
                    out.push('\n');
                }
            }
            Ok(Event::Empty(element)) => {
                let name = element.name();
                let name = local(name.as_ref());
                if name == b"s" || name == b"tab" {
                    out.push(' ');
                } else if breaks_line(name) || name == b"line-break" {
                    out.push('\n');
                }
            }
            Ok(Event::Text(text)) if skip_depth == 0 => {
                if let Ok(text) = text.xml_content() {
                    out.push_str(&text);
                }
            }
            Ok(Event::CData(data)) if skip_depth == 0 => {
                if let Ok(text) = data.decode() {
                    out.push_str(&text);
                }
            }
            Ok(Event::GeneralRef(reference)) if skip_depth == 0 => {
                if let Ok(Some(c)) = reference.resolve_char_ref() {
                    out.push(c);
                } else if let Ok(name) = reference.decode()
                    && let Some(text) = quick_xml::escape::resolve_xml_entity(&name)
                {
                    out.push_str(text);
                }
            }
            Ok(Event::Eof) | Err(_) => break,
            _ => {}
        }
        buffer.clear();
    }
    out
}

/// The text of the first element with local name `wanted` in `xml`.
fn first_element(xml: &[u8], wanted: &[&[u8]]) -> Option<String> {
    let mut reader = Reader::from_reader(xml);
    let mut buffer = Vec::new();
    let mut inside = false;
    let mut value = String::new();
    loop {
        match reader.read_event_into(&mut buffer) {
            Ok(Event::Start(element)) if wanted.contains(&local(element.name().as_ref())) => {
                inside = true
            }
            Ok(Event::Text(text)) if inside => {
                value.push_str(&text.xml_content().unwrap_or_default())
            }
            Ok(Event::GeneralRef(reference)) if inside => {
                if let Ok(Some(c)) = reference.resolve_char_ref() {
                    value.push(c);
                } else if let Some(text) = reference
                    .decode()
                    .ok()
                    .and_then(|name| quick_xml::escape::resolve_xml_entity(&name))
                {
                    value.push_str(text);
                }
            }
            Ok(Event::End(_)) if inside => {
                let value = value.trim().to_owned();
                return (!value.is_empty()).then_some(value);
            }
            Ok(Event::Eof) | Err(_) => return None,
            _ => {}
        }
        buffer.clear();
    }
}

fn read_part<R: Read + std::io::Seek>(
    archive: &mut zip::ZipArchive<R>,
    name: &str,
) -> Option<Vec<u8>> {
    let part = archive.by_name(name).ok()?;
    let mut bytes = Vec::new();
    part.take(MAXIMUM_PART).read_to_end(&mut bytes).ok()?;
    Some(bytes)
}

/// Parts holding the document's text, in reading order.
fn text_parts<R: Read + std::io::Seek>(archive: &zip::ZipArchive<R>, ext: &str) -> Vec<String> {
    let names: Vec<String> = archive.file_names().map(str::to_owned).collect();
    let numbered = |prefix: &str, suffix: &str| {
        let mut parts: Vec<(u32, String)> = names
            .iter()
            .filter_map(|name| {
                let number = name
                    .strip_prefix(prefix)?
                    .strip_suffix(suffix)?
                    .parse()
                    .ok()?;
                Some((number, name.clone()))
            })
            .collect();
        parts.sort();
        parts.into_iter().map(|(_, name)| name).collect::<Vec<_>>()
    };
    match ext {
        "odt" | "ott" | "ods" | "odp" => vec!["content.xml".into()],
        "docx" => vec!["word/document.xml".into()],
        "xlsx" => vec!["xl/sharedStrings.xml".into()],
        "pptx" => numbered("ppt/slides/slide", ".xml"),
        "epub" => {
            let mut parts: Vec<String> = names
                .iter()
                .filter(|name| {
                    name.ends_with(".xhtml") || name.ends_with(".html") || name.ends_with(".htm")
                })
                .cloned()
                .collect();
            parts.sort();
            parts
        }
        _ => Vec::new(),
    }
}

fn metadata<R: Read + std::io::Seek>(
    archive: &mut zip::ZipArchive<R>,
    ext: &str,
) -> (Option<String>, Option<String>) {
    let (part, title, author): (&str, &[&[u8]], &[&[u8]]) = match ext {
        "odt" | "ott" | "ods" | "odp" => {
            ("meta.xml", &[b"title"], &[b"initial-creator", b"creator"])
        }
        "docx" | "xlsx" | "pptx" => ("docProps/core.xml", &[b"title"], &[b"creator"]),
        _ => {
            // EPUB: the package document named by META-INF/container.xml.
            let opf = read_part(archive, "META-INF/container.xml").and_then(|xml| {
                let text = String::from_utf8_lossy(&xml).into_owned();
                let at = text.find("full-path=\"")? + "full-path=\"".len();
                Some(text[at..].split('"').next()?.to_owned())
            });
            let Some(xml) = opf.and_then(|opf| read_part(archive, &opf)) else {
                return (None, None);
            };
            return (
                first_element(&xml, &[b"title"]),
                first_element(&xml, &[b"creator"]),
            );
        }
    };
    match read_part(archive, part) {
        Some(xml) => (first_element(&xml, title), first_element(&xml, author)),
        None => (None, None),
    }
}

pub fn extract(path: &Path, ext: &str, max_text: usize) -> Outcome {
    let Ok(file) = std::fs::File::open(path) else {
        return Outcome::Failed;
    };
    let Ok(mut archive) = zip::ZipArchive::new(std::io::BufReader::new(file)) else {
        return Outcome::Failed;
    };
    let mut body = String::new();
    for part in text_parts(&archive, ext) {
        if body.len() >= max_text {
            break;
        }
        if let Some(xml) = read_part(&mut archive, &part) {
            let text = xml_text(&xml, max_text - body.len());
            if !text.trim().is_empty() {
                body.push_str(&text);
                body.push('\n');
            }
        }
    }
    let (title, author) = metadata(&mut archive, ext);
    if body.trim().is_empty() && title.is_none() && author.is_none() {
        return Outcome::Nothing;
    }
    Outcome::Found(Extracted {
        body: (!body.trim().is_empty()).then(|| truncate(body, max_text)),
        title,
        author,
        ..Default::default()
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;

    fn write_zip(path: &Path, parts: &[(&str, &str)]) {
        let file = std::fs::File::create(path).unwrap();
        let mut zip = zip::ZipWriter::new(file);
        for (name, text) in parts {
            zip.start_file(*name, zip::write::SimpleFileOptions::default())
                .unwrap();
            zip.write_all(text.as_bytes()).unwrap();
        }
        zip.finish().unwrap();
    }

    fn found(outcome: Outcome) -> Extracted {
        match outcome {
            Outcome::Found(found) => found,
            other => panic!("{other:?}"),
        }
    }

    #[test]
    fn paragraphs_become_lines_and_entities_resolve() {
        let xml = br#"<w:document xmlns:w="x"><w:body><w:p><w:r><w:t>Caf&#233; &amp; tea</w:t></w:r></w:p><w:p><w:r><w:t>Line two</w:t></w:r></w:p></w:body></w:document>"#;
        assert_eq!(xml_text(xml, 1000), "Café & tea\nLine two\n");
    }

    #[test]
    fn reads_docx_odt_pptx_and_epub() {
        let dir = std::env::temp_dir().join(format!("astrea-index-office-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();

        let docx = dir.join("a.docx");
        write_zip(
            &docx,
            &[
                (
                    "word/document.xml",
                    "<w:document xmlns:w='w'><w:body><w:p><w:t>Quarterly budget</w:t></w:p></w:body></w:document>",
                ),
                (
                    "docProps/core.xml",
                    "<cp:coreProperties xmlns:cp='c' xmlns:dc='d'><dc:title>Budget Q3</dc:title><dc:creator>Ana</dc:creator></cp:coreProperties>",
                ),
            ],
        );
        let docx = found(extract(&docx, "docx", 4096));
        assert_eq!(docx.body.as_deref(), Some("Quarterly budget\n\n"));
        assert_eq!(
            (docx.title.as_deref(), docx.author.as_deref()),
            (Some("Budget Q3"), Some("Ana"))
        );

        let odt = dir.join("b.odt");
        write_zip(
            &odt,
            &[
                (
                    "content.xml",
                    "<office:document-content xmlns:office='o' xmlns:text='t'><office:body><text:p>Olá<text:s/>mundo</text:p></office:body></office:document-content>",
                ),
                (
                    "meta.xml",
                    "<office:document-meta xmlns:office='o' xmlns:meta='m'><office:meta><meta:initial-creator>Bia</meta:initial-creator></office:meta></office:document-meta>",
                ),
            ],
        );
        let odt = found(extract(&odt, "odt", 4096));
        assert!(odt.body.unwrap().starts_with("Olá mundo"));
        assert_eq!(odt.author.as_deref(), Some("Bia"));

        let pptx = dir.join("c.pptx");
        write_zip(
            &pptx,
            &[
                (
                    "ppt/slides/slide10.xml",
                    "<p:sld xmlns:p='p' xmlns:a='a'><a:p><a:t>Ten</a:t></a:p></p:sld>",
                ),
                (
                    "ppt/slides/slide2.xml",
                    "<p:sld xmlns:p='p' xmlns:a='a'><a:p><a:t>Two</a:t></a:p></p:sld>",
                ),
            ],
        );
        assert_eq!(
            found(extract(&pptx, "pptx", 4096)).body.as_deref(),
            Some("Two\n\nTen\n\n")
        );

        let epub = dir.join("d.epub");
        write_zip(
            &epub,
            &[
                (
                    "META-INF/container.xml",
                    "<container><rootfiles><rootfile full-path=\"OEBPS/content.opf\"/></rootfiles></container>",
                ),
                (
                    "OEBPS/content.opf",
                    "<package xmlns:dc='dc'><metadata><dc:title>Dom Casmurro</dc:title><dc:creator>Machado</dc:creator></metadata></package>",
                ),
                (
                    "OEBPS/ch1.xhtml",
                    "<html><head><style>p{}</style></head><body><p>Uma noite destas</p></body></html>",
                ),
            ],
        );
        let epub = found(extract(&epub, "epub", 4096));
        assert_eq!(epub.title.as_deref(), Some("Dom Casmurro"));
        assert!(epub.body.unwrap().contains("Uma noite destas"));

        let junk = dir.join("e.docx");
        std::fs::write(&junk, b"not a zip").unwrap();
        assert_eq!(extract(&junk, "docx", 4096), Outcome::Failed);
        std::fs::remove_dir_all(dir).unwrap();
    }
}
