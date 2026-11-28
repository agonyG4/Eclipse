#include <AstreaSDK/CApi.h>
#include <AstreaSDK/Core.hpp>

#include <QGuiApplication>
#include <QQmlEngine>

#include <cstring>

namespace {

int fail(const QString &message, char *error, unsigned long errorSize)
{
    if (error && errorSize > 0) {
        const QByteArray bytes = message.toUtf8();
        const auto length = std::min<unsigned long>(errorSize - 1, bytes.size());
        std::memcpy(error, bytes.constData(), length);
        error[length] = '\0';
    }
    return 0;
}

} // namespace

int astrea_sdk_initialize_qml_engine(void *engine, unsigned flags, char *error,
                                     unsigned long errorSize)
{
    if (error && errorSize > 0)
        error[0] = '\0';
    // QQmlEngine subclasses use single QObject inheritance, so the object
    // pointer is also its QObject pointer.
    auto *qmlEngine = qobject_cast<QQmlEngine *>(static_cast<QObject *>(engine));
    if (!qmlEngine)
        return fail(QStringLiteral("Not a QQmlEngine"), error, errorSize);
    QString message;
    if ((flags & ASTREA_SDK_ICONS) && !AstreaSDK::Core::initializeQmlEngine(*qmlEngine, &message))
        return fail(message, error, errorSize);
    if ((flags & ASTREA_SDK_THEME) && !AstreaSDK::Core::initializeTheme(*qmlEngine, &message))
        return fail(message, error, errorSize);
    return 1;
}

void astrea_sdk_set_keep_running_without_windows(int keepRunning)
{
    QGuiApplication::setQuitOnLastWindowClosed(!keepRunning);
}
