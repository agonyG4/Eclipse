#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class QTimer;

class NotificationService final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
    Q_PROPERTY(QVariantList banners READ banners NOTIFY notificationsChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY notificationsChanged)
    Q_PROPERTY(bool historyOpen READ historyOpen WRITE setHistoryOpen NOTIFY historyOpenChanged)

public:
    explicit NotificationService(QObject *parent = nullptr);
    ~NotificationService() override;

    bool start();
    QVariantList banners() const;
    QVariantList history() const;
    bool historyOpen() const { return m_historyOpen; }
    void setHistoryOpen(bool open);

    Q_INVOKABLE void dismiss(uint id);
    Q_INVOKABLE void invokeAction(uint id, const QString &action);
    Q_INVOKABLE void clearHistory();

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
        bool transient = false;
        bool resident = false;
    };

    qsizetype indexOf(uint id, const QString &owner = {}) const;
    void close(qsizetype index, uint reason);

    QDBusConnection m_bus;
    QList<Entry> m_entries;
    uint m_nextId = 0;
    bool m_registered = false;
    bool m_historyOpen = false;
};
