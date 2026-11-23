#include "ApplicationsBackend.hpp"
#include "ApplicationPermissions.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QThread>
#include <algorithm>

namespace
{
bool inside(const QString &path, const QString &root)
{
    const auto canonical = QFileInfo(path).canonicalFilePath();
    const auto base = QFileInfo(root).canonicalFilePath();
    return !base.isEmpty() && canonical.startsWith(base + "/");
}
QString field(const QString &fileName, const QString &key)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
        NativeSettings::fail(file.errorString());
    bool active = false;
    for (const auto &line : QString::fromUtf8(file.read(1024 * 1024)).split('\n')) {
        if (line.startsWith('['))
            active = line.trimmed() == "[Desktop Entry]";
        if (active && line.startsWith(key + "="))
            return line.mid(key.size() + 1).trimmed();
    }
    return {};
}
QString microphonePolicy(const NativeSettings::Runner &run, const QString &executable)
{
    if (executable.isEmpty())
        return {};
    static const QRegularExpression pattern(
        QStringLiteral("(?m)^update: id:0 key:'policy' value:'(ask|always|deny|off)' type:'Spa:String'$"));
    const auto reply = run(executable, {"-n", "astrea-microphone"}, 1000);
    return reply.code == 0 ? pattern.match(reply.out).captured(1) : QString{};
}

