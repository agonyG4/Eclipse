#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

class QTimer;

// Pixel data sent through the image-data hint, keyed by notification image id.
// Shared with the QML image provider, which may read it off the GUI thread.
class NotificationImageStore {
public:
    void insert(const QString &key, const QImage &image);
    void remove(const QString &key);
    QImage image(const QString &key) const;

private:
    mutable QMutex m_mutex;
    QHash<QString, QImage> m_images;
};

class NotificationImageProvider final : public QQuickImageProvider {
public:
    explicit NotificationImageProvider(std::shared_ptr<NotificationImageStore> store);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    std::shared_ptr<NotificationImageStore> m_store;
};

class NotificationService final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
    Q_PROPERTY(QVariantList banners READ banners NOTIFY notificationsChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY notificationsChanged)
    Q_PROPERTY(bool historyOpen READ historyOpen WRITE setHistoryOpen NOTIFY historyOpenChanged)

public:
    struct AppInfo {
        QString displayName;
        QString icon;
        bool matchesDesktopEntry = false;
    };
    // Maps (desktop-entry hint, app name, sender pid) to the app's name and icon.
    using AppResolver = std::function<AppInfo(const QString &desktopEntry, const QString &appName,
                                              qint64 pid)>;

    static constexpr auto imageProviderId = "astrea-notification";

    explicit NotificationService(QObject *parent = nullptr);
    ~NotificationService() override;

    bool start();
    void setAppResolver(AppResolver resolver) { m_appResolver = std::move(resolver); }
    std::shared_ptr<NotificationImageStore> imageStore() const { return m_images; }

    QVariantList banners() const;
    QVariantList history() const;
    bool historyOpen() const { return m_historyOpen; }
    void setHistoryOpen(bool open);

    Q_INVOKABLE void dismiss(uint id);
    Q_INVOKABLE void invokeAction(uint id, const QString &action);
    Q_INVOKABLE void clearHistory();
    // Drops one card from the history; an active one is dismissed first.
    Q_INVOKABLE void removeFromHistory(uint id);
    // Pauses banner expiry while the pointer rests on the stack.
    Q_INVOKABLE void holdBanners(bool hold);

public slots:
    Q_SCRIPTABLE QStringList GetCapabilities() const;
    Q_SCRIPTABLE uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                             const QString &summary, const QString &body,
                             const QStringList &actions, const QVariantMap &hints, int expireTimeout);
    Q_SCRIPTABLE void CloseNotification(uint id);
    Q_SCRIPTABLE void GetServerInformation(QString &name, QString &vendor, QString &version,
                                           QString &specVersion) const;

signals:
    Q_SCRIPTABLE void NotificationClosed(uint id, uint reason);
    Q_SCRIPTABLE void ActionInvoked(uint id, const QString &actionKey);
    void notificationsChanged();
    void historyOpenChanged();

private:
    struct Entry {
        uint id = 0;
        QString owner;
        QVariantMap card;
        QTimer *timer = nullptr;
        int timeout = 0;
        int remaining = -1;
        QString imageKey;
        bool transient = false;
        bool resident = false;
        bool defaultAction = false;
    };

    qsizetype indexOf(uint id, const QString &owner = {}) const;
    void close(qsizetype index, uint reason);
    void dropImage(Entry &entry);
    void armTimer(Entry &entry);

    QDBusConnection m_bus;
    QList<Entry> m_entries;
    AppResolver m_appResolver;
    std::shared_ptr<NotificationImageStore> m_images = std::make_shared<NotificationImageStore>();
    uint m_nextId = 0;
    quint64 m_imageSerial = 0;
    bool m_registered = false;
    bool m_historyOpen = false;
    bool m_held = false;
};
