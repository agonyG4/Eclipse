//! The kind of an item (what Spotlight calls its content type) and its MIME
//! type, from the name. Kinds are coarse, user-facing groups used for
//! `kind:` queries and result sections.

pub const FOLDER: &str = "folder";
pub const APPLICATION: &str = "application";
pub const PDF: &str = "pdf";
pub const DOCUMENT: &str = "document";
pub const PRESENTATION: &str = "presentation";
pub const SPREADSHEET: &str = "spreadsheet";
pub const EBOOK: &str = "ebook";
pub const TEXT: &str = "text";
pub const CODE: &str = "code";
pub const IMAGE: &str = "image";
pub const MUSIC: &str = "music";
pub const MOVIE: &str = "movie";
pub const ARCHIVE: &str = "archive";
pub const DISK_IMAGE: &str = "diskimage";
pub const FONT: &str = "font";
pub const OTHER: &str = "other";

pub const ALL: &[&str] = &[
    FOLDER,
    APPLICATION,
    PDF,
    DOCUMENT,
    PRESENTATION,
    SPREADSHEET,
    EBOOK,
    TEXT,
    CODE,
    IMAGE,
    MUSIC,
    MOVIE,
    ARCHIVE,
    DISK_IMAGE,
    FONT,
    OTHER,
];

/// Lowercased extension without the dot ("" when none). A leading dot alone
/// (".bashrc") is not an extension.
pub fn extension(name: &str) -> String {
    match name.rfind('.') {
        Some(at) if at > 0 && at + 1 < name.len() => name[at + 1..].to_lowercase(),
        _ => String::new(),
    }
}

