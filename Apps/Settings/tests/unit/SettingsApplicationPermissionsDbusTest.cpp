#include "services/desktop/ApplicationPermissions.hpp"
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QtConcurrentRun>
#include <QtTest>

using TestPermissions = QMap<QString, QStringList>;
Q_DECLARE_METATYPE(TestPermissions)
class CameraAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Camera")
    Q_PROPERTY(uint version READ version)
  public:
    explicit CameraAdaptor(QObject *parent) : QDBusAbstractAdaptor(parent)
    {
    }
    uint version() const
    {
        return 1;
    }
};
class ScreenshotAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Screenshot")
    Q_PROPERTY(uint version READ version)
  public:
    explicit ScreenshotAdaptor(QObject *parent) : QDBusAbstractAdaptor(parent)
    {
    }
    uint version() const
    {
        return 2;
    }
};
class PermissionStore : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.PermissionStore")
  public:
    QMap<QString, TestPermissions> entries;
    bool denyWrites = false;
  public slots:
    TestPermissions Lookup(const QString &table, const QString &id, QDBusVariant &data)
    {
        const auto key = table + "/" + id;
        if (!entries.contains(key))
        {
            sendErrorReply("org.freedesktop.portal.Error.NotFound", "No entry");
            return {};
        }
        data = QDBusVariant(QStringLiteral("opaque restore data"));
        return entries[key];
    }
    QStringList List(const QString &table)
    {
        QStringList result;
        for (auto it = entries.cbegin(); it != entries.cend(); ++it)
            if (it.key().startsWith(table + "/"))
                result.append(it.key().mid(table.size() + 1));
        return result;
    }
    void SetPermission(const QString &table, bool create, const QString &id, const QString &app,
                       const QStringList &permissions)
    {
        if (denyWrites || !create)
        {
            sendErrorReply(QDBusError::AccessDenied, "Fixture refuses writes");
            return;
        }
        entries[table + "/" + id][app] = permissions;
    }
    void DeletePermission(const QString &table, const QString &id, const QString &app)
    {
        entries[table + "/" + id].remove(app);
    }
};
class SettingsApplicationPermissionsDbusTest : public QObject
{
    Q_OBJECT
  private slots:
    void realTransportReadsWritesAndRevokesOnlySelectedApp()
    {
        // This test must never register portal services on the user's session bus.
        QVERIFY(qEnvironmentVariableIsSet("ASTREA_PERMISSION_TEST_PRIVATE_BUS"));
        qDBusRegisterMetaType<TestPermissions>();
        auto bus = QDBusConnection::sessionBus();
        QVERIFY(bus.isConnected());
        PermissionStore store;
        store.entries["devices/camera"] = {{"org.test.App", {"no"}}, {"org.test.Other", {"yes"}}};
        store.entries["screencast/saved-token"] = {{"org.test.App", {"yes"}},
                                                   {"org.test.Other", {"yes"}}};
        QObject desktop;
        new CameraAdaptor(&desktop);
        new ScreenshotAdaptor(&desktop);
        QVERIFY(bus.registerService("org.freedesktop.impl.portal.PermissionStore"));
        QVERIFY(bus.registerObject("/org/freedesktop/impl/portal/PermissionStore", &store,
                                   QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService("org.freedesktop.portal.Desktop"));
        QVERIFY(bus.registerObject("/org/freedesktop/portal/desktop", &desktop,
                                   QDBusConnection::ExportAdaptors));
        ApplicationPermissions permissions;
        const auto read = [&] {
            auto future = QtConcurrent::run([&] {
                try
                {
                    return permissions.portalSnapshot("org.test.App", true);
                }
                catch (const std::exception &error)
                {
                    return QVariantMap{{"testError", error.what()}};
                }
            });
            while (!future.isFinished())
            {
                QCoreApplication::processEvents();
                QTest::qWait(1);
            }
            return future.result();
        };
        auto snapshot = read();
        QVERIFY2(!snapshot.contains("testError"), qPrintable(snapshot["testError"].toString()));
        QCOMPARE(snapshot["portalItems"].toList().size(), 2);
        QCOMPARE(snapshot["portalItems"].toList()[0].toMap()["mode"].toString(), QString("no"));
        QCOMPARE(snapshot["portalSessions"].toList().size(), 1);
        auto write = QtConcurrent::run([&] {
            try
            {
                permissions.setPortal("org.test.App", true, "camera", "ask");
                return QString();
            }
            catch (const std::exception &error)
            {
                return QString::fromUtf8(error.what());
            }
        });
        QTRY_VERIFY_WITH_TIMEOUT(write.isFinished(), 8000);
        QVERIFY2(write.result().isEmpty(), qPrintable(write.result()));
        QCOMPARE(store.entries["devices/camera"]["org.test.App"], QStringList{"ask"});
        QCOMPARE(store.entries["devices/camera"]["org.test.Other"], QStringList{"yes"});
        QCOMPARE(read()["portalItems"].toList()[0].toMap()["mode"].toString(), QString("ask"));
        store.denyWrites = true;
        auto denied = QtConcurrent::run([&] {
            try
            {
                permissions.setPortal("org.test.App", true, "camera", "yes");
                return QString();
            }
            catch (const std::exception &error)
            {
                return QString::fromUtf8(error.what());
            }
        });
        QTRY_VERIFY_WITH_TIMEOUT(denied.isFinished(), 8000);
        QVERIFY(denied.result().contains("AccessDenied"));
        QCOMPARE(store.entries["devices/camera"]["org.test.App"], QStringList{"ask"});
        auto revoke = QtConcurrent::run([&] {
            try
            {
                permissions.revokeSession("org.test.App", "screencast", "saved-token");
                permissions.setPortal("org.test.App", true, "camera", "default");
                return QString();
            }
            catch (const std::exception &error)
            {
                return QString::fromUtf8(error.what());
            }
        });
        QTRY_VERIFY_WITH_TIMEOUT(revoke.isFinished(), 8000);
        QVERIFY2(revoke.result().isEmpty(), qPrintable(revoke.result()));
        QVERIFY(!store.entries["screencast/saved-token"].contains("org.test.App"));
        QVERIFY(store.entries["screencast/saved-token"].contains("org.test.Other"));
        QVERIFY(!store.entries["devices/camera"].contains("org.test.App"));
        QVERIFY(store.entries["devices/camera"].contains("org.test.Other"));
        QVERIFY(read()["portalSessions"].toList().isEmpty());
    }
};
QTEST_GUILESS_MAIN(SettingsApplicationPermissionsDbusTest)
#include "SettingsApplicationPermissionsDbusTest.moc"
