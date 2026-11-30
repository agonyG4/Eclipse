#include "system/files/FileQuery.hpp"

#include "system/files/FileIndexService.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QElapsedTimer>
#include <QMimeDatabase>

namespace Astrea::System {
namespace {

const QString kService = QStringLiteral("org.astrea.Index");
const QString kPath = QStringLiteral("/org/astrea/Index");
const QString kInterface = QStringLiteral("org.astrea.Index1");
// A search that takes longer than this falls back to the local index.
constexpr int kTimeoutMs = 1500;
// After a failure the daemon is not asked again for this long.
constexpr qint64 kRetryMs = 30000;

QElapsedTimer &daemonFailedAt()
{
    static QElapsedTimer timer;
    return timer;
}

bool daemonUsable()
{
    const QElapsedTimer &failed = daemonFailedAt();
    return !failed.isValid() || failed.elapsed() >= kRetryMs;
}

QVariantMap withIcons(QVariantMap entry)
{
    static const QMimeDatabase mimes;
    const QString path = entry.value(QStringLiteral("path")).toString();
    QMimeType mime = mimes.mimeTypeForName(entry.value(QStringLiteral("mime")).toString());
    if (!mime.isValid() || mime.isDefault())
        mime = entry.value(QStringLiteral("isDir")).toBool()
            ? mimes.mimeTypeForName(QStringLiteral("inode/directory"))
            : mimes.mimeTypeForFile(path, QMimeDatabase::MatchExtension);
    entry.insert(QStringLiteral("icon"), mime.iconName());
    entry.insert(QStringLiteral("fallbackIcon"), mime.genericIconName());
    return entry;
}

} // namespace

FileQuery::FileQuery(QObject *parent)
    : QObject(parent)
{
    m_runTimer.setSingleShot(true);
    m_runTimer.setInterval(0);
    connect(&m_runTimer, &QTimer::timeout, this, &FileQuery::run);
    // Index changes arrive in bursts while files are written.
    m_changeTimer.setSingleShot(true);
    m_changeTimer.setInterval(300);
    connect(&m_changeTimer, &QTimer::timeout, this, &FileQuery::run);
    QDBusConnection::sessionBus().connect(kService, kPath, kInterface, QStringLiteral("Changed"), this,
                                          SLOT(onIndexChanged(qulonglong)));
    connect(FileIndexService::instance(), &FileIndexService::indexChanged, this, [this] {
        if (!m_indexed && m_active)
            m_changeTimer.start();
    });
}

void FileQuery::setText(const QString &text)
{
    if (m_text == text)
        return;
    m_text = text;
    emit textChanged();
    schedule();
}

void FileQuery::setLimit(int limit)
{
    limit = qBound(1, limit, 500);
    if (m_limit == limit)
        return;
    m_limit = limit;
    emit limitChanged();
    schedule();
}

void FileQuery::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    schedule();
}

void FileQuery::refresh()
{
    m_runTimer.stop();
    run();
}

void FileQuery::schedule()
{
    m_runTimer.start();
}

void FileQuery::onIndexChanged(qulonglong)
{
    if (m_active && m_indexed && m_text.trimmed().size() >= kMinimumLength)
        m_changeTimer.start();
}

void FileQuery::run()
{
    if (!m_active)
        return;
    const QString text = m_text.trimmed();
    const quint64 serial = ++m_serial;
    if (text.size() < kMinimumLength) {
        setSearching(false);
        setResults({});
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!daemonUsable() || !bus.isConnected()) {
        searchLocally(text);
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("Search"));
    call << text << quint32(m_limit);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, kTimeoutMs), this);
    setSearching(true);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, serial, text] {
        watcher->deleteLater();
        if (serial != m_serial)
            return; // a newer search replaced this one
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            daemonFailedAt().start();
            searchLocally(text);
            return;
        }
        QVariantList results;
        const auto argument = reply.arguments().constFirst().value<QDBusArgument>();
        argument.beginArray();
        while (!argument.atEnd()) {
            QVariantMap entry;
            argument >> entry;
            results.append(withIcons(entry));
        }
        argument.endArray();
        daemonFailedAt().invalidate();
        setIndexed(true);
        setSearching(false);
        setResults(results);
    });
}

void FileQuery::searchLocally(const QString &text)
{
    FileIndexService *index = FileIndexService::instance();
    index->refresh();
    setIndexed(false);
    setSearching(false);
    setResults(index->search(text, m_limit));
}

void FileQuery::setResults(QVariantList results)
{
    if (m_results == results)
        return;
    m_results = std::move(results);
    emit resultsChanged();
}

void FileQuery::setSearching(bool searching)
{
    if (m_searching == searching)
        return;
    m_searching = searching;
    emit searchingChanged();
}

void FileQuery::setIndexed(bool indexed)
{
    if (m_indexed == indexed)
        return;
    m_indexed = indexed;
    emit indexedChanged();
}

} // namespace Astrea::System