/// (kind, MIME type) of an item.
pub fn classify(ext: &str, is_dir: bool, executable: bool) -> (&'static str, &'static str) {
    if is_dir {
        return (FOLDER, "inode/directory");
    }
    let known = match ext {
        "pdf" => (PDF, "application/pdf"),
        "odt" => (DOCUMENT, "application/vnd.oasis.opendocument.text"),
        "ott" => (DOCUMENT, "application/vnd.oasis.opendocument.text-template"),
        "doc" => (DOCUMENT, "application/msword"),
        "docx" => (
            DOCUMENT,
            "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
        ),
        "rtf" => (DOCUMENT, "application/rtf"),
        "pages" => (DOCUMENT, "application/vnd.apple.pages"),
        "odp" => (
            PRESENTATION,
            "application/vnd.oasis.opendocument.presentation",
        ),
        "ppt" => (PRESENTATION, "application/vnd.ms-powerpoint"),
        "pptx" => (
            PRESENTATION,
            "application/vnd.openxmlformats-officedocument.presentationml.presentation",
        ),
        "key" => (PRESENTATION, "application/vnd.apple.keynote"),
        "ods" => (
            SPREADSHEET,
            "application/vnd.oasis.opendocument.spreadsheet",
        ),
        "xls" => (SPREADSHEET, "application/vnd.ms-excel"),
        "xlsx" => (
            SPREADSHEET,
            "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
        ),
        "csv" => (SPREADSHEET, "text/csv"),
        "tsv" => (SPREADSHEET, "text/tab-separated-values"),
        "numbers" => (SPREADSHEET, "application/vnd.apple.numbers"),
        "epub" => (EBOOK, "application/epub+zip"),
        "mobi" => (EBOOK, "application/x-mobipocket-ebook"),
        "djvu" => (EBOOK, "image/vnd.djvu"),
        "txt" | "text" => (TEXT, "text/plain"),
        "md" | "markdown" => (TEXT, "text/markdown"),
        "rst" => (TEXT, "text/x-rst"),
        "org" => (TEXT, "text/org"),
        "tex" => (TEXT, "text/x-tex"),
        "log" => (TEXT, "text/x-log"),
        "srt" | "vtt" | "ass" => (TEXT, "text/plain"),
        "html" | "htm" | "xhtml" => (CODE, "text/html"),
        "css" | "scss" => (CODE, "text/css"),
        "js" | "mjs" | "cjs" => (CODE, "text/javascript"),
        "ts" | "tsx" | "jsx" => (CODE, "text/x-typescript"),
        "json" | "jsonc" => (CODE, "application/json"),
        "xml" => (CODE, "application/xml"),
        "yaml" | "yml" => (CODE, "application/yaml"),
        "toml" => (CODE, "application/toml"),
        "ini" | "conf" | "cfg" => (CODE, "text/plain"),
        "rs" => (CODE, "text/rust"),
        "c" | "h" => (CODE, "text/x-csrc"),
        "cc" | "cpp" | "cxx" | "hpp" | "hh" | "hxx" => (CODE, "text/x-c++src"),
        "py" | "pyi" => (CODE, "text/x-python"),
        "sh" | "bash" | "zsh" | "fish" => (CODE, "application/x-shellscript"),
        "go" => (CODE, "text/x-go"),
        "java" | "kt" | "kts" => (CODE, "text/x-java"),
        "swift" => (CODE, "text/x-swift"),
        "rb" => (CODE, "application/x-ruby"),
        "lua" => (CODE, "text/x-lua"),
        "qml" => (CODE, "text/x-qml"),
        "cmake" => (CODE, "text/x-cmake"),
        "sql" => (CODE, "application/sql"),
        "glsl" | "frag" | "vert" | "comp" | "geom" | "tesc" | "tese" | "hlsl" | "wgsl"
        | "slang" => (CODE, "text/plain"),
        "patch" | "diff" => (CODE, "text/x-patch"),
        "png" => (IMAGE, "image/png"),
        "jpg" | "jpeg" => (IMAGE, "image/jpeg"),
        "gif" => (IMAGE, "image/gif"),
        "webp" => (IMAGE, "image/webp"),
        "avif" => (IMAGE, "image/avif"),
        "heic" | "heif" => (IMAGE, "image/heif"),
        "jxl" => (IMAGE, "image/jxl"),
        "bmp" => (IMAGE, "image/bmp"),
        "tif" | "tiff" => (IMAGE, "image/tiff"),
        "svg" | "svgz" => (IMAGE, "image/svg+xml"),
        "ico" => (IMAGE, "image/vnd.microsoft.icon"),
        "psd" => (IMAGE, "image/vnd.adobe.photoshop"),
        "xcf" => (IMAGE, "image/x-xcf"),
        "kra" => (IMAGE, "application/x-krita"),
        "raw" | "cr2" | "cr3" | "nef" | "arw" | "dng" | "raf" | "orf" => (IMAGE, "image/x-dcraw"),
        "mp3" => (MUSIC, "audio/mpeg"),
        "flac" => (MUSIC, "audio/flac"),
        "ogg" | "oga" | "opus" => (MUSIC, "audio/ogg"),
        "wav" => (MUSIC, "audio/x-wav"),
        "m4a" | "aac" | "alac" => (MUSIC, "audio/mp4"),
        "wma" => (MUSIC, "audio/x-ms-wma"),
        "mid" | "midi" => (MUSIC, "audio/midi"),
        "mp4" | "m4v" => (MOVIE, "video/mp4"),
        "mkv" => (MOVIE, "video/x-matroska"),
        "webm" => (MOVIE, "video/webm"),
        "mov" => (MOVIE, "video/quicktime"),
        "avi" => (MOVIE, "video/x-msvideo"),
        "wmv" => (MOVIE, "video/x-ms-wmv"),
        "flv" => (MOVIE, "video/x-flv"),
        "mpg" | "mpeg" => (MOVIE, "video/mpeg"),
        "zip" => (ARCHIVE, "application/zip"),
        "tar" => (ARCHIVE, "application/x-tar"),
        "gz" | "tgz" => (ARCHIVE, "application/gzip"),
        "xz" | "txz" => (ARCHIVE, "application/x-xz"),
        "zst" | "tzst" => (ARCHIVE, "application/zstd"),
        "bz2" | "tbz2" => (ARCHIVE, "application/x-bzip2"),
        "7z" => (ARCHIVE, "application/x-7z-compressed"),
        "rar" => (ARCHIVE, "application/vnd.rar"),
        "deb" => (ARCHIVE, "application/vnd.debian.binary-package"),
        "rpm" => (ARCHIVE, "application/x-rpm"),
        "iso" => (DISK_IMAGE, "application/x-cd-image"),
        "img" | "qcow2" | "vdi" | "vmdk" | "dmg" => (DISK_IMAGE, "application/x-raw-disk-image"),
        "ttf" => (FONT, "font/ttf"),
        "otf" => (FONT, "font/otf"),
        "woff" => (FONT, "font/woff"),
        "woff2" => (FONT, "font/woff2"),
        "desktop" => (APPLICATION, "application/x-desktop"),
        "appimage" => (APPLICATION, "application/vnd.appimage"),
        "exe" | "msi" => (APPLICATION, "application/x-msdownload"),
        "flatpakref" => (APPLICATION, "application/vnd.flatpak.ref"),
        _ => (OTHER, "application/octet-stream"),
    };
    if known.0 == OTHER && executable {
        return (APPLICATION, "application/x-executable");
    }
    known
}

