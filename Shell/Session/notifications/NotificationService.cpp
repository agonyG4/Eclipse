#include "NotificationService.hpp"

#include <QDateTime>

#include <QDBusMessage>
#include <QTimer>

namespace {
const QString serviceName = QStringLiteral("org.freedesktop.Notifications");
const QString objectPath = QStringLiteral("/org/freedesktop/Notifications");
constexpr qsizetype maxBanners = 3;
constexpr qsizetype maxEntries = 50;
constexpr uint expired = 1;
constexpr uint dismissed = 2;
constexpr uint withdrawn = 3;
constexpr uint evicted = 4;
}

NotificationService::NotificationService(QObject *parent)
    : QObject(parent), m_bus(QDBusConnection::sessionBus())
{
}

NotificationService::~NotificationService()
{
    if (m_registered) {
        m_bus.unregisterService(serviceName);
        m_bus.unregisterObject(objectPath);
    }
}

bool NotificationService::start()
{
    if (m_registered)
        return true;
    if (!m_bus.registerObject(objectPath, this,
            QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals))
        return false;
    m_registered = m_bus.registerService(serviceName);
    if (!m_registered)
        m_bus.unregisterObject(objectPath);
    return m_registered;
}

QStringList NotificationService::GetCapabilities() const
{
    return {QStringLiteral("actions"), QStringLiteral("body")};
}

void NotificationService::GetServerInformation(QString &name, QString &vendor, QString &version,
                                                QString &specVersion) const
{
    name = QStringLiteral("Eclipse");
    vendor = QStringLiteral("Astrea");
    version = QStringLiteral(ASTREA_NOTIFICATION_SERVER_VERSION);
    specVersion = QStringLiteral("1.3");
}

uint NotificationService::Notify(const QString &appName, uint replacesId, const QString &appIcon,
                                 const QString &summary, const QString &body,
                                 const QStringList &actions, const QVariantMap &hints, int expireTimeout)
{
    const QString owner = calledFromDBus() ? message().service() : QString{};
    const qsizetype existing = indexOf(replacesId, owner);
    Entry entry;
    if (existing >= 0) {
        entry = m_entries.takeAt(existing);
    } else {
        do {
            ++m_nextId;
        } while (m_nextId == 0 || indexOf(m_nextId) >= 0);
        entry.id = m_nextId;
        entry.owner = owner;
        entry.timer = new QTimer(this);
        entry.timer->setSingleShot(true);
        connect(entry.timer, &QTimer::timeout, this, [this, id = entry.id] {
            close(indexOf(id), expired);
        });
    }

    QVariantList buttons;
    for (qsizetype i = 0; i + 1 < actions.size() && buttons.size() < 8; i += 2) {
        buttons.append(QVariantMap{
            {QStringLiteral("key"), actions[i]},
            {QStringLiteral("label"), actions[i + 1].left(128)}
        });
    }

    const int urgency = hints.value(QStringLiteral("urgency"), 1).toInt();
    entry.transient = hints.value(QStringLiteral("transient")).toBool();
    entry.resident = hints.value(QStringLiteral("resident")).toBool();
    entry.card = {
        {QStringLiteral("notificationId"), entry.id},
        {QStringLiteral("appName"), appName.left(256)},
        {QStringLiteral("appIcon"), appIcon.left(1024)},
        {QStringLiteral("summary"), summary.left(512)},
        {QStringLiteral("body"), body.left(4096)},
        {QStringLiteral("actions"), buttons},
        {QStringLiteral("critical"), urgency == 2},
        {QStringLiteral("active"), true},
        {QStringLiteral("timestamp"), QDateTime::currentMSecsSinceEpoch()},
    };
    const int timeout = expireTimeout < 0 ? (urgency == 2 ? 0 : 5000) : expireTimeout;
    entry.timer->stop();
    if (timeout > 0)
        entry.timer->start(timeout);

    m_entries.prepend(entry);
    if (m_entries.size() > maxEntries)
        close(m_entries.size() - 1, evicted);
    else
        emit notificationsChanged();
    return entry.id;
}

void NotificationService::CloseNotification(uint id)
{
    const qsizetype index = indexOf(id, calledFromDBus() ? message().service() : QString{});
    if (index < 0) {
        if (calledFromDBus())
            sendErrorReply(QDBusError::Failed, QStringLiteral("Notification does not exist"));
        return;
    }
    close(index, withdrawn);
}

QVariantList NotificationService::banners() const
{
    QVariantList cards;
    for (const auto &entry : m_entries) {
        if (entry.timer)
            cards.append(entry.card);
        if (cards.size() == maxBanners)
            break;
    }
    return cards;
}

QVariantList NotificationService::history() const
{
    QVariantList cards;
    for (const auto &entry : m_entries) {
        if (!entry.transient)
            cards.append(entry.card);
    }
    return cards;
}

void NotificationService::setHistoryOpen(bool open)
{
    if (m_historyOpen == open)
        return;
    m_historyOpen = open;
    emit historyOpenChanged();
}

void NotificationService::dismiss(uint id)
{
    close(indexOf(id), dismissed);
}

void NotificationService::invokeAction(uint id, const QString &action)
{
    const qsizetype index = indexOf(id);
    if (index < 0)
        return;
    const auto &entry = m_entries.at(index);
    const auto buttons = entry.card.value(QStringLiteral("actions")).toList();
    for (const auto &button : buttons) {
        if (button.toMap().value(QStringLiteral("key")).toString() != action)
            continue;
        const bool resident = entry.resident;
        emit ActionInvoked(id, action);
        if (!resident)
            close(indexOf(id), dismissed);
        return;
    }
}

void NotificationService::clearHistory()
{
    // Retain the D-Bus lifetime of active notifications that the user clears.
    m_entries.removeIf([](const Entry &entry) { return !entry.timer; });
    for (auto &entry : m_entries)
        entry.transient = true;
    emit notificationsChanged();
}

qsizetype NotificationService::indexOf(uint id, const QString &owner) const
{
    if (!id)
        return -1;
    for (qsizetype i = 0; i < m_entries.size(); ++i) {
        const auto &entry = m_entries.at(i);
        if (entry.timer && entry.id == id && (owner.isEmpty() || entry.owner == owner))
            return i;
    }
    return -1;
}

void NotificationService::close(qsizetype index, uint reason)
{
    if (index < 0)
        return;
    auto &entry = m_entries[index];
    const uint id = entry.id;
    const bool active = entry.timer;
    if (active) {
        entry.timer->stop();
        entry.timer->deleteLater();
        entry.timer = nullptr;
    }
    if (entry.transient || reason == withdrawn || reason == evicted) {
        m_entries.removeAt(index);
    } else {
        entry.card.insert(QStringLiteral("active"), false);
        entry.card.remove(QStringLiteral("actions"));
    }
    if (active)
        emit NotificationClosed(id, reason);
    emit notificationsChanged();
}