QString localized(const QString &fallback, const QHash<QString, QString> &names)
{
    const auto locale = QLocale().name();
    return names.value(locale, names.value(locale.section('_', 0, 0), fallback));
}
bool token(const QString &value)
{
    return QRegularExpression("^[A-Za-z0-9][A-Za-z0-9_.+@-]*$").match(value).hasMatch();
}
} // namespace
ApplicationsBackend::ApplicationsBackend(QString dataHome, QStringList dataDirs, QString desktop,
                                         NativeSettings::Runner runner)
    : m_dataHome(std::move(dataHome)), m_dataDirs(std::move(dataDirs)),
      m_desktop(std::move(desktop)), m_runner(std::move(runner))
{
}
ApplicationsBackend ApplicationsBackend::system()
{
    auto roots = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    const auto home = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    roots.removeAll(home);
    roots.append(home + "/flatpak/exports/share");
    roots.append("/var/lib/flatpak/exports/share");
    return {home, roots, QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)};
}
QList<DesktopEntryRecord> ApplicationsBackend::records() const
{
    QList<DesktopEntryRecord> result;
    QSet<QString> seen;
    auto roots = m_dataDirs;
    roots.prepend(m_dataHome);
    for (const auto &root : roots) {
        const auto apps = QDir(root).filePath("applications");
        QDirIterator it(apps, {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const auto path = it.next();
            if (QFileInfo(path).size() > 1024 * 1024)
                continue;
            auto id = QDir(apps).relativeFilePath(path);
            id.replace('/', '-');
            id.chop(8);
            if (seen.contains(id))
                continue;
            seen.insert(id);
            const auto entry = DesktopEntryParser::parse(path, apps);
            if (!entry || entry->hidden || entry->noDisplay)
                continue;
            if (!entry->tryExec.isEmpty() &&
                QStandardPaths::findExecutable(entry->tryExec).isEmpty())
                continue;
            result.append(*entry);
        }
    }
    std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return result;
}
DesktopEntryRecord ApplicationsBackend::resolve(const QString &id) const
{
    for (const auto &record : records())
        if (record.id == id)
            return record;
    NativeSettings::fail("Application is no longer in the installed desktop catalog: " + id);
}
QVariantList ApplicationsBackend::inventory() const
{
    QVariantList list;
    for (const auto &record : records()) {
        const bool flatpak = !field(record.sourceFilePath, "X-Flatpak").isEmpty();
        const QString source = flatpak ? "Flatpak"
            : inside(record.sourceFilePath, m_dataHome + "/applications") ? "User" : "System";
        list.append(QVariantMap{
            {"id", record.id},
            {"name", localized(record.name, record.localizedNames)},
            {"description", localized(record.comment, record.localizedComments)},
            {"category", record.categories.isEmpty() ? "Application" : record.categories[0]},
            {"source", source},
            {"file", record.sourceFilePath},
            {"icon", record.icon}});
    }
    return list;
}
QVariantMap ApplicationsBackend::details(const QString &id) const
{
    const auto record = resolve(id);
    QVariantMap result{{"id", record.id},
                       {"name", localized(record.name, record.localizedNames)},
                       {"description", localized(record.comment, record.localizedComments)},
                       {"file", record.sourceFilePath},
                       {"icon", record.icon},
                       {"kind", "Desktop application"},
                       {"size", "Not available"},
                       {"privacy", "Native application: permissions are not isolated per app."},
                       {"privacyNote", "Native applications are not sandboxed per application. Access is controlled by the system and the application."},
                       {"privacyItems", QVariantList{}},
                       {"canUninstall", false},
                       {"target", ""},
                       {"actionLabel", "Uninstall"}};
    auto fp = field(record.sourceFilePath, "X-Flatpak");
    const auto flatpak = QStandardPaths::findExecutable("flatpak");
    if (token(fp) && !flatpak.isEmpty()) {
        const QString installation =
            inside(record.sourceFilePath, m_dataHome + "/flatpak") ? "--user" : "--system";
        const auto info = m_runner(flatpak, {"info", installation, "--show-size", "--", fp}, 10000);
        if (info.code == 0) {
            result["kind"] = "Flatpak";
            result["size"] = info.out;
            result["method"] = "flatpak";
            result["target"] = fp;
            result["installation"] = installation;
            result["canUninstall"] = true;
        }
    } else if (inside(record.sourceFilePath, m_dataHome + "/applications")) {
        result["method"] = "launcher";
        result["target"] = record.sourceFilePath;
        result["canUninstall"] = true;
        result["actionLabel"] = "Remove launcher";
    } else {
        const auto pacman = QStandardPaths::findExecutable("pacman");
        if (!pacman.isEmpty()) {
            const auto owner = m_runner(pacman, {"-Qoq", "--", record.sourceFilePath}, 10000);
            const auto package = owner.out.trimmed();
            if (owner.code == 0 && token(package)) {
                result["method"] = "package";
                result["target"] = package;
                const QStringList protectedPackages = {
                    "eclipse", "astrea", "astrea-settings", "pacman",        "glibc", "systemd",
                    "sudo",    "polkit", "linux",           "linux-cachyos", "base"};
                result["canUninstall"] = !protectedPackages.contains(package) &&
                                         !QStandardPaths::findExecutable("pkexec").isEmpty();
                const auto info = m_runner(pacman, {"-Qi", "--", package}, 10000);
                const auto match =
                    QRegularExpression("Installed Size\\s*:\\s*([^\\n]+)").match(info.out);
                if (match.hasMatch())
                    result["size"] = match.captured(1).trimmed();
            }
        }
    }
    result["canEditFlatpak"] = false;
    const bool sandboxed = token(fp);
    result["isFlatpak"] = sandboxed;
    const ApplicationPermissions permissions(m_runner);
    if (sandboxed)
    {
        result["privacyNote"] =
            "Flatpak changes apply after restarting the app. Audio server access may include "
            "microphones; broad device access may bypass camera portal decisions.";
        try
        {
            const auto state = permissions.flatpakSnapshot(
                fp, inside(record.sourceFilePath, m_dataHome + "/flatpak") ? "--user" : "--system");
            for (auto it = state.cbegin(); it != state.cend(); ++it)
                result[it.key()] = it.value();
        }
        catch (const std::exception &error)
        {
            result["flatpakError"] = QString::fromUtf8(error.what());
        }
    }
    try
    {
        const auto state = permissions.portalSnapshot(sandboxed ? fp : record.id, sandboxed);
        for (auto it = state.cbegin(); it != state.cend(); ++it)
            result[it.key()] = it.value();
    }
    catch (const std::exception &error)
    {
        result["portalAvailable"] = false;
        result["portalError"] = QString::fromUtf8(error.what());
    }
    if (!sandboxed && record.id == "discord") {
        try {
            result["microphonePolicy"] = microphonePolicy(
                m_runner, QStandardPaths::findExecutable("pw-metadata"));
        } catch (const std::exception &) {
            // This optional policy is unavailable if PipeWire cannot be reached.
        }
    }
    if (id.startsWith("astrea-settings") || record.exec.contains("steam://rungameid/"))
        result["canUninstall"] = false;
    const auto identity = QFileInfo(record.sourceFilePath).canonicalFilePath() + "\n" +
                          result.value("method").toString() + "\n" +
                          result.value("installation").toString() + "\n" +
                          result.value("target").toString();
    result["removalToken"] = QString::fromLatin1(
        QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex());
    return result;
}
QPair<QString, bool> ApplicationsBackend::permissionIdentity(const QString &id) const
{
    const auto record = resolve(id);
    const auto app = field(record.sourceFilePath, "X-Flatpak");
    if (!app.isEmpty() && !token(app))
        NativeSettings::fail("Invalid Flatpak application identity");
    return {app.isEmpty() ? record.id : app, !app.isEmpty()};
}
void ApplicationsBackend::setFlatpakPermission(const QString &id, const QString &key,
                                               const QString &value) const
{
    const auto [app, sandboxed] = permissionIdentity(id);
    if (!sandboxed)
        NativeSettings::fail("This application is not a Flatpak");
    ApplicationPermissions(m_runner).setFlatpak(app, key, value);
}
void ApplicationsBackend::resetFlatpakPermissions(const QString &id) const
{
    const auto [app, sandboxed] = permissionIdentity(id);
    if (!sandboxed)
        NativeSettings::fail("This application is not a Flatpak");
    ApplicationPermissions(m_runner).resetFlatpak(app);
}
void ApplicationsBackend::setPortalPermission(const QString &id, const QString &key,
                                              const QString &value) const
{
    const auto [app, sandboxed] = permissionIdentity(id);
    ApplicationPermissions(m_runner).setPortal(app, sandboxed, key, value);
}
void ApplicationsBackend::revokePortalSession(const QString &id, const QString &table,
                                              const QString &token) const
{
    const auto [app, sandboxed] = permissionIdentity(id);
    Q_UNUSED(sandboxed);
    ApplicationPermissions(m_runner).revokeSession(app, table, token);
}
void ApplicationsBackend::setMicrophonePolicy(const QString &id, const QString &mode) const
{
    const auto [app, sandboxed] = permissionIdentity(id);
    if (sandboxed || app != "discord" || !QStringList{"ask", "always", "deny", "off"}.contains(mode))
        NativeSettings::fail("Unsupported microphone policy");
    const auto executable = QStandardPaths::findExecutable("pw-metadata");
    if (microphonePolicy(m_runner, executable).isEmpty())
        NativeSettings::fail("Microphone policy is not active");
    const auto reply = m_runner(executable, {"-n", "astrea-microphone", "0", "set-policy",
                                              mode, "Spa:String"}, 1000);
    if (reply.code != 0)
        NativeSettings::fail("Could not set microphone policy: " + reply.error);
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (microphonePolicy(m_runner, executable) == mode)
            return;
        QThread::msleep(30);
    }
    NativeSettings::fail("WirePlumber did not confirm the microphone policy");
}

