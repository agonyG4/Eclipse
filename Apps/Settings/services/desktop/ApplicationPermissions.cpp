#include "ApplicationPermissions.hpp"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QRegularExpression>
#include <QStandardPaths>

namespace
{
using Permissions = QMap<QString, QStringList>;
const QString portalPrefix = QStringLiteral("org.freedesktop.portal.");
const QString storeInterface = QStringLiteral("org.freedesktop.impl.portal.PermissionStore");
struct Capability
{
    const char *key;
    const char *name;
    const char *description;
    const char *option;
};
const Capability capabilities[] = {
    {"shared:network", "Network", "Share the host network.", "share"},
    {"shared:ipc", "Shared memory", "Share the host IPC namespace.", "share"},
    {"sockets:wayland", "Wayland", "Connect to the Wayland display.", "socket"},
    {"sockets:x11", "X11", "X11 access can expose other X11 applications.", "socket"},
    {"sockets:fallback-x11", "X11 fallback", "Use X11 when Wayland is unavailable.", "socket"},
    {"sockets:pulseaudio", "Audio server",
     "Allows playback and may also allow microphone recording.", "socket"},
    {"sockets:session-bus", "Full session bus", "Bypasses individual session service restrictions.",
     "socket"},
    {"sockets:system-bus", "Full system bus", "Bypasses individual system service restrictions.",
     "socket"},
    {"devices:all", "All devices", "Broad device access may include cameras and input devices.",
     "device"},
    {"devices:dri", "Graphics devices", "GPU rendering and acceleration.", "device"},
    {"devices:kvm", "Virtualization", "Access the KVM virtualization device.", "device"},
};
struct Portal
{
    const char *key;
    const char *name;
    const char *interface;
    const char *table;
    const char *id;
    bool ask;
};
const Portal portals[] = {
    // Camera's OpenPipeWireRemote requires a stored allow decision; ask breaks it.
    // Same workaround as Plasma's flatpak-kcm (KDE bug 524418).
    {"camera", "Camera", "Camera", "devices", "camera", false},
    {"notifications", "Notifications", "Notification", "notifications",
     "notification", false},
    {"screenshot", "Non-interactive screenshots", "Screenshot", "screenshot", "screenshot", true},
};
void validateApp(const QString &app)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.+@-]*$"));
    if (!pattern.match(app).hasMatch() || app.contains('\n'))
        NativeSettings::fail("Invalid application identity");
}
bool validFilesystem(const QString &path)
{
    static const QRegularExpression invalid(QStringLiteral("[\\x00-\\x1f\\x7f;:\\\\]"));
    return !path.isEmpty() && path.size() <= 4096 && !invalid.match(path).hasMatch() &&
           (path.startsWith('/') || path.startsWith("~/") || path == "home" || path == "host" ||
            path == "host-os" || path == "host-etc" ||
            QRegularExpression("^xdg-(desktop|documents|download|music|pictures|public-share|"
                               "templates|videos|config|cache|data|run)(/[^\\r\\n]*)?$")
                .match(path)
                .hasMatch());
}
QStringList listValue(const QString &raw)
{
    QStringList list;
    QString value;
    bool escape = false;
    for (const auto ch : raw)
    {
        if (escape)
        {
            value += ch == 's'   ? QChar(' ')
                     : ch == 'n' ? QChar('\n')
                     : ch == 't' ? QChar('\t')
                     : ch == 'r' ? QChar('\r')
                                 : ch;
            escape = false;
        }
        else if (ch == '\\')
        {
            escape = true;
        }
        else if (ch == ';')
        {
            if (!value.isEmpty())
                list.append(value);
            value.clear();
        }
        else
        {
            value += ch;
        }
    }
    if (escape)
        value += '\\';
    if (!value.isEmpty())
        list.append(value);
    return list;
}
void requireReply(const ApplicationPermissions::PortalReply &reply)
{
    if (!reply.errorName.isEmpty())
        NativeSettings::fail("Portal permissions: " + reply.errorName + ": " + reply.error);
}
bool notFound(const ApplicationPermissions::PortalReply &reply)
{
    return reply.errorName == "org.freedesktop.portal.Error.NotFound";
}
} // namespace
ApplicationPermissions::ApplicationPermissions(NativeSettings::Runner runner, PortalCall portal)
    : m_runner(std::move(runner)), m_portal(std::move(portal))
{
}

