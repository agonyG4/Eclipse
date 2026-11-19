#include "core/DockTrash.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace {

constexpr int kRefreshDebounceMs = 120;

} // namespace

DockTrash::DockTrash(QObject *parent)
    : DockTrash(defaultFilesDirectory(), parent)
{
}

DockTrash::DockTrash(const QString &filesDirectory, QObject *parent)
    : QObject(parent), m_filesDirectory(filesDirectory),
      m_runner([](const QString &program, const QStringList &arguments) {
          return QProcess::startDetached(program, arguments);
      })
{
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(kRefreshDebounceMs);
    connect(&m_refreshTimer, &QTimer::timeout, this, &DockTrash::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
            &m_refreshTimer, qOverload<>(&QTimer::start));
    m_empty = computeEmpty();
    watch();
}

QString DockTrash::defaultFilesDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/Trash/files");
}

void DockTrash::setFilesDirectory(const QString &filesDirectory)
{
    if (filesDirectory == m_filesDirectory)
        return;
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    m_filesDirectory = filesDirectory;
    watch();
    refresh();
}

bool DockTrash::computeEmpty() const
{
    const QDir directory(m_filesDirectory);
    return !directory.exists()
        || directory.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden
                             | QDir::System);
}

void DockTrash::watch()
{
    // The trash directory appears with the first trashed file, so also watch
    // the closest existing ancestors to notice it being created and removed.
    QStringList wanted;
    QString path = QDir(m_filesDirectory).absolutePath();
    wanted.append(path);
    for (int level = 0; level < 2; ++level) {
        path = QFileInfo(path).absolutePath();
        wanted.append(path);
    }
    const QStringList watched = m_watcher.directories();
    for (const QString &path : wanted) {
        if (QFileInfo(path).isDir() && !watched.contains(path))
            m_watcher.addPath(path);
    }
}

void DockTrash::refresh()
{
    watch();
    const bool empty = computeEmpty();
    if (empty == m_empty)
        return;
    m_empty = empty;
    emit emptyChanged();
}

bool DockTrash::open()
{
    const QString trashUrl = QStringLiteral("trash:///");
    // gio resolves the default file manager the way the rest of the desktop
    // does; xdg-open covers systems without it.
    if (m_runner(QStringLiteral("gio"), {QStringLiteral("open"), trashUrl}))
        return true;
    return m_runner(QStringLiteral("xdg-open"), {trashUrl});
}

bool DockTrash::emptyTrash()
{
    return m_runner(QStringLiteral("gio"), {QStringLiteral("trash"), QStringLiteral("--empty")});
}

QStringList DockTrash::localPathsFromUrls(const QStringList &urls)
{
    QStringList paths;
    for (const QString &entry : urls) {
        const QString trimmed = entry.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')))
            continue;
        QString path;
        if (trimmed.startsWith(QLatin1Char('/'))) {
            path = trimmed;
        } else {
            const QUrl url(trimmed);
            if (!url.isLocalFile())
                continue;
            path = url.toLocalFile();
        }
        if (QDir::isAbsolutePath(path) && !paths.contains(path))
            paths.append(path);
    }
    return paths;
}

int DockTrash::moveToTrash(const QStringList &localPaths)
{
    int moved = 0;
    for (const QString &path : localPaths) {
        if (!QDir::isAbsolutePath(path) || !QFileInfo::exists(path))
            continue;
        if (QFile::moveToTrash(path))
            ++moved;
    }
    if (moved > 0)
        refresh();
    return moved;
}
