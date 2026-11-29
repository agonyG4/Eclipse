#include "system/session/SessionActions.hpp"

#include <astrea_system_backend/src/session_actions.cxx.h>

#include <QCoreApplication>
#include <QJSEngine>
#include <QPointer>
#include <QProcess>

namespace Astrea::System {

SessionActions::SessionActions(QObject *parent)
    : QObject(parent),
      m_sessionId(qEnvironmentVariable("XDG_SESSION_ID")),
      m_starter([](const QString &program, const QStringList &arguments) {
          return QProcess::startDetached(program, arguments);
      })
{
}

SessionActions *SessionActions::instance()
{
    static QPointer<SessionActions> shared;
    if (!shared)
        shared = new SessionActions(QCoreApplication::instance());
    return shared;
}

SessionActions *SessionActions::create(QQmlEngine *, QJSEngine *)
{
    SessionActions *actions = instance();
    QJSEngine::setObjectOwnership(actions, QJSEngine::CppOwnership);
    return actions;
}

SessionActions::Command SessionActions::command(const QString &action, const QString &sessionId)
{
    const RustSession::SessionCommand rust = RustSession::session_command(action, sessionId);
    return {rust.valid, rust.action, rust.program, rust.arguments};
}

bool SessionActions::perform(const QString &action)
{
    const Command next = command(action, m_sessionId);
    if (!next.valid)
        return false;
    emit aboutToPerform(next.action);
    if (!m_starter || !m_starter(next.program, next.arguments))
        return false;
    emit performed(next.action);
    return true;
}

} // namespace Astrea::System