QVariantMap ApplicationPermissions::flatpakSnapshot(const QString &app,
                                                    const QString &installation) const
{
    validateApp(app);
    if (installation != "--user" && installation != "--system")
        NativeSettings::fail("Unsupported Flatpak installation");
    const auto executable = QStandardPaths::findExecutable("flatpak");
    if (executable.isEmpty())
        NativeSettings::fail("Flatpak is unavailable");
    const auto result =
        m_runner(executable, {"info", installation, "--show-permissions", "--", app}, 10000);
    if (result.code != 0)
        NativeSettings::fail("Could not read Flatpak permissions: " + result.error);
    QMap<QString, QMap<QString, QString>> sections;
    QString section;
    for (const auto &line : result.out.split('\n'))
    {
        const auto trimmed = line.trimmed();
        if (trimmed.startsWith('[') && trimmed.endsWith(']'))
        {
            section = trimmed.mid(1, trimmed.size() - 2);
            sections[section];
            continue;
        }
        const auto equal = line.indexOf('=');
        if (equal > 0)
            sections[section][line.left(equal).trimmed()] = line.mid(equal + 1);
    }
    if (!result.out.trimmed().isEmpty() && sections.isEmpty())
        NativeSettings::fail("Invalid Flatpak permission metadata");
    const auto context = sections.value("Context");
    const auto devices = listValue(context.value("devices"));
    QVariantList controls, files, buses;
    for (const auto &capability : capabilities)
    {
        const QString key = QString::fromLatin1(capability.key);
        const auto group = key.section(':', 0, 0);
        const auto flag = key.section(':', 1);
        const auto values = listValue(context.value(group));
        const bool broadDevices = group == "devices" && flag != "all" && devices.contains("all");
        controls.append(QVariantMap{{"key", key},
                                    {"name", capability.name},
                                    {"description", capability.description},
                                    {"enabled", broadDevices || values.contains(flag)},
                                    {"editable", !broadDevices}});
    }
    for (auto entry : listValue(context.value("filesystems")))
    {
        QString mode = "rw";
        if (entry.startsWith('!'))
        {
            mode = "none";
            entry.remove(0, 1);
        }
        else if (entry.endsWith(":ro"))
        {
            mode = "ro";
            entry.chop(3);
        }
        else if (entry.endsWith(":rw"))
        {
            entry.chop(3);
        }
        else if (entry.endsWith(":create"))
        {
            mode = "create";
            entry.chop(7);
        }
        files.append(
            QVariantMap{{"key", entry}, {"mode", mode}, {"editable", validFilesystem(entry)}});
    }
    for (const auto &bus : {QStringLiteral("session"), QStringLiteral("system")})
    {
        const auto policies =
            sections.value(bus == "session" ? "Session Bus Policy" : "System Bus Policy");
        for (auto it = policies.cbegin(); it != policies.cend(); ++it)
            buses.append(QVariantMap{{"key", bus + ":" + it.key()},
                                     {"name", it.key()},
                                     {"bus", bus},
                                     {"mode", it.value()}});
    }
    return {{"flatpakItems", controls},
            {"filesystemItems", files},
            {"busItems", buses},
            {"canEditFlatpak", true},
            {"privacy", result.out}};
}
void ApplicationPermissions::overrideApp(const QString &app, const QString &option) const
{
    validateApp(app);
    const auto executable = QStandardPaths::findExecutable("flatpak");
    if (executable.isEmpty())
        NativeSettings::fail("Flatpak is unavailable");
    const auto result = m_runner(executable, {"override", "--user", option, "--", app}, 10000);
    if (result.code != 0)
        NativeSettings::fail("Could not change Flatpak access: " + result.error);
}
void ApplicationPermissions::setFlatpak(const QString &app, const QString &key,
                                        const QString &value) const
{
    validateApp(app);
    for (const auto &capability : capabilities)
    {
        if (key != QLatin1String(capability.key))
            continue;
        if (value != "true" && value != "false")
            NativeSettings::fail("Invalid capability value");
        const QString option = QString::fromLatin1(capability.option);
        const auto negative = option == "share"    ? "unshare"
                              : option == "socket" ? "nosocket"
                                                   : "nodevice";
        overrideApp(app, "--" + (value == "true" ? option : negative) + "=" + key.section(':', 1));
        return;
    }
    if (key.startsWith("filesystem:"))
    {
        const auto path = key.mid(11);
        if (!validFilesystem(path) || !QStringList{"none", "ro", "rw", "create"}.contains(value))
            NativeSettings::fail("Invalid filesystem permission");
        overrideApp(app, value == "none"
                             ? "--nofilesystem=" + path
                             : "--filesystem=" + path + (value == "rw" ? QString() : ":" + value));
        return;
    }
    if (key.startsWith("session:") || key.startsWith("system:"))
    {
        const auto name = key.section(':', 1);
        static const QRegularExpression busName(
            "^[A-Za-z_][A-Za-z0-9_-]*(\\.[A-Za-z_][A-Za-z0-9_-]*)+(\\.\\*)?$");
        if (name.size() > 255 || !busName.match(name).hasMatch() || name.contains('\n') ||
            !QStringList{"none", "talk", "own"}.contains(value))
            NativeSettings::fail("Invalid D-Bus permission");
        const QString prefix = key.startsWith("system:") ? "--system-" : "--";
        overrideApp(app, prefix + (value == "none" ? "no-talk" : value) + "-name=" + name);
        return;
    }
    NativeSettings::fail("Unsupported Flatpak permission");
}
void ApplicationPermissions::resetFlatpak(const QString &app) const
{
    overrideApp(app, "--reset");
}

