#pragma once

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <functional>

class QJSEngine;
class QQmlEngine;

namespace Astrea::System {

// Session and power actions for every shell surface (Start menu, Topbar,
// Spotlight...): lock, sleep, restart, shut down and log out. One per
// process (instance()), also the QML singleton Astrea.System.SessionActions.
// The action-to-logind-command mapping lives in Rust
// (astrea_system_backend session_actions); this starts it detached.
class SessionActions final : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SessionActions)
    QML_SINGLETON
    // Logging out needs the logind session ($XDG_SESSION_ID).
    Q_PROPERTY(bool canLogOut READ canLogOut CONSTANT)

public:
    struct Command {
        bool valid = false;
        QString action;
        QString program;
        QStringList arguments;
    };
    using Starter = std::function<bool(const QString &program, const QStringList &arguments)>;
    using Launcher = std::function<bool()>;

    explicit SessionActions(QObject *parent = nullptr);

    static SessionActions *instance();
    static SessionActions *create(QQmlEngine *, QJSEngine *);
    // "lock", "sleep" (suspend), "restart" (reboot), "shutdown" (poweroff)
    // or "logout"; aliases in parentheses are accepted too.
    static Command command(const QString &action, const QString &sessionId);

    bool canLogOut() const { return !m_sessionId.isEmpty(); }

    // Tests replace the process starter and the session id.
    void setStarter(Starter starter) { m_starter = std::move(starter); }
    void setSessionId(const QString &sessionId) { m_sessionId = sessionId; }
    // How Settings opens; the shell sets the Bar's launcher.
    void setSettingsLauncher(Launcher launcher) { m_settingsLauncher = std::move(launcher); }

    // The XDG folder for "home", "documents", "downloads", "pictures",
    // "music" or "videos"; empty for anything else.
    static QString folderPath(const QString &key);

    // Emits aboutToPerform (surfaces close themselves) and starts the
    // command; false for an unknown action or a failed start.
    Q_INVOKABLE bool perform(const QString &action);
    Q_INVOKABLE bool lock() { return perform(QStringLiteral("lock")); }
    Q_INVOKABLE bool sleep() { return perform(QStringLiteral("sleep")); }
    Q_INVOKABLE bool restart() { return perform(QStringLiteral("restart")); }
    Q_INVOKABLE bool shutDown() { return perform(QStringLiteral("shutdown")); }
    Q_INVOKABLE bool logOut() { return perform(QStringLiteral("logout")); }
    Q_INVOKABLE bool openSettings();
    Q_INVOKABLE bool openFolder(const QString &key);
    // Any action Astrea.Shared SystemActions.js lists: a session action,
    // "settings" or a user folder. Surfaces close themselves when it is true.
    Q_INVOKABLE bool run(const QString &key);

signals:
    void aboutToPerform(const QString &action);
    void performed(const QString &action);

private:
    QString m_sessionId;
    Starter m_starter;
    Launcher m_settingsLauncher;
};

} // namespace Astrea::System
