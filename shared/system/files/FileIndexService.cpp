#include "system/files/FileIndexService.hpp"

#include <astrea_system_backend/src/file_index.cxx.h>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QMimeDatabase>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <optional>

namespace Astrea::System {

struct FileIndexService::Index {
    rust::Box<RustFiles::FileIndex> files = RustFiles::empty_file_index();
    std::shared_ptr<rust::Box<RustFiles::IndexCancel>> cancel;
};

FileIndexService::FileIndexService(QObject *parent)
    : QObject(parent), m_index(std::make_unique<Index>())
{
}

FileIndexService::~FileIndexService()
{
    if (m_thread) {
        (*m_index->cancel)->cancel();
        m_thread->wait();
    }
}

FileIndexService *FileIndexService::instance()
{
    static QPointer<FileIndexService> shared;
    if (!shared)
        shared = new FileIndexService(QCoreApplication::instance());
    return shared;
}

FileIndexService *FileIndexService::create(QQmlEngine *, QJSEngine *)
{
    FileIndexService *service = instance();
    QJSEngine::setObjectOwnership(service, QJSEngine::CppOwnership);
    return service;
}

QStringList FileIndexService::defaultRoots()
{
    QStringList roots;
    for (const auto location : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation,
                                QStandardPaths::DownloadLocation, QStandardPaths::PicturesLocation,
                                QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) {
        const QString path = QStandardPaths::writableLocation(location);
        if (!path.isEmpty() && path != QDir::homePath() && !roots.contains(path))
            roots.append(path);
    }
    return roots;
}

int FileIndexService::count() const
{
    return int(m_index->files->len());
}

void FileIndexService::setRoots(const QStringList &roots)
{
    m_roots = roots;
    m_customRoots = true;
    m_builtAt = {};
}

void FileIndexService::setLimits(int maximumDepth, int maximumEntries)
{
    m_maximumDepth = qMax(1, maximumDepth);
    m_maximumEntries = qMax(1, maximumEntries);
    m_builtAt = {};
}

void FileIndexService::refresh()
{
    if (m_builtAt.isValid() && m_builtAt.secsTo(QDateTime::currentDateTime()) < 60)
        return;
    rebuild();
}

void FileIndexService::rebuild()
{
    if (m_thread)
        return;
    const QStringList roots = m_customRoots ? m_roots : defaultRoots();
    const auto depth = quint32(m_maximumDepth);
    const auto entries = quint32(m_maximumEntries);
    auto cancel = std::make_shared<rust::Box<RustFiles::IndexCancel>>(RustFiles::new_index_cancel());
    auto result = std::make_shared<std::optional<rust::Box<RustFiles::FileIndex>>>();
    m_index->cancel = cancel;
    m_thread = QThread::create([roots, depth, entries, cancel, result] {
        *result = RustFiles::build_file_index(roots, depth, entries, **cancel);
    });
    // The destructor cancels and waits; parenting also reclaims the thread
    // object if no queued finished callback runs.
    m_thread->setParent(this);
    connect(m_thread, &QThread::finished, this, [this, result] {
        m_thread->deleteLater();
        m_thread = nullptr;
        if (result->has_value()) {
            m_index->files = std::move(**result);
            m_builtAt = QDateTime::currentDateTime();
            ++m_revision;
            emit indexChanged();
        }
        emit indexingChanged();
    });
    m_thread->start(QThread::LowPriority);
    emit indexingChanged();
}

QVariantList FileIndexService::search(const QString &query, int limit) const
{
    QVariantList result;
    if (limit <= 0)
        return result;
    static const QMimeDatabase mimes;
    const auto hits = m_index->files->search(query, quint32(limit), QDir::homePath());
    for (const auto &hit : hits) {
        const QMimeType mime = hit.is_dir
            ? mimes.mimeTypeForName(QStringLiteral("inode/directory"))
            : mimes.mimeTypeForFile(hit.path, QMimeDatabase::MatchExtension);
        result.append(QVariantMap{{QStringLiteral("name"), hit.name},
                                  {QStringLiteral("path"), hit.path},
                                  {QStringLiteral("folder"), hit.folder},
                                  {QStringLiteral("icon"), mime.iconName()},
                                  {QStringLiteral("fallbackIcon"), mime.genericIconName()},
                                  {QStringLiteral("isDir"), hit.is_dir}});
    }
    return result;
}

bool FileIndexService::open(const QString &path) const
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return false;
    if (!QProcess::startDetached(QStringLiteral("xdg-open"), {path}))
        return false;
    // Tell the file index (when it runs) so recently opened files rank higher.
    QDBusMessage used = QDBusMessage::createMethodCall(
        QStringLiteral("org.astrea.Index"), QStringLiteral("/org/astrea/Index"),
        QStringLiteral("org.astrea.Index1"), QStringLiteral("NoteUsed"));
    used << QFileInfo(path).absoluteFilePath();
    used.setAutoStartService(false);
    QDBusConnection::sessionBus().send(used);
    return true;
}

bool FileIndexService::reveal(const QString &path) const
{
    const QFileInfo info(path);
    if (path.isEmpty() || !info.exists())
        return false;
    QDBusMessage show = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("/org/freedesktop/FileManager1"),
        QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("ShowItems"));
    show << QStringList{QUrl::fromLocalFile(info.absoluteFilePath()).toString()} << QString();
    // send() succeeds even when nobody owns the name: ask the bus first.
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString fileManager = QStringLiteral("org.freedesktop.FileManager1");
    const bool available = bus.isConnected() && bus.interface()
        && (bus.interface()->isServiceRegistered(fileManager).value()
            || bus.interface()->activatableServiceNames().value().contains(fileManager));
    if (available && bus.send(show))
        return true;
    return QProcess::startDetached(QStringLiteral("xdg-open"), {info.absolutePath()});
}

} // namespace Astrea::System
