# Astrea file index

Astrea's Spotlight-style index of the user's files. It covers names, metadata
and document contents, and stays current while files change.

| Piece | Spotlight equivalent | What it does |
| --- | --- | --- |
| `astrea-indexd` | `mds` | Owns the index and serves `org.astrea.Index` on the session bus |
| importers (`src/extract`) | `mdimporter`s | Read text and attributes out of documents |
| `astrea-index find/info/status/reindex` | `mdfind`, `mdls`, `mdutil` | Command-line client |
| `Astrea.System.FileQuery` (shared/system) | `NSMetadataQuery` | Live QML query used by Spotlight and the Start menu |
| `Astrea.System.FileIndexSettings` (shared/system) | Spotlight settings pane | Status and settings for Settings › Spotlight |
| Orbit folder search (`apps/explorer/backend/src/index_search.rs`) | Finder search | Searches the open folder through the index; walks it when the folder is not indexed or hidden files are shown |

## What is indexed

The roots default to the home folder. The index skips:

- hidden entries;
- dependency and build folders: `node_modules`, `target`, `build`,
  `__pycache__`, `venv`, `site-packages`;
- folders ending in `.noindex`, or holding `.metadata_never_index` or
  `CACHEDIR.TAG`.

Settings › More Settings › Spotlight edits the same file through the
daemon: indexed folders, the privacy list, document contents and hidden
files. Or configure it in `~/.config/astrea/index.toml`; every key is
optional:

```toml
roots = ["~", "/mnt/Data"]
exclude = ["Games", "~/Downloads/iso"]   # a bare name matches anywhere; a path excludes a subtree
index_hidden = false
content = true
max_content_kib = 256                    # text kept per file
max_extract_file_mib = 128               # larger files get metadata only
```

`astrea-index reindex` re-reads the file and reconciles the index.

Each item stores its path, name, kind, MIME type, size, modification and
creation dates, and the freedesktop tags and comment (`user.xdg.tags` and
`user.xdg.comment` xattrs). It also stores when it was last opened through
the shell, which ranks recent files higher.

| Format | Importer | Extracted |
| --- | --- | --- |
| Text and source code (including extensionless notes) | built in | text |
| PDF | Poppler `pdftotext`/`pdfinfo` in a child process, 20 s limit | text, title, author, pages |
| ODT/ODS/ODP, DOCX/XLSX/PPTX, EPUB | built in (zip + XML) | text, title, author |
| Images | built in (header only) | pixel size |

## Search language

```text
budget 2026              words in the name, title, tags or contents (prefix match in contents)
"annual report"          exact phrase
kind:pdf  tipo:imagem    kind: folder, app, pdf, document, text, presentation, spreadsheet,
                         ebook, code, image, music, movie, archive, diskimage, font
ext:png  name:invoice  in:~/Documents  tag:red
date:today|yesterday|week|month|year   (also hoje, ontem, semana, mês, ano)
modified:>2026-01-01  created:<2025  date:2025-12
size:>10mb  size:<500k
```

Results that match by name rank first. Within a match class, a name that
starts with the query beats a match at a word start, which beats a match
inside a word; then shorter names and recently opened or changed items come
first. Content matches follow, by relevance (BM25), and keep at least a
third of the list.

## How it stays current

The writer thread owns the SQLite database (WAL, one row per item). It
also holds two FTS5 tables: a trigram one for names (any part of a name
matches, accents folded) and a contentless one for document text.

1. **Crawl.** At start the daemon walks the roots and reconciles them with
   the database: it compares size and modification time and deletes what
   is gone. It adds one inotify watch per indexed folder along the way. The
   home folder (175k items) takes about 9 s cold and under 1 s warm.
2. **Live changes.** inotify reports creates, writes, attribute changes,
   deletes and moves. Moves are paired by cookie, so a renamed folder keeps
   its ids and extracted content. A queue overflow triggers a full
   reconcile.
3. **Importers.** Importers run on one thread at idle CPU and I/O priority.
   At most four batches wait for the writer. After reading a file, the
   importer drops its pages from the page cache, unless the file changed
   in the last ten minutes. A result is discarded if the file changed
   while it was being read.

Measured on the whole home folder: 175k items, 31k with content, a 160 MB
database and about 15 s for a full content import. The daemon uses about
18 MB of RAM when idle. Queries take 2–15 ms, including the D-Bus round
trip.

## D-Bus API

Service `org.astrea.Index`, object `/org/astrea/Index`, interface
`org.astrea.Index1`:

- `Search(s query, u limit) → aa{sv}` (at most 2000 results) returns `path`, `name`, `folder`,
  `kind`, `mime`, `isDir`, `size`, `modified`, `match` (`name`, `content` or
  `filter`), and `lastUsed` and `title` when known.
- `Info(s path) → a{sv}` returns every stored attribute.
- `Status() → a{sv}` returns `state`, `items`, `pendingContent`,
  `withContent`, `revision`, `watches`, `crawlSeconds`, `crawledAt` and
  `roots`.
- `Reindex(s path)` reconciles `path`, or everything when `path` is empty.
- `NoteUsed(s path)` records that the user opened `path`.
- `Settings() → a{sv}` returns `roots`, `exclude` (the user's entries),
  `builtInExclusions`, `content` and `indexHidden`.
- `SetSettings(a{sv} changes) → a{sv}` changes any of `roots`, `exclude`,
  `content` and `indexHidden`. It keeps the file's other keys, refuses an
  invalid result, writes the file atomically and reindexes. Turning
  `content` off drops the stored text; turning it on queues the documents
  again.
- The signal `Changed(t revision)` is emitted at most twice a second.

## Install and run

CMake builds both binaries (`astrea-index` target) and installs the
systemd user unit and the D-Bus activation file. D-Bus activation starts
the daemon on the first query. For a development checkout:

```sh
ln -s ~/GitHub/Eclipse/build/release/Index/cargo/release/astrea-indexd ~/.local/bin/
ln -s ~/GitHub/Eclipse/build/release/Index/cargo/release/astrea-index ~/.local/bin/
ln -s ~/GitHub/Eclipse/Index/packaging/astrea-indexd.service ~/.config/systemd/user/
ln -s ~/GitHub/Eclipse/Index/packaging/org.astrea.Index.service ~/.local/share/dbus-1/services/
systemctl --user daemon-reload && systemctl --user enable --now astrea-indexd
```

The database is `$XDG_STATE_HOME/AstreaOS/index.sqlite`. It is derived
data: delete it to rebuild from scratch.

## Tests

```sh
CARGO_TARGET_DIR=/mnt/Aether/Desktop/GitHub/Eclipse-target cargo test --release
```

The tests cover the query parser, the store's ranking and filters, the
crawl exclusions, every importer, inotify translation, and end-to-end
engine runs: live creates, renames, moves in and out, deletes, and restart
reconciliation.
