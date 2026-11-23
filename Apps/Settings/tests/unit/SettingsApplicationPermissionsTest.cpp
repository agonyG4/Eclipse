#include "services/desktop/ApplicationPermissions.hpp"
#include "services/desktop/ApplicationsBackend.hpp"
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QtTest>
#include <QScopeGuard>
#include <QStandardPaths>

namespace
{
QVariantMap row(const QVariantList &rows, const QString &key)
{
    for (const auto &entry : rows)
        if (entry.toMap().value("key").toString() == key)
            return entry.toMap();
    return {};
}
struct PortalFixture
{
    QMap<QString, QVariantMap> entries;
    QStringList interfaces{"Camera", "Notification", "Screenshot", "ScreenCast"};
    QList<QVariantList> writes;
    QString failure;
    ApplicationPermissions::PortalReply call(bool store, const QString &method,
                                             const QVariantList &args)
    {
        if (!failure.isEmpty())
            return {{}, "org.freedesktop.DBus.Error.AccessDenied", failure};
        if (!store)
        {
            const auto name = args[0].toString().section('.', -1);
            if (!interfaces.contains(name))
                return {{}, "org.freedesktop.DBus.Error.UnknownInterface", "Not supported"};
            return {{QVariantMap{{"version", name == "Screenshot" ? 2u : 1u}}}, {}, {}};
        }
        const auto table = args[0].toString();
        if (method == "List")
        {
            QStringList ids;
            for (auto it = entries.cbegin(); it != entries.cend(); ++it)
                if (it.key().startsWith(table + "/"))
                    ids.append(it.key().mid(table.size() + 1));
            return {{ids}, {}, {}};
        }
        const auto key = table + "/" + args[method == "SetPermission" ? 2 : 1].toString();
        if (method == "Lookup")
        {
            if (!entries.contains(key))
                return {{}, "org.freedesktop.portal.Error.NotFound", "No entry"};
            return {{entries[key], QVariant()}, {}, {}};
        }
        writes.append(QVariantList{method} + args);
        if (method == "SetPermission")
            entries[key][args[3].toString()] = args[4];
        else if (method == "DeletePermission")
            entries[key].remove(args[2].toString());
        else
            return {{}, "org.freedesktop.DBus.Error.UnknownMethod", "Unexpected mutation"};
        return {{}, {}, {}};
    }
};
} // namespace
class SettingsApplicationPermissionsTest : public QObject
{
    Q_OBJECT
  private slots:
    void flatpakReadsEffectiveAccessAndTargetsOnlyUserOverrides()
    {
        QList<QStringList> calls;
        QString permissions = "[Context]\nshared=network;\nsockets=pulseaudio;wayland;\n"
                              "devices=all;\nfilesystems=home:ro;!xdg-documents;\n"
                              "[Session Bus Policy]\norg.example.Service=talk\n"
                              "[Environment]\nKEEP=unchanged\n";
        auto runner = [&](const QString &, const QStringList &args, int) {
            calls.append(args);
            return NativeSettings::CommandResult{
                0, args.contains("--show-permissions") ? permissions : QString(), {}};
        };
        ApplicationPermissions service(runner);
        auto state = service.flatpakSnapshot("org.example.App", "--system");
        const auto controls = state["flatpakItems"].toList();
        QVERIFY(row(controls, "shared:network")["enabled"].toBool());
        QVERIFY(row(controls, "devices:all")["enabled"].toBool());
        // A broad device grant includes graphics even without a separate dri entry.
        QVERIFY(row(controls, "devices:dri")["enabled"].toBool());
        QCOMPARE(row(state["filesystemItems"].toList(), "home")["mode"].toString(), QString("ro"));
        QCOMPARE(row(state["filesystemItems"].toList(), "xdg-documents")["mode"].toString(),
                 QString("none"));
        QCOMPARE(row(state["busItems"].toList(), "session:org.example.Service")["mode"].toString(),
                 QString("talk"));
        service.setFlatpak("org.example.App", "shared:network", "false");
        QCOMPARE(calls.last(),
                 (QStringList{"override", "--user", "--unshare=network", "--", "org.example.App"}));
        service.setFlatpak("org.example.App", "sockets:pulseaudio", "true");
        QCOMPARE(calls.last(), (QStringList{"override", "--user", "--socket=pulseaudio", "--",
                                            "org.example.App"}));
        service.setFlatpak("org.example.App", "filesystem:home", "ro");
        QCOMPARE(calls.last(), (QStringList{"override", "--user", "--filesystem=home:ro", "--",
                                            "org.example.App"}));
        service.setFlatpak("org.example.App", "session:org.example.Service", "none");
        QCOMPARE(calls.last(),
                 (QStringList{"override", "--user", "--no-talk-name=org.example.Service", "--",
                              "org.example.App"}));
        service.resetFlatpak("org.example.App");
        QCOMPARE(calls.last(),
                 (QStringList{"override", "--user", "--reset", "--", "org.example.App"}));
    }
    void actualFlatpakOverridesPreserveUnrelatedSettings()
    {
        const auto executable = QStandardPaths::findExecutable("flatpak");
        if (executable.isEmpty())
            QSKIP("Flatpak is not installed");
        QTemporaryDir dir;
        const auto previous = qgetenv("FLATPAK_USER_DIR");
        qputenv("FLATPAK_USER_DIR", dir.path().toUtf8());
        const auto restore = qScopeGuard([previous] {
            if (previous.isNull())
                qunsetenv("FLATPAK_USER_DIR");
            else
                qputenv("FLATPAK_USER_DIR", previous);
        });
        const auto initial = NativeSettings::run(
            executable, {"override", "--user", "--env=KEEP=unchanged",
                         "--filesystem=/tmp/fixture:ro", "--", "org.test.Permissions"});
        QCOMPARE(initial.code, 0);
        ApplicationPermissions service;
        service.setFlatpak("org.test.Permissions", "shared:network", "false");
        const auto saved = NativeSettings::run(
            executable, {"override", "--user", "--show", "--", "org.test.Permissions"});
        QCOMPARE(saved.code, 0);
        QVERIFY(saved.out.contains("KEEP=unchanged"));
        QVERIFY(saved.out.contains("/tmp/fixture:ro"));
        QVERIFY(saved.out.contains("!network"));
        service.setFlatpak("org.test.Permissions", "filesystem:/tmp/fixture", "rw");
        const auto updated = NativeSettings::run(
            executable, {"override", "--user", "--show", "--", "org.test.Permissions"});
        QVERIFY(updated.out.contains("KEEP=unchanged"));
        QVERIFY(updated.out.contains("filesystems=/tmp/fixture;"));
        service.resetFlatpak("org.test.Permissions");
        QVERIFY(!QFile::exists(dir.filePath("overrides/org.test.Permissions")));
    }
    void rejectsInvalidMutationsBeforeInvokingExternalCommands()
    {
        int writes = 0;
        ApplicationPermissions service([&](const QString &, const QStringList &, int) {
            ++writes;
            return NativeSettings::CommandResult{1, {}, "denied"};
        });
        for (const auto &key : {"devices:made-up", "filesystem:--env=BAD", "filesystem:/tmp/a;home",
                                "session:bad name", "shared:network\n"})
            QVERIFY_EXCEPTION_THROWN(service.setFlatpak("org.example.App", key, "true"),
                                     std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(service.setFlatpak("--global", "shared:network", "true"),
                                 std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(service.setFlatpak("org.example.App", "shared:network", "yes"),
                                 std::runtime_error);
        QCOMPARE(writes, 0);
        QVERIFY_EXCEPTION_THROWN(service.setFlatpak("org.example.App", "shared:network", "false"),
                                 std::runtime_error);
        QCOMPARE(writes, 1);
        QVERIFY_EXCEPTION_THROWN(service.flatpakSnapshot("org.example.App", "--system"),
                                 std::runtime_error);
    }
    void portalDecisionsPreserveOtherAppsAndDefaultDeletesOnlyOneDecision()
    {
        PortalFixture fixture;
        fixture.entries["devices/camera"] = {{"org.example.Other", QStringList{"yes"}}};
        ApplicationPermissions service(
            NativeSettings::run, [&](bool store, const QString &method, const QVariantList &args) {
                return fixture.call(store, method, args);
            });
        auto state = service.portalSnapshot("org.example.App", true);
        QCOMPARE(row(state["portalItems"].toList(), "camera")["mode"].toString(),
                 QString("default"));
        QVERIFY(
            !row(state["portalItems"].toList(), "camera")["modes"].toStringList().contains("ask"));
        QVERIFY(
            !row(state["portalItems"].toList(), "notifications")["modes"].toStringList().contains(
                "ask"));
        QVERIFY_EXCEPTION_THROWN(service.setPortal("org.example.App", true, "camera", "ask"), std::runtime_error);
        QVERIFY(row(state["portalItems"].toList(), "screenshot")["modes"].toStringList().contains("ask"));
        service.setPortal("org.example.App", true, "camera", "no");
        QCOMPARE(fixture.entries["devices/camera"].value("org.example.App").toStringList(),
                 QStringList{"no"});
        QCOMPARE(fixture.entries["devices/camera"].value("org.example.Other").toStringList(),
                 QStringList{"yes"});
        QCOMPARE(fixture.writes.last(), (QVariantList{"SetPermission", "devices", true, "camera",
                                                      "org.example.App", QStringList{"no"}}));
        service.setPortal("org.example.App", true, "camera", "default");
        QVERIFY(!fixture.entries["devices/camera"].contains("org.example.App"));
        QVERIFY(fixture.entries["devices/camera"].contains("org.example.Other"));
        QCOMPARE(fixture.writes.last(),
                 (QVariantList{"DeletePermission", "devices", "camera", "org.example.App"}));
        QVERIFY_EXCEPTION_THROWN(service.setPortal("org.example.App", true, "notifications", "ask"),
                                 std::runtime_error);
    }
    void nativeAndUnavailablePortalsDoNotOfferIneffectiveControls()
    {
        PortalFixture fixture;
        ApplicationPermissions service(
            NativeSettings::run, [&](bool store, const QString &method, const QVariantList &args) {
                return fixture.call(store, method, args);
            });
        QVERIFY(
            service.portalSnapshot("org.example.Native", false)["portalItems"].toList().isEmpty());
        fixture.entries["screenshot/screenshot"] = {{"org.example.Native", QStringList{"yes"}}};
        auto state = service.portalSnapshot("org.example.Native", false);
        QCOMPARE(state["portalItems"].toList().size(), 1);
        QCOMPARE(row(state["portalItems"].toList(), "screenshot")["mode"].toString(),
                 QString("yes"));
        fixture.entries["devices/camera"]["org.example.Native"] = QStringList{"no"};
        state = service.portalSnapshot("org.example.Native", false);
        QCOMPARE(state["portalItems"].toList().size(), 2);
        QCOMPARE(row(state["portalItems"].toList(), "camera")["mode"].toString(), QString("no"));
        service.setPortal("org.example.Native", false, "camera", "yes");
        QCOMPARE(fixture.entries["devices/camera"]["org.example.Native"].toStringList(), QStringList{"yes"});
        QVERIFY_EXCEPTION_THROWN(service.setPortal("org.example.OtherNative", false, "camera", "no"), std::runtime_error);
        fixture.entries["devices/camera"].remove("org.example.Native");
        fixture.writes.clear();
        fixture.interfaces.removeAll("Screenshot");
        QVERIFY(
            service.portalSnapshot("org.example.Native", false)["portalItems"].toList().isEmpty());
        QVERIFY_EXCEPTION_THROWN(service.setPortal("org.example.Native", false, "camera", "no"),
                                 std::runtime_error);
        QVERIFY(fixture.writes.isEmpty());
        fixture.failure = "Permission store unavailable";
        QVERIFY_EXCEPTION_THROWN(service.portalSnapshot("org.example.App", true),
                                 std::runtime_error);
    }
    void installedCatalogOwnsMutationIdentity()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.filePath("applications"));
        QFile entry(dir.filePath("applications/org.example.Desktop.desktop"));
        QVERIFY(entry.open(QIODevice::WriteOnly));
        entry.write(
            "[Desktop "
            "Entry]\nType=Application\nName=Demo\nExec=/bin/true\nX-Flatpak=org.example.Real\n");
        entry.close();
        QList<QStringList> calls;
        ApplicationsBackend backend(dir.path(), {}, dir.filePath("Desktop"),
                                    [&](const QString &, const QStringList &args, int) {
                                        calls.append(args);
                                        return NativeSettings::CommandResult{
                                            0, "[Context]\nshared=network;\n", {}};
                                    });
        backend.setFlatpakPermission("org.example.Desktop", "shared:network", "false");
        QCOMPARE(calls.last(), (QStringList{"override", "--user", "--unshare=network", "--",
                                            "org.example.Real"}));
        const auto count = calls.size();
        QVERIFY_EXCEPTION_THROWN(
            backend.setFlatpakPermission("org.example.Real", "shared:network", "false"),
            std::runtime_error);
        QCOMPARE(calls.size(), count);
        QVERIFY(entry.open(QIODevice::WriteOnly | QIODevice::Truncate));
        entry.write("[Desktop Entry]\nType=Application\nName=Demo\nExec=/bin/true\n");
        entry.close();
        QVERIFY_EXCEPTION_THROWN(backend.resetFlatpakPermissions("org.example.Desktop"),
                                 std::runtime_error);
        QCOMPARE(calls.size(), count);
    }
    void revocationChecksOwnershipAndKeepsOtherAppsAndResources()
    {
        PortalFixture fixture;
        fixture.entries["screencast/token-a"] = {{"org.example.App", QStringList{"yes"}},
                                                 {"org.example.Other", QStringList{"yes"}}};
        fixture.entries["screencast/token-b"] = {{"org.example.Other", QStringList{"yes"}}};
        ApplicationPermissions service(
            NativeSettings::run, [&](bool store, const QString &method, const QVariantList &args) {
                return fixture.call(store, method, args);
            });
        QCOMPARE(service.portalSnapshot("org.example.App", true)["portalSessions"].toList().size(),
                 1);
        service.revokeSession("org.example.App", "screencast", "token-a");
        QVERIFY(!fixture.entries["screencast/token-a"].contains("org.example.App"));
        QVERIFY(fixture.entries["screencast/token-a"].contains("org.example.Other"));
        QVERIFY(fixture.entries["screencast/token-b"].contains("org.example.Other"));
        QVERIFY_EXCEPTION_THROWN(service.revokeSession("org.example.App", "screencast", "token-b"),
                                 std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(service.revokeSession("org.example.App", "devices", "camera"),
                                 std::runtime_error);
        QCOMPARE(fixture.writes.size(), 1);
    }
};
QTEST_GUILESS_MAIN(SettingsApplicationPermissionsTest)
#include "SettingsApplicationPermissionsTest.moc"
