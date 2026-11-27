#include "NotificationService.hpp"

#include <QDateTime>
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QMutexLocker>
#include <QTimer>
#include <QUrl>
#include <cstdint>
#include <cstddef>

namespace Astrea::NotificationPolicy {
struct Text { const char16_t *data; size_t size; };
Text view(const QString &s) { return {reinterpret_cast<const char16_t *>(s.utf16()), static_cast<size_t>(s.size())}; }
extern "C" State *astrea_notifications_new();
extern "C" void astrea_notifications_drop(State *);
extern "C" uint32_t astrea_notifications_reserve(State *, uint32_t, Text);
extern "C" uint32_t astrea_notifications_publish(State *, uint32_t, Text, uint8_t, uint8_t, uint8_t, const Text *, size_t);
extern "C" uint8_t astrea_notifications_active(const State *, uint32_t, Text);
extern "C" uint8_t astrea_notifications_close(State *, uint32_t, uint32_t);
extern "C" uint8_t astrea_notifications_remove_history(State *, uint32_t);
extern "C" void astrea_notifications_clear_history(State *, void (*)(void *, uint32_t), void *);
extern "C" void astrea_notifications_list(const State *, uint8_t, void (*)(void *, uint32_t), void *);
extern "C" uint8_t astrea_notifications_action(const State *, uint32_t, Text);
extern "C" int32_t astrea_notifications_timeout(int32_t, int32_t);
extern "C" int32_t astrea_notifications_resume(int32_t);
}
using namespace Astrea::NotificationPolicy;

namespace {
const QString serviceName = QStringLiteral("org.freedesktop.Notifications");
const QString objectPath = QStringLiteral("/org/freedesktop/Notifications");
constexpr uint expired = 1;
constexpr uint dismissed = 2;
constexpr uint withdrawn = 3;
constexpr uint evicted = 4;
constexpr quint8 foundFlag = 1, activeFlag = 2, removeFlag = 4;

bool isPathOrUrl(const QString &icon)
{
    return icon.startsWith(QLatin1Char('/')) || icon.contains(QStringLiteral("://"));
}

QString iconSource(const QString &icon)
{
    if (icon.startsWith(QLatin1Char('/')))
        return QUrl::fromLocalFile(icon).toString();
    return icon;
}

// image-data (iiibiiay): width, height, rowstride, has_alpha, bits_per_sample,
// channels, data. Only 8-bit RGB/RGBA is defined by the specification.
QImage decodeImageData(const QVariant &value)
{
    if (!value.canConvert<QDBusArgument>())
        return {};
    const auto argument = value.value<QDBusArgument>();
    int width = 0;
    int height = 0;
    int stride = 0;
    bool alpha = false;
    int bits = 0;
    int channels = 0;
    QByteArray data;
    argument.beginStructure();
    argument >> width >> height >> stride >> alpha >> bits >> channels >> data;
    argument.endStructure();
    if (width <= 0 || height <= 0 || width > 1024 || height > 1024 || bits != 8
        || channels != (alpha ? 4 : 3) || stride < width * channels
        || data.size() < qsizetype(stride) * (height - 1) + width * channels)
        return {};
    const QImage view(reinterpret_cast<const uchar *>(data.constData()), width, height, stride,
                      alpha ? QImage::Format_RGBA8888 : QImage::Format_RGB888);
    return view.copy();
}

QVariant firstHint(const QVariantMap &hints, std::initializer_list<const char *> names)
{
    for (const char *name : names) {
        const auto it = hints.constFind(QLatin1String(name));
        if (it != hints.constEnd())
            return it.value();
    }
    return {};
}
}

