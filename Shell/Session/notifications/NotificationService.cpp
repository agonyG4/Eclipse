#include "NotificationService.hpp"

#include <QDateTime>
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QMutexLocker>
#include <QTimer>
#include <QUrl>

namespace {
const QString serviceName = QStringLiteral("org.freedesktop.Notifications");
const QString objectPath = QStringLiteral("/org/freedesktop/Notifications");
constexpr qsizetype maxBanners = 3;
constexpr qsizetype maxEntries = 50;
constexpr uint expired = 1;
constexpr uint dismissed = 2;
constexpr uint withdrawn = 3;
constexpr uint evicted = 4;
constexpr int minimumResumeMs = 1500;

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
    QMutexLocker lock(&m_mutex);
    m_images.insert(key, image);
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
    entry.defaultAction = false;
    for (qsizetype i = 0; i + 1 < actions.size(); i += 2) {
        if (actions[i] == QStringLiteral("default")) {
            entry.defaultAction = true;
            continue;
        }
        if (buttons.size() < 8) {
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
    entry.transient = hints.value(QStringLiteral("transient")).toBool();
    entry.resident = hints.value(QStringLiteral("resident")).toBool();
    entry.card = {
        {QStringLiteral("notificationId"), entry.id},
        {QStringLiteral("appName"), (appName.isEmpty() ? app.displayName : appName).left(256)},
        {QStringLiteral("appIcon"), iconSource(icon)},
        {QStringLiteral("image"), image},
        {QStringLiteral("summary"), summary.left(512)},
        {QStringLiteral("body"), body.left(4096)},
        {QStringLiteral("actions"), buttons},
        {QStringLiteral("defaultAction"), entry.defaultAction},
        {QStringLiteral("critical"), urgency == 2},
        {QStringLiteral("active"), true},
        {QStringLiteral("timestamp"), QDateTime::currentMSecsSinceEpoch()},
    };
    entry.timeout = expireTimeout < 0 ? (urgency == 2 ? 0 : 5000) : expireTimeout;
    armTimer(entry);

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
    bool known = action == QStringLiteral("default") && entry.defaultAction;
    const auto buttons = entry.card.value(QStringLiteral("actions")).toList();
    for (const auto &button : buttons)
        known = known || button.toMap().value(QStringLiteral("key")).toString() == action;
    if (!known)
        return;
    const bool resident = entry.resident;
    emit ActionInvoked(id, action);
    if (!resident)
        close(indexOf(id), dismissed);
}

void NotificationService::clearHistory()
{
    // Retain the D-Bus lifetime of active notifications that the user clears.
    for (auto &entry : m_entries) {
        if (!entry.timer)
            dropImage(entry);
    }
    m_entries.removeIf([](const Entry &entry) { return !entry.timer; });
    for (auto &entry : m_entries)
        entry.transient = true;
    emit notificationsChanged();
}

void NotificationService::removeFromHistory(uint id)
{
    for (qsizetype i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id != id)
            continue;
        m_entries[i].transient = true;
        if (m_entries.at(i).timer) {
            close(i, dismissed);
        } else {
            dropImage(m_entries[i]);
            m_entries.removeAt(i);
            emit notificationsChanged();
        }
        return;
    }
}

void NotificationService::holdBanners(bool hold)
{
    if (m_held == hold)
        return;
    m_held = hold;
    for (auto &entry : m_entries) {
        if (!entry.timer)
            continue;
        if (hold) {
            if (entry.timer->isActive()) {
                entry.remaining = entry.timer->remainingTime();
                entry.timer->stop();
            }
        } else if (entry.remaining >= 0) {
            entry.timer->start(qMax(entry.remaining, minimumResumeMs));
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
        entry.remaining = -1;
        entry.timer->stop();
        entry.timer->deleteLater();
        entry.timer = nullptr;
    }
    if (entry.transient || reason == withdrawn || reason == evicted) {
        dropImage(entry);
        m_entries.removeAt(index);
    } else {
        entry.card.insert(QStringLiteral("active"), false);
        entry.card.remove(QStringLiteral("actions"));
    }
    if (active)
        emit NotificationClosed(id, reason);
    emit notificationsChanged();
}
