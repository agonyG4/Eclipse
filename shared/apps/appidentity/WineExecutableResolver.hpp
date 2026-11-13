#pragma once

#include <QString>

class WineExecutableResolver {
public:
    static QString parseExeStem(const QString &cmdline, const QString &className);

    // Process whose argv[0] names `exeName` (case-insensitive basename, either
    // path separator). Needed when the window's pid is a proxy such as
    // xwayland-satellite rather than the Wine process itself. Returns 0 when
    // none matches; prefers `preferredPid` when it matches.
    static qint64 findProcessForExe(const QString &exeName, qint64 preferredPid,
                                    const QString &procRoot = QStringLiteral("/proc"));

    // Host path of the executable a Wine process runs: argv[0] translated
    // through the prefix's dosdevices (C:\..., Z:\...), or a Unix path.
    static QString hostExecutablePath(qint64 pid, const QString &procRoot = QStringLiteral("/proc"));

    // Translate a Windows path through `prefix`/dosdevices; empty if not one.
    static QString translateWindowsPath(const QString &windowsPath, const QString &prefix);
};
