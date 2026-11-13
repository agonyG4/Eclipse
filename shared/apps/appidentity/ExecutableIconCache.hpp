#pragma once

#include <QString>

// Icons embedded in executables (Windows .exe, AppImage), extracted once by
// the astrea-file-icon thumbnailer and kept as PNGs under
// $XDG_CACHE_HOME/astrea/app-icons. Blocking: call from a worker thread.
class ExecutableIconCache {
public:
    // Cached PNG of the icon embedded in `executable`; empty when it has none
    // or the extractor is unavailable. Keyed by path, size and mtime.
    static QString iconForExecutable(const QString &executable);

    // Copy an icon file that is only reachable while an app runs (a mounted
    // AppImage's .DirIcon) into the cache, keyed by `identity`.
    static QString cacheIconFile(const QString &source, const QString &identity);

    static QString cacheDirectory();
};