QString ApplicationsBackend::location(const QString &id) const
{
    return QFileInfo(resolve(id).sourceFilePath).absolutePath();
}
void ApplicationsBackend::shortcut(const QString &id) const
{
    const auto record = resolve(id);
    if (m_desktop.isEmpty() || m_desktop == QDir::homePath())
        NativeSettings::fail("No desktop directory is configured");
    if (!QDir().mkpath(m_desktop))
        NativeSettings::fail("Cannot create desktop directory");
    const auto target = QDir(m_desktop).filePath(QFileInfo(record.sourceFilePath).fileName());
    // QFile::copy refuses existing files, including symlinks. Never overwrite a user's shortcut.
    if (!QFile::copy(record.sourceFilePath, target))
        NativeSettings::fail("Shortcut already exists or could not be created: " + target);
    if (!QFile::setPermissions(target, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                           QFile::ReadGroup | QFile::ReadOther))
        NativeSettings::fail("Shortcut copied, but executable permission could not be set");
}
void ApplicationsBackend::uninstall(const QString &id, const QString &expectedTarget) const
{
    const auto current = details(id);
    if (!current["canUninstall"].toBool() || current["removalToken"].toString() != expectedTarget)
        NativeSettings::fail(
            "Application removal target changed or is protected. Refresh its details.");
    const auto method = current["method"].toString();
    const auto target = current["target"].toString();
    NativeSettings::CommandResult outcome;
    if (method == "launcher") {
        if (!inside(target, m_dataHome + "/applications") || !QFile::remove(target))
            NativeSettings::fail("Could not remove the user launcher");
        return;
    }
    if (method == "flatpak")
        outcome = m_runner(
            QStandardPaths::findExecutable("flatpak"),
            {"uninstall", current["installation"].toString(), "--assumeyes", "--app", "--", target},
            120000);
    else if (method == "package")
        outcome = m_runner(
            QStandardPaths::findExecutable("pkexec"),
            {QStandardPaths::findExecutable("pacman"), "-R", "--noconfirm", "--", target}, 120000);
    else
        NativeSettings::fail("Unsupported removal method");
    if (outcome.code != 0)
        NativeSettings::fail("Removal failed: " + outcome.error + " " + outcome.out);
}
