#include "MicrophonePermissionPrompt.hpp"

#include "NotificationService.hpp"

#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>
#include <utility>

namespace {
constexpr auto metadataName = "astrea-microphone";

QString label(const char *english, const char *portuguese)
{
    return QLocale().language() == QLocale::Portuguese
        ? QString::fromUtf8(portuguese)
        : QString::fromUtf8(english);
}
}

MicrophonePermissionPrompt::MicrophonePermissionPrompt(NotificationService &notifications)
    : QObject(&notifications), m_notifications(notifications),
      m_tool(QStandardPaths::findExecutable(QStringLiteral("pw-metadata")))
{
    if (m_tool.isEmpty())
        return;

    m_reconnect.setSingleShot(true);
    m_reconnect.setInterval(2000);
    connect(&m_reconnect, &QTimer::timeout, this, [this] {
        m_monitor.start(m_tool, {"-m", "-n", metadataName}, QIODevice::ReadOnly);
    });
    connect(&m_monitor, &QProcess::readyReadStandardOutput,
            this, &MicrophonePermissionPrompt::readRequests);
    connect(&m_monitor, &QProcess::readyReadStandardError, this,
            [this] { m_monitor.readAllStandardError(); });
    connect(&m_monitor, &QProcess::finished, this, [this] {
        clearRequest();
        m_reconnect.start();
    });
    connect(&m_monitor, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            m_reconnect.start();
    });
    connect(&notifications, &NotificationService::ActionInvoked, this,
            [this](uint id, const QString &action) {
                if (id == m_notificationId)
                    decide(action);
            });
    connect(&notifications, &NotificationService::NotificationClosed, this,
            [this](uint id, uint) {
                if (id == m_notificationId)
                    decide(QStringLiteral("dismiss"));
            });
    m_monitor.start(m_tool, {"-m", "-n", metadataName}, QIODevice::ReadOnly);
}

MicrophonePermissionPrompt::~MicrophonePermissionPrompt()
{
    m_monitor.disconnect(this);
    if (m_monitor.state() != QProcess::NotRunning) {
        m_monitor.kill();
        m_monitor.waitForFinished(200);
    }
}

void MicrophonePermissionPrompt::readRequests()
{
    static const QRegularExpression requestPattern(
        QStringLiteral("^update: id:0 key:'request' value:'([0-9]{1,20})' type:'Spa:String'$"));
    while (m_monitor.canReadLine()) {
        const auto line = m_monitor.readLine().trimmed();
        const auto match = requestPattern.match(QString::fromLatin1(line));
        if (match.hasMatch()) {
            showRequest(match.captured(1).toLatin1());
        } else if (line.startsWith("remove: id:0 key:'request'")) {
            clearRequest();
        }
    }
}

void MicrophonePermissionPrompt::showRequest(const QByteArray &request)
{
    if (request == m_request)
        return;
    clearRequest();
    m_request = request;
    m_notificationId = m_notifications.Notify(
        QStringLiteral("Astrea"), 0, QStringLiteral("discord"),
        label("Allow Discord to use the microphone?", "Permitir que o Discord use o microfone?"),
        label("Discord is waiting for permission to record audio.",
              "O Discord está aguardando permissão para gravar áudio."),
        {"once", label("Allow once", "Permitir uma vez"),
         "always", label("Always allow", "Sempre permitir"),
         "deny", label("Deny", "Negar")},
        {{"transient", true}}, 18000);
}

void MicrophonePermissionPrompt::clearRequest()
{
    m_request.clear();
    const auto id = std::exchange(m_notificationId, 0u);
    if (id != 0)
        m_notifications.CloseNotification(id);
}

void MicrophonePermissionPrompt::decide(const QString &decision)
{
    if (m_request.isEmpty())
        return;
    if (decision != "once" && decision != "always" && decision != "deny" && decision != "dismiss")
        return;
    const auto request = std::exchange(m_request, {});
    m_notificationId = 0;
    QProcess::startDetached(m_tool, {"-n", metadataName, "0",
        QStringLiteral("decision.") + QString::fromLatin1(request), decision, "Spa:String"});
}
