#include "apps/appidentity/SteamMetadataIndex.hpp"

#include <QDir>
#include <QFile>
#include <QReadLocker>
#include <QWriteLocker>

#include <cstdint>
#include <cstddef>

namespace {
struct RustSteamBytes { const uint8_t *data; size_t size; };
using SteamEmit = void (*)(void *, uint8_t, RustSteamBytes, RustSteamBytes, RustSteamBytes, RustSteamBytes);
extern "C" void astrea_scan_steam(RustSteamBytes home, SteamEmit emitField, void *context);
extern "C" void astrea_find_steam_icon(RustSteamBytes home, RustSteamBytes root, RustSteamBytes id,
    void (*emitPath)(void *, RustSteamBytes), void *context);

RustSteamBytes view(const QByteArray &bytes)
{
    return {reinterpret_cast<const uint8_t *>(bytes.constData()), static_cast<size_t>(bytes.size())};
}
QString text(RustSteamBytes bytes)
{
    return QString::fromUtf8(reinterpret_cast<const char *>(bytes.data), static_cast<qsizetype>(bytes.size));
}
QString path(RustSteamBytes bytes)
{
    return QFile::decodeName(QByteArray(reinterpret_cast<const char *>(bytes.data), static_cast<qsizetype>(bytes.size)));
}
struct ScanProjection {
    SteamAppSnapshot &snapshot;
    QStringList watched;
};
void project(void *context, uint8_t kind, RustSteamBytes a, RustSteamBytes b, RustSteamBytes c, RustSteamBytes d)
{
    auto &result = *static_cast<ScanProjection *>(context);
    switch (kind) {
    case 0: result.snapshot.steamRoot = path(a); break;
    case 1: result.snapshot.libraryPaths.append(path(a)); break;
    case 2: result.watched.append(path(a)); break;
    case 3: {
        SteamAppInfo app{text(a), text(b), text(c), path(d)};
        result.snapshot.apps.insert(app.appId, app);
        break;
    }
    default: break;
    }
}
} // namespace

SteamMetadataIndex::SteamMetadataIndex(QObject *parent)
    : QObject(parent), m_snapshot(std::make_shared<const SteamAppSnapshot>())
{
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &SteamMetadataIndex::onDirectoryChanged);
}

void SteamMetadataIndex::initialize(const QString &customHome) {
    m_homeDir = customHome.isEmpty() ? QDir::homePath() : customHome;
    scanSteam();
}

std::optional<SteamAppInfo> SteamMetadataIndex::getAppInfo(const QString &appId) const {
    QReadLocker lock(&m_snapshotLock);
    auto it = m_snapshot->apps.find(appId);
    if (it != m_snapshot->apps.end())
        return it.value();
    return std::nullopt;
}

QString SteamMetadataIndex::findIconPath(const QString &appId) const {
    QByteArray home, root;
    {
        QReadLocker lock(&m_snapshotLock);
        home = QFile::encodeName(m_snapshot->homeDir);
        root = QFile::encodeName(m_snapshot->steamRoot);
    }
    const QByteArray id = appId.toUtf8();
    QString result;
    astrea_find_steam_icon(view(home), view(root), view(id),
        [](void *context, RustSteamBytes bytes) { *static_cast<QString *>(context) = path(bytes); },
        &result);
    return result;
}

int SteamMetadataIndex::revision() const {
    QReadLocker lock(&m_snapshotLock);
    return static_cast<int>(m_snapshot->revision);
}

void SteamMetadataIndex::scanSteam()
{
    auto snap = std::make_shared<SteamAppSnapshot>();
    snap->homeDir = m_homeDir;
    {
        QReadLocker lock(&m_snapshotLock);
        snap->revision = m_snapshot->revision + 1;
    }
    ScanProjection result{*snap, {}};
    const QByteArray home = QFile::encodeName(m_homeDir);
    astrea_scan_steam(view(home), project, &result);

    // Keep the Qt filesystem watcher as an event-loop adapter only.
    const QStringList existing = m_watcher->directories();
    for (const QString &directory : existing) {
        if (!result.watched.contains(directory))
            m_watcher->removePath(directory);
    }
    for (const QString &directory : result.watched) {
        if (!existing.contains(directory))
            m_watcher->addPath(directory);
    }
    {
        QWriteLocker lock(&m_snapshotLock);
        m_snapshot = std::move(snap);
    }
    emit indexUpdated();
}

void SteamMetadataIndex::onDirectoryChanged(const QString &path) {
    Q_UNUSED(path);
    scanSteam();
}