ApplicationPermissions::PortalReply ApplicationPermissions::callPortal(bool store,
                                                                       const QString &method,
                                                                       const QVariantList &args)
{
    // Register once before decoding the PermissionStore a{sas} dictionary.
    static const auto registered = qDBusRegisterMetaType<Permissions>();
    Q_UNUSED(registered);
    auto message = QDBusMessage::createMethodCall(
        store ? storeInterface : "org.freedesktop.portal.Desktop",
        store ? "/org/freedesktop/impl/portal/PermissionStore" : "/org/freedesktop/portal/desktop",
        store ? storeInterface : "org.freedesktop.DBus.Properties", method);
    message.setArguments(args);
    const auto reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 2500);
    if (reply.type() == QDBusMessage::ErrorMessage)
        return {{}, reply.errorName(), reply.errorMessage()};
    auto values = reply.arguments();
    if (method == "Lookup" && !values.isEmpty())
    {
        QVariantMap normalized;
        const auto permissions = qdbus_cast<Permissions>(values[0]);
        for (auto it = permissions.cbegin(); it != permissions.cend(); ++it)
            normalized[it.key()] = it.value();
        values[0] = normalized;
    }
    else if (method == "GetAll" && !values.isEmpty())
    {
        values[0] = qdbus_cast<QVariantMap>(values[0]);
    }
    else if (method == "List" && !values.isEmpty())
    {
        values[0] = qdbus_cast<QStringList>(values[0]);
    }
    return {values, {}, {}};
}
QVariantMap ApplicationPermissions::lookup(const QString &table, const QString &id) const
{
    const auto reply = m_portal(true, "Lookup", {table, id});
    if (notFound(reply))
        return {};
    requireReply(reply);
    if (reply.values.isEmpty() || reply.values[0].metaType().id() != QMetaType::QVariantMap)
        NativeSettings::fail("Invalid permission store response");
    return reply.values[0].toMap();
}
bool ApplicationPermissions::supports(const QString &interface, uint minimumVersion) const
{
    const auto reply = m_portal(false, "GetAll", {portalPrefix + interface});
    if (reply.errorName == "org.freedesktop.DBus.Error.UnknownInterface" ||
        reply.errorName == "org.freedesktop.DBus.Error.InvalidArgs")
        return false;
    requireReply(reply);
    return !reply.values.isEmpty() &&
           reply.values[0].toMap().value("version").toUInt() >= minimumVersion;
}
QVariantMap ApplicationPermissions::portalSnapshot(const QString &app, bool sandboxed) const
{
    validateApp(app);
    QVariantList items, sessions;
    for (const auto &portal : portals)
    {
        if (!supports(portal.interface, QString::fromLatin1(portal.key) == "screenshot" ? 2 : 1))
            continue;
        const auto permissions = lookup(portal.table, portal.id);
        if (!sandboxed && !permissions.contains(app))
            continue;
        const auto saved = permissions.value(app).toStringList();
        const auto mode = saved.isEmpty() ? QStringLiteral("default")
                          : saved.size() == 1 && QStringList{"yes", "no", "ask"}.contains(saved[0])
                              ? saved[0]
                              : QStringLiteral("custom");
        QStringList modes{"default", "yes", "no"};
        if (portal.ask)
            modes.append("ask");
        items.append(QVariantMap{
            {"key", portal.key}, {"name", portal.name}, {"mode", mode}, {"modes", modes}});
    }
    for (const auto &table : {QStringLiteral("screencast"), QStringLiteral("remote-desktop")})
    {
        const auto reply = m_portal(true, "List", {table});
        if (notFound(reply))
            continue;
        requireReply(reply);
        if (reply.values.isEmpty())
            NativeSettings::fail("Invalid saved session response");
        for (const auto &id : reply.values[0].toStringList())
        {
            const auto permissions = lookup(table, id);
            if (permissions.contains(app))
                sessions.append(QVariantMap{
                    {"table", table},
                    {"id", id},
                    {"name", table == "screencast" ? "Screen sharing" : "Remote control"}});
        }
    }
    return {{"portalItems", items}, {"portalSessions", sessions}, {"portalAvailable", true}};
}
void ApplicationPermissions::setPortal(const QString &app, bool sandboxed, const QString &key,
                                       const QString &value) const
{
    validateApp(app);
    for (const auto &portal : portals)
    {
        if (key != QLatin1String(portal.key))
            continue;
        if (!supports(portal.interface, key == "screenshot" ? 2 : 1))
            NativeSettings::fail("This portal permission is unavailable for this application");
        const auto permissions = lookup(portal.table, portal.id);
        if (!sandboxed && !permissions.contains(app))
            NativeSettings::fail("No portal decision recorded under this application identity");
        if (!QStringList{"default", "yes", "no"}.contains(value) && !(portal.ask && value == "ask"))
            NativeSettings::fail("Unsupported portal decision");
        if (value == "default")
        {
            if (!permissions.contains(app))
                return;
            requireReply(m_portal(true, "DeletePermission", {portal.table, portal.id, app}));
        }
        else
        {
            requireReply(m_portal(true, "SetPermission",
                                  {portal.table, true, portal.id, app, QStringList{value}}));
        }
        return;
    }
    NativeSettings::fail("Unsupported portal permission");
}
void ApplicationPermissions::revokeSession(const QString &app, const QString &table,
                                           const QString &id) const
{
    validateApp(app);
    if ((table != "screencast" && table != "remote-desktop") || id.isEmpty() || id.size() > 4096)
        NativeSettings::fail("Invalid saved session");
    if (!lookup(table, id).contains(app))
        NativeSettings::fail("Saved session no longer belongs to this application");
    requireReply(m_portal(true, "DeletePermission", {table, id, app}));
}