void NotificationImageStore::insert(const QString &key, const QImage &image)
{
    // Notification hints are displayed as 36 logical-pixel avatars.
    // Keep enough detail for HiDPI without retaining the original payload.
    constexpr int maxExtent = 128;
    const QImage thumbnail = image.width() > maxExtent || image.height() > maxExtent
        ? image.scaled(maxExtent, maxExtent, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        : image;
    QMutexLocker lock(&m_mutex);
    m_images.insert(key, thumbnail);
}

void NotificationImageStore::remove(const QString &key)
{
    QMutexLocker lock(&m_mutex);
    m_images.remove(key);
}

QImage NotificationImageStore::image(const QString &key) const
{
    QMutexLocker lock(&m_mutex);
    return m_images.value(key);
}

NotificationImageProvider::NotificationImageProvider(std::shared_ptr<NotificationImageStore> store)
    : QQuickImageProvider(QQuickImageProvider::Image), m_store(std::move(store))
{
}

QImage NotificationImageProvider::requestImage(const QString &id, QSize *size,
                                               const QSize &requestedSize)
{
    QImage image = m_store->image(id.section(QLatin1Char('?'), 0, 0));
    if (!image.isNull() && requestedSize.isValid())
        image = image.scaled(requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (size)
        *size = image.size();
    return image;
}

NotificationService::NotificationService(QObject *parent)
    : QObject(parent), m_bus(QDBusConnection::sessionBus()), m_state(astrea_notifications_new())
{
}

NotificationService::~NotificationService()
{
    astrea_notifications_drop(m_state);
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
    return {QStringLiteral("actions"), QStringLiteral("body"), QStringLiteral("icon-static")};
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
    const uint id = astrea_notifications_reserve(m_state, replacesId, view(owner));
    Entry entry = m_entries.take(id);
    entry.id = id;
    if (!entry.timer) {
        entry.timer = new QTimer(this);
        entry.timer->setSingleShot(true);
        connect(entry.timer, &QTimer::timeout, this, [this, id] {
            if (astrea_notifications_active(m_state, id, view(QString{})))
                close(id, expired);
        });
    }
    QVariantList buttons;
    QStringList actionKeys;
    bool defaultAction = false;
    for (qsizetype i = 0; i + 1 < actions.size(); i += 2) {
        if (actions[i] == QStringLiteral("default")) {
            defaultAction = true;
            continue;
        }
        if (buttons.size() < 8) {
            actionKeys.append(actions[i]);
            buttons.append(QVariantMap{
                {QStringLiteral("key"), actions[i]},
                {QStringLiteral("label"), actions[i + 1].left(128)}
            });
        }
    }

    const QString desktopEntry = hints.value(QStringLiteral("desktop-entry")).toString()
                                     .remove(QStringLiteral(".desktop"));
    AppInfo app;
    if (m_appResolver) {
        qint64 pid = 0;
        if (!owner.isEmpty() && m_bus.interface())
            pid = m_bus.interface()->servicePid(owner).value();
        app = m_appResolver(desktopEntry, appName, pid);
    }
    QString icon = appIcon.left(1024);
    if (icon.isEmpty() || app.matchesDesktopEntry)
        icon = app.icon;
    if (icon.isEmpty())
        icon = !desktopEntry.isEmpty() ? desktopEntry : appName.toLower();

    // The hint image (an avatar or a picture) leads the card; the app icon
    // then becomes a badge on it.
    dropImage(entry);
    QString image;
    const QImage pixels = decodeImageData(
        firstHint(hints, {"image-data", "image_data", "icon_data"}));
    if (!pixels.isNull()) {
        entry.imageKey = QStringLiteral("%1-%2").arg(entry.id).arg(++m_imageSerial);
        m_images->insert(entry.imageKey, pixels);
        image = QStringLiteral("image://%1/%2").arg(QLatin1String(imageProviderId), entry.imageKey);
    } else if (const QString path = firstHint(hints, {"image-path", "image_path"}).toString();
               !path.isEmpty()) {
        if (isPathOrUrl(path))
            image = iconSource(path);
        else if (appIcon.isEmpty())
            icon = path;
    }

    const int urgency = hints.value(QStringLiteral("urgency"), 1).toInt();
    const bool transient = hints.value(QStringLiteral("transient")).toBool();
    const bool resident = hints.value(QStringLiteral("resident")).toBool();
    entry.card = {
        {QStringLiteral("notificationId"), entry.id},
        {QStringLiteral("appName"), (appName.isEmpty() ? app.displayName : appName).left(256)},
        {QStringLiteral("appIcon"), iconSource(icon)},
        {QStringLiteral("image"), image},
        {QStringLiteral("summary"), summary.left(512)},
        {QStringLiteral("body"), body.left(4096)},
        {QStringLiteral("actions"), buttons},
        {QStringLiteral("defaultAction"), defaultAction},
        {QStringLiteral("critical"), urgency == 2},
        {QStringLiteral("active"), true},
        {QStringLiteral("timestamp"), QDateTime::currentMSecsSinceEpoch()},
    };
    entry.timeout = astrea_notifications_timeout(expireTimeout, urgency);
    armTimer(entry);
    m_entries.insert(id, std::move(entry));
    QVector<Text> keys;
    keys.reserve(actionKeys.size());
    for (const auto &key : actionKeys)
        keys.append(view(key));
    const uint evictedId = astrea_notifications_publish(m_state, id, view(owner), transient,
        resident, defaultAction, keys.constData(), static_cast<size_t>(keys.size()));
    if (evictedId)
        close(evictedId, evicted);
    else
        emit notificationsChanged();
    return id;
}

void NotificationService::CloseNotification(uint id)
{
    const QString owner = calledFromDBus() ? message().service() : QString{};
    if (!astrea_notifications_active(m_state, id, view(owner))) {
        if (calledFromDBus())
            sendErrorReply(QDBusError::Failed, QStringLiteral("Notification does not exist"));
        return;
    }
    close(id, withdrawn);
}

QList<uint> NotificationService::orderedIds(quint8 kind) const
{
    QList<uint> ids;
    astrea_notifications_list(m_state, kind, [](void *ctx, uint32_t id) {
        static_cast<QList<uint> *>(ctx)->append(id);
    }, &ids);
    return ids;
}

QVariantList NotificationService::banners() const
{
    QVariantList cards;
    for (const auto id : orderedIds(0))
        cards.append(m_entries.value(id).card);
    return cards;
}

QVariantList NotificationService::history() const
{
    QVariantList cards;
    for (const auto id : orderedIds(1))
        cards.append(m_entries.value(id).card);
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
    if (astrea_notifications_active(m_state, id, view(QString{})))
        close(id, dismissed);
}

void NotificationService::invokeAction(uint id, const QString &action)
{
    const auto decision = astrea_notifications_action(m_state, id, view(action));
    if (!decision)
        return;
    emit ActionInvoked(id, action);
    if (decision == 1 && astrea_notifications_active(m_state, id, view(QString{})))
        close(id, dismissed);
}

void NotificationService::clearHistory()
{
    QList<uint> removed;
    astrea_notifications_clear_history(m_state, [](void *ctx, uint32_t id) {
        static_cast<QList<uint> *>(ctx)->append(id);
    }, &removed);
    for (const uint id : removed) {
        auto entry = m_entries.take(id);
        dropImage(entry);
    }
    emit notificationsChanged();
}

void NotificationService::removeFromHistory(uint id)
{
    applyClose(id, dismissed, astrea_notifications_remove_history(m_state, id));
}

void NotificationService::holdBanners(bool hold)
{
    if (m_held == hold)
        return;
    m_held = hold;
    for (const uint id : orderedIds(2)) {
        auto &entry = m_entries[id];
        if (!entry.timer)
            continue;
        if (hold) {
            if (entry.timer->isActive()) {
                entry.remaining = entry.timer->remainingTime();
                entry.timer->stop();
            }
        } else if (entry.remaining >= 0) {
            entry.timer->start(astrea_notifications_resume(entry.remaining));
            entry.remaining = -1;
        }
    }
}

void NotificationService::armTimer(Entry &entry)
{
    entry.timer->stop();
    entry.remaining = -1;
    if (entry.timeout <= 0)
        return;
    if (m_held)
        entry.remaining = entry.timeout;
    else
        entry.timer->start(entry.timeout);
}

void NotificationService::dropImage(Entry &entry)
{
    if (entry.imageKey.isEmpty())
        return;
    m_images->remove(entry.imageKey);
    entry.imageKey.clear();
}

void NotificationService::close(uint id, uint reason)
{
    applyClose(id, reason, astrea_notifications_close(m_state, id, reason));
}

void NotificationService::applyClose(uint id, uint reason, quint8 flags)
{
    if (!(flags & foundFlag))
        return;
    auto it = m_entries.find(id);
    if (it == m_entries.end())
        return;
    auto &entry = it.value();
    if (entry.timer) {
        entry.remaining = -1;
        entry.timer->stop();
        entry.timer->deleteLater();
        entry.timer = nullptr;
    }
    if (flags & removeFlag) {
        dropImage(entry);
        m_entries.erase(it);
    } else {
        entry.card.insert(QStringLiteral("active"), false);
        entry.card.remove(QStringLiteral("actions"));
    }
    if (flags & activeFlag)
        emit NotificationClosed(id, reason);
    emit notificationsChanged();
}
