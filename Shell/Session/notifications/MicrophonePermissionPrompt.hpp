#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>

class NotificationService;

// Renders requests from the optional Astrea WirePlumber policy using the
// shell's existing notification surface and action controls.
class MicrophonePermissionPrompt final : public QObject {
public:
    explicit MicrophonePermissionPrompt(NotificationService &notifications);
    ~MicrophonePermissionPrompt() override;

private:
    void readRequests();
    void showRequest(const QByteArray &request);
    void clearRequest();
    void decide(const QString &decision);

    NotificationService &m_notifications;
    QProcess m_monitor;
    QTimer m_reconnect;
    QString m_tool;
    QByteArray m_request;
    uint m_notificationId = 0;
};
