#include "system/files/FileIndexSettings.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QUrl>

namespace Astrea::System {
namespace {

const QString kService = QStringLiteral("org.astrea.Index");
const QString kPath = QStringLiteral("/org/astrea/Index");
const QString kInterface = QStringLiteral("org.astrea.Index1");
constexpr int kTimeoutMs = 5000;
// While indexing runs the counts move; afterwards Changed signals suffice.
constexpr int kStatusIntervalMs = 1500;

QVariantMap mapFrom(const QDBusMessage &reply)
{
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    return qdbus_cast<QVariantMap>(reply.arguments().constFirst());
}

QStringList stringsFrom(const QVariant &value)
{
    if (value.canConvert<QDBusArgument>())
        return qdbus_cast<QStringList>(value.value<QDBusArgument>());
    return value.toStringList();
}

} // namespace

FileIndexSettings::FileIndexSettings(QObject *parent)
    : QObject(parent)
{
    m_statusTimer.setInterval(kStatusIntervalMs);
    connect(&m_statusTimer, &QTimer::timeout, this, &FileIndexSettings::readStatus);
    QDBusConnection::sessionBus().connect(kService, kPath, kInterface, QStringLiteral("Changed"), this,
                                          SLOT(onIndexChanged(qulonglong)));
    refresh();
}

void FileIndexSettings::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    if (m_active)
        refresh();
    else
        m_statusTimer.stop();
}

QString FileIndexSettings::localPath(const QString &pathOrUrl)
{
    QString path = pathOrUrl.trimmed();
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(path).toLocalFile();
    if (path.isEmpty())
        return {};
    path = QDir::cleanPath(path);
    return path;
}

void FileIndexSettings::addExclusion(const QString &pathOrUrl)
{
    const QString path = localPath(pathOrUrl);
    if (path.isEmpty())
        return;
    QStringList excluded = m_excluded;
    excluded.append(path);
    change({{QStringLiteral("exclude"), excluded}});
}

void FileIndexSettings::removeExclusion(const QString &entry)
{
    QStringList excluded = m_excluded;
    if (excluded.removeAll(entry) == 0)
        return;
    change({{QStringLiteral("exclude"), excluded}});
}

void FileIndexSettings::addRoot(const QString &pathOrUrl)
{
    const QString path = localPath(pathOrUrl);
    if (path.isEmpty())
        return;
    QStringList roots = m_roots;
    roots.append(path);
    change({{QStringLiteral("roots"), roots}});
}

void FileIndexSettings::removeRoot(const QString &entry)
{
    QStringList roots = m_roots;
    if (roots.removeAll(entry) == 0)
        return;
    change({{QStringLiteral("roots"), roots}});
}

void FileIndexSettings::setContent(bool content)
{
    change({{QStringLiteral("content"), content}});
}

void FileIndexSettings::setIndexHidden(bool indexHidden)
{
    change({{QStringLiteral("indexHidden"), indexHidden}});
}

void FileIndexSettings::reindex()
{
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("Reindex"));
    call << QString();
    QDBusConnection::sessionBus().asyncCall(call, kTimeoutMs);
    QTimer::singleShot(300, this, &FileIndexSettings::readStatus);
}

void FileIndexSettings::refresh()
{
    readSettings();
    readStatus();
}

void FileIndexSettings::onIndexChanged(qulonglong)
{
    if (m_active && !m_statusTimer.isActive())
        readStatus();
}

void FileIndexSettings::readSettings()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        setAvailable(false);
        return;
    }
    const QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("Settings"));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, kTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage) {
            setAvailable(false);
            return;
        }
        applySettings(mapFrom(reply));
    });
}

void FileIndexSettings::readStatus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        setAvailable(false);
        return;
    }
    const QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("Status"));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, kTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage) {
            setAvailable(false);
            m_statusTimer.stop();
            return;
        }
        const QVariantMap status = mapFrom(reply);
        m_state = status.value(QStringLiteral("state")).toString();
        m_items = status.value(QStringLiteral("items")).toLongLong();
        m_withContent = status.value(QStringLiteral("withContent")).toLongLong();
        m_pendingContent = status.value(QStringLiteral("pendingContent")).toLongLong();
        m_available = true;
        emit changed();
        // Poll while indexing moves; the Changed signal covers the rest.
        const bool moving = m_state != QLatin1String("ready") || m_pendingContent > 0;
        if (m_active && moving)
            m_statusTimer.start();
        else
            m_statusTimer.stop();
    });
}

void FileIndexSettings::applySettings(const QVariantMap &settings)
{
    if (settings.isEmpty())
        return;
    m_roots = stringsFrom(settings.value(QStringLiteral("roots")));
    m_excluded = stringsFrom(settings.value(QStringLiteral("exclude")));
    m_builtInExclusions = stringsFrom(settings.value(QStringLiteral("builtInExclusions")));
    m_content = settings.value(QStringLiteral("content"), true).toBool();
    m_indexHidden = settings.value(QStringLiteral("indexHidden")).toBool();
    m_available = true;
    emit changed();
}

void FileIndexSettings::change(const QVariantMap &changes)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        setLastError(tr("The file index service is not available."));
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("SetSettings"));
    call << changes;
    setBusy(true);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, kTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        setBusy(false);
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage) {
            setLastError(reply.errorMessage().isEmpty() ? tr("The change could not be saved.")
                                                        : reply.errorMessage());
            return;
        }
        setLastError({});
        applySettings(mapFrom(reply));
        QTimer::singleShot(300, this, &FileIndexSettings::readStatus);
    });
}

void FileIndexSettings::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void FileIndexSettings::setLastError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}

void FileIndexSettings::setAvailable(bool available)
{
    if (m_available == available)
        return;
    m_available = available;
    emit changed();
}

} // namespace Astrea::System