/// Kinds whose files may hold text worth indexing. `other` is sniffed:
/// extensionless notes and READMEs are common.
pub fn has_content(kind: &str, ext: &str) -> bool {
    matches!(
        kind,
        PDF | DOCUMENT | PRESENTATION | SPREADSHEET | EBOOK | TEXT | CODE | IMAGE
    ) || (kind == OTHER && ext.is_empty())
}

/// The kinds a `kind:` word selects, in English or Portuguese, singular or
/// plural. Empty when the word is not a kind.
pub fn kinds_for(word: &str) -> &'static [&'static str] {
    match word.to_lowercase().trim_end_matches('s') {
        "folder" | "dir" | "directorie" | "directory" | "pasta" => &[FOLDER],
        "app" | "application" | "aplicativo" | "applicacao" | "aplicacoe" | "aplicação"
        | "aplicaçõe" => &[APPLICATION],
        "pdf" => &[PDF],
        "doc" | "document" | "documento" => {
            &[PDF, DOCUMENT, PRESENTATION, SPREADSHEET, EBOOK, TEXT]
        }
        "word" | "texto" => &[DOCUMENT, TEXT],
        "text" | "txt" => &[TEXT],
        "presentation" | "slide" | "apresentacao" | "apresentação" | "apresentaçõe"
        | "apresentacoe" => &[PRESENTATION],
        "spreadsheet" | "sheet" | "planilha" => &[SPREADSHEET],
        "book" | "ebook" | "livro" => &[EBOOK],
        "code" | "source" | "codigo" | "código" => &[CODE],
        "image" | "picture" | "photo" | "imagem" | "imagen" | "foto" => &[IMAGE],
        "music" | "audio" | "song" | "musica" | "música" | "som" | "áudio" => &[MUSIC],
        "movie" | "video" | "filme" | "vídeo" => &[MOVIE],
        "archive" | "zip" | "compactado" => &[ARCHIVE],
        "diskimage" | "disk" | "iso" | "disco" => &[DISK_IMAGE],
        "font" | "fonte" => &[FONT],
        _ => &[],
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn extensions_are_lowercase_and_ignore_dot_files() {
        assert_eq!(extension("Report.PDF"), "pdf");
        assert_eq!(extension("archive.tar.gz"), "gz");
        assert_eq!(extension(".bashrc"), "");
        assert_eq!(extension("README"), "");
        assert_eq!(extension("trailing."), "");
    }

    #[test]
    fn classifies_by_extension_folder_and_executable_bit() {
        assert_eq!(classify("pdf", false, false), (PDF, "application/pdf"));
        assert_eq!(classify("", true, false).0, FOLDER);
        assert_eq!(classify("", false, true).0, APPLICATION);
        assert_eq!(classify("sh", false, true).0, CODE);
        assert_eq!(classify("xyz", false, false).0, OTHER);
    }

    #[test]
    fn kind_words_in_both_languages() {
        assert_eq!(kinds_for("images"), &[IMAGE]);
        assert_eq!(kinds_for("Imagem"), &[IMAGE]);
        assert_eq!(kinds_for("pasta"), &[FOLDER]);
        assert_eq!(kinds_for("planilhas"), &[SPREADSHEET]);
        assert!(kinds_for("document").contains(&PDF));
        assert!(kinds_for("nonsense").is_empty());
    }
}
