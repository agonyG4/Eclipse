#include "services/wallpaper/SettingsWallpaperController.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QImage>
#include <QImageReader>
#include <QDir>
#include <QJsonArray>
#include <QFileInfo>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrl>

class SettingsWallpaperControllerTest final : public QObject
{
    Q_OBJECT

private slots:
    void animatedControllerCreatedOnlyOnDemand();
    void animatedLibraryAndExplicitTarget();
    void animatedManagedProviderControl();
    void usesNativeBoundedJsonControlRequest();
    void exposesFallbackAndConfiguredStateFromSnapshot();
    void rejectsIncompleteResponseAndSurfacesTypedFailure();
    void clearsStaleErrorWhenAcceptedRequestStarts();
    void rejectsSecondRequestWhileBusyWithoutReplacingActiveRequest();
    void rejectsLoadingResponseWithoutCompletion();
    void projectsConfiguredAndEffectiveFitFromSnapshot();
    void fallsBackToEffectiveFitWhenConfiguredFitIsAbsent();
    void roundTripsEverySupportedFit();
    void rejectsUnsupportedFitBeforeTransport();
    void waitsBeyondTransportForFinalCompletion();
    void loadsPhysicalFactoryPreviewSourceAcrossProcessBoundary();
    void listsStableWallpaperIdsForSettings();
    void projectsNativePresentationMetadata();
    void selectsStableIdsAndImportsPaths();
    void serializesImportAndCatalogAddWithDisplayNames();
    void projectsPreviewUrlsAndSerializesRemoval();
    void surfacesOldShellWallpaperRemovalDiagnostic();
};

namespace {

QJsonObject snapshot(const QString &source, const QString &state, const QString &fallback)
{
    return {
        {QStringLiteral("configured"), QJsonValue(QJsonValue::Null)},
        {QStringLiteral("factoryDefault"), QJsonObject{{QStringLiteral("source"), source},
                                                         {QStringLiteral("fit"), QStringLiteral("cover")}}},
        {QStringLiteral("effective"), QJsonObject{{QStringLiteral("source"), source},
                                                  {QStringLiteral("resolvedSource"), source},
                                                  {QStringLiteral("fit"), QStringLiteral("cover")}}},
        {QStringLiteral("state"), state},
        {QStringLiteral("fallback"), fallback},
        {QStringLiteral("generation"), 4},
        {QStringLiteral("lastError"), QString()},
        {QStringLiteral("errorCode"), QString()},
    };
}

QByteArray response(const QJsonObject &state)
{
    return QJsonDocument(QJsonObject{{QStringLiteral("ok"), true},
                                     {QStringLiteral("completed"), true},
                                     {QStringLiteral("snapshot"), state}})
        .toJson(QJsonDocument::Compact)
        + '\n';
}

} // namespace

void SettingsWallpaperControllerTest::animatedControllerCreatedOnlyOnDemand()
{
    const auto previous = qgetenv("ASTREA_WAYWALLEN_SWITCH");
    const bool wasSet = qEnvironmentVariableIsSet("ASTREA_WAYWALLEN_SWITCH");
    qputenv("ASTREA_WAYWALLEN_SWITCH", "/nonexistent/test-switch");
    const auto restore = qScopeGuard([&] {
        if (wasSet) qputenv("ASTREA_WAYWALLEN_SWITCH", previous);
        else qunsetenv("ASTREA_WAYWALLEN_SWITCH");
    });
    SettingsWallpaperController controller;
    QVERIFY(controller.findChildren<AnimatedWallpaperController *>().isEmpty());
    auto *engine = controller.animatedEngine();
    QVERIFY(engine);
    QCOMPARE(controller.animatedEngine(), engine);
    QCOMPARE(controller.findChildren<AnimatedWallpaperController *>().size(), 1);
    QVERIFY(!engine->busy());
    QVERIFY(engine->wallpapers().isEmpty());
}

void SettingsWallpaperControllerTest::animatedLibraryAndExplicitTarget()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto path = temp.filePath(QStringLiteral("waywallen-switch"));
    QFile script(path);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(R"SH(#!/bin/sh
shift 3
case "$1 $2" in
  "display list") printf '%s' '{"displays":[{"id":"1","name":"Typhon-native-1","selectable":true},{"id":"2","name":"External","selectable":true}]}' ;;
  "wallpaper list") printf '%s' '{"wallpapers":[{"id":"56","name":"Scene","type":"scene"},{"id":"57","name":"Static","type":"image"},{"id":"58","name":"Hidden","type":"scene","hidden":true}]}' ;;
  "wallpaper apply") [ "$3" = 56 ] && [ "$4" = --display ] && [ "$5" = 1 ] || exit 4; printf '%s' '{"name":"Scene","deferred":false}' ;;
  *) exit 4 ;;
esac
)SH");
    script.close();
    QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    const auto old = qgetenv("ASTREA_WAYWALLEN_SWITCH");
    const bool wasSet = qEnvironmentVariableIsSet("ASTREA_WAYWALLEN_SWITCH");
    qputenv("ASTREA_WAYWALLEN_SWITCH", path.toUtf8());
    const auto restore = qScopeGuard([&] {
        if (wasSet) qputenv("ASTREA_WAYWALLEN_SWITCH", old);
        else qunsetenv("ASTREA_WAYWALLEN_SWITCH");
    });
    AnimatedWallpaperController controller;
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 3000);
    QVERIFY2(controller.available(), qPrintable(controller.error()));
    QCOMPARE(controller.displays().size(), 1);
    QCOMPARE(controller.wallpapers().size(), 1);
    controller.apply(QStringLiteral("56"), QStringLiteral("2"));
    QVERIFY(!controller.error().isEmpty());
    controller.apply(QStringLiteral("56"), QStringLiteral("1"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 3000);
    QCOMPARE(controller.appliedName(), QStringLiteral("Scene"));
    QVERIFY(controller.error().isEmpty());
    controller.releaseLibrary();
    QVERIFY(controller.wallpapers().isEmpty());
    QVERIFY(controller.displays().isEmpty());
    QVERIFY(!controller.available());
    // Leaving the page during a refresh must release the completed catalog.
    controller.refresh();
    QVERIFY(controller.busy());
    controller.releaseLibrary();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 3000);
    QVERIFY(controller.wallpapers().isEmpty());
    QVERIFY(controller.displays().isEmpty());
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 3000);
    QCOMPARE(controller.wallpapers().size(), 1);
}

void SettingsWallpaperControllerTest::animatedManagedProviderControl()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto old = qgetenv("XDG_DATA_HOME");
    const bool wasSet = qEnvironmentVariableIsSet("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", temp.path().toUtf8());
    const auto restore = qScopeGuard([&] {
        if (wasSet) qputenv("XDG_DATA_HOME", old);
        else qunsetenv("XDG_DATA_HOME");
    });
    const auto relative = QStringLiteral("astrea/plugins/org.astrea.wallpaper-engine/bin");
    QVERIFY(QDir(temp.path()).mkpath(relative));
    QFile script(QDir(temp.path()).filePath(relative + QStringLiteral("/astrea-wallpaper-plugin")));
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(R"SH(#!/bin/sh
[ "$1" = --json ] || exit 4
case "$2" in
  start|stop) printf '%s' '{"ok":true}' ;;
  *) exit 4 ;;
esac
)SH");
    script.close();
    QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    AnimatedWallpaperController controller;
    QVERIFY(controller.managedProvider());
    controller.startProvider();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 3000);
    QVERIFY2(controller.error().isEmpty(), qPrintable(controller.error()));
    controller.stopProvider();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 3000);
    QVERIFY2(controller.error().isEmpty(), qPrintable(controller.error()));
}

void SettingsWallpaperControllerTest::usesNativeBoundedJsonControlRequest()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QByteArray received;
    QByteArray history;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket] {
            received += socket->readAll();
            if (!received.endsWith('\n'))
                return;
            const QString line = QString::fromUtf8(received).trimmed();
            history += received;
            received.clear();
            if (line.startsWith(QStringLiteral("wallpaper set"))) {
                socket->write(response(snapshot(QStringLiteral("/tmp/selected.png"),
                                              QStringLiteral("ready"),
                                              QStringLiteral("none"))));
            } else {
                socket->write(response(snapshot(QStringLiteral("/tmp/default.png"),
                                              QStringLiteral("ready"),
                                              QStringLiteral("none"))));
            }
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    QSignalSpy busyChanged(&controller, &SettingsWallpaperController::busyChanged);
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.stateName(), QStringLiteral("ready"));
    controller.setSource(QStringLiteral("/tmp/snow & café.png"), QStringLiteral("contain"));
    QVERIFY(controller.busy());
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QVERIFY(history.contains("snow & café.png"));
    QVERIFY(history.contains("\"fit\":\"contain\""));
    QCOMPARE(controller.stateName(), QStringLiteral("ready"));
    QVERIFY(busyChanged.count() >= 4);
}

void SettingsWallpaperControllerTest::exposesFallbackAndConfiguredStateFromSnapshot()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            auto state = snapshot(QStringLiteral("/tmp/default.png"),
                                  QStringLiteral("fallback"),
                                  QStringLiteral("source-missing"));
            state.insert(QStringLiteral("configured"),
                         QJsonObject{{QStringLiteral("source"), QStringLiteral("/tmp/gone.png")},
                                     {QStringLiteral("fit"), QStringLiteral("contain")}});
            socket->write(response(state));
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.stateName(), QStringLiteral("fallback"));
    QCOMPARE(controller.fallbackReason(), QStringLiteral("source-missing"));
    QCOMPARE(controller.configuredSource(), QStringLiteral("/tmp/gone.png"));
    QCOMPARE(controller.effectiveSource(), QStringLiteral("/tmp/default.png"));
    QCOMPARE(controller.currentDisplayName(), QString());
}

void SettingsWallpaperControllerTest::rejectsIncompleteResponseAndSurfacesTypedFailure()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            const auto state = snapshot(QStringLiteral("/tmp/default.png"),
                                        QStringLiteral("fallback"),
                                        QStringLiteral("source-missing"));
            socket->write(QJsonDocument(QJsonObject{
                                            {QStringLiteral("ok"), false},
                                            {QStringLiteral("completed"), true},
                                            {QStringLiteral("errorCode"), QStringLiteral("source-missing")},
                                            {QStringLiteral("message"), QStringLiteral("source vanished")},
                                            {QStringLiteral("snapshot"), state},
                                        })
                              .toJson(QJsonDocument::Compact)
                          + '\n');
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.setSource(QStringLiteral("/tmp/gone.png"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.errorCode(), QStringLiteral("source-missing"));
    QCOMPARE(controller.errorMessage(), QStringLiteral("source vanished"));
    QCOMPARE(controller.stateName(), QStringLiteral("fallback"));
}

void SettingsWallpaperControllerTest::clearsStaleErrorWhenAcceptedRequestStarts()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    int requestCount = 0;
    QLocalSocket *delayedSocket = nullptr;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket] {
            socket->readAll();
            ++requestCount;
            if (requestCount == 1) {
                const auto state = snapshot(QStringLiteral("/tmp/default.png"),
                                             QStringLiteral("fallback"),
                                             QStringLiteral("source-missing"));
                socket->write(QJsonDocument(QJsonObject{
                                                {QStringLiteral("ok"), false},
                                                {QStringLiteral("completed"), true},
                                                {QStringLiteral("errorCode"), QStringLiteral("source-missing")},
                                                {QStringLiteral("message"), QStringLiteral("source vanished")},
                                                {QStringLiteral("snapshot"), state},
                                            })
                                  .toJson(QJsonDocument::Compact)
                              + '\n');
                socket->flush();
            } else {
                delayedSocket = socket;
            }
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.setSource(QStringLiteral("/tmp/gone.png"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.errorCode(), QStringLiteral("source-missing"));
    QCOMPARE(controller.errorMessage(), QStringLiteral("source vanished"));

    controller.refresh();
    QVERIFY(controller.busy());
    QCOMPARE(controller.errorCode(), QString());
    QCOMPARE(controller.errorMessage(), QString());
    QTRY_COMPARE_WITH_TIMEOUT(requestCount, 2, 1000);

    QVERIFY(delayedSocket != nullptr);
    delayedSocket->write(response(snapshot(QStringLiteral("/tmp/default.png"),
                                           QStringLiteral("ready"),
                                           QStringLiteral("none"))));
    delayedSocket->flush();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
}

void SettingsWallpaperControllerTest::rejectsSecondRequestWhileBusyWithoutReplacingActiveRequest()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    int requestCount = 0;
    QLocalSocket *activeSocket = nullptr;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket] {
            socket->readAll();
            ++requestCount;
            activeSocket = socket;
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refresh();
    QTRY_COMPARE_WITH_TIMEOUT(requestCount, 1, 1000);
    QVERIFY(controller.busy());

    controller.refresh();
    QVERIFY(controller.busy());
    QCOMPARE(controller.errorCode(), QStringLiteral("paper-request-busy"));
    QCOMPARE(controller.errorMessage(), QStringLiteral("A wallpaper request is already in progress"));
    QCOMPARE(requestCount, 1);

    QVERIFY(activeSocket != nullptr);
    activeSocket->write(response(snapshot(QStringLiteral("/tmp/default.png"),
                                           QStringLiteral("ready"),
                                           QStringLiteral("none"))));
    activeSocket->flush();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
}

void SettingsWallpaperControllerTest::rejectsLoadingResponseWithoutCompletion()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            socket->write(QJsonDocument(QJsonObject{
                                            {QStringLiteral("ok"), true},
                                            {QStringLiteral("completed"), false},
                                        })
                              .toJson(QJsonDocument::Compact)
                          + '\n');
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.errorCode(), QStringLiteral("paper-response-incomplete"));
}

void SettingsWallpaperControllerTest::projectsConfiguredAndEffectiveFitFromSnapshot()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            auto state = snapshot(QStringLiteral("/tmp/default.png"),
                                  QStringLiteral("fallback"),
                                  QStringLiteral("source-missing"));
            state.insert(QStringLiteral("configured"),
                         QJsonObject{{QStringLiteral("source"), QStringLiteral("/tmp/contain.png")},
                                     {QStringLiteral("fit"), QStringLiteral("contain")}});
            auto effective = state.value(QStringLiteral("effective")).toObject();
            effective.insert(QStringLiteral("fit"), QStringLiteral("cover"));
            state.insert(QStringLiteral("effective"), effective);
            socket->write(response(state));
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.configuredFit(), QStringLiteral("contain"));
    QCOMPARE(controller.effectiveFit(), QStringLiteral("cover"));
    QCOMPARE(controller.selectionFit(), QStringLiteral("contain"));
}

void SettingsWallpaperControllerTest::fallsBackToEffectiveFitWhenConfiguredFitIsAbsent()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            auto state = snapshot(QStringLiteral("/tmp/default.png"),
                                  QStringLiteral("ready"),
                                  QStringLiteral("none"));
            auto effective = state.value(QStringLiteral("effective")).toObject();
            effective.insert(QStringLiteral("fit"), QStringLiteral("center"));
            state.insert(QStringLiteral("effective"), effective);
            socket->write(response(state));
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.configuredFit(), QString());
    QCOMPARE(controller.effectiveFit(), QStringLiteral("center"));
    QCOMPARE(controller.selectionFit(), QStringLiteral("center"));
}

void SettingsWallpaperControllerTest::roundTripsEverySupportedFit()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            const auto line = QString::fromUtf8(socket->readAll()).trimmed();
            const auto body = QJsonDocument::fromJson(
                                  line.mid(QStringLiteral("wallpaper set ").size()).toUtf8())
                                  .object();
            const auto fit = body.value(QStringLiteral("fit")).toString();
            auto state = snapshot(QStringLiteral("/tmp/selected.png"),
                                  QStringLiteral("ready"),
                                  QStringLiteral("none"));
            state.insert(QStringLiteral("configured"),
                         QJsonObject{{QStringLiteral("source"), QStringLiteral("/tmp/selected.png")},
                                     {QStringLiteral("fit"), fit}});
            auto effective = state.value(QStringLiteral("effective")).toObject();
            effective.insert(QStringLiteral("fit"), fit);
            state.insert(QStringLiteral("effective"), effective);
            socket->write(response(state));
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    const QStringList fits{QStringLiteral("cover"),
                           QStringLiteral("contain"),
                           QStringLiteral("stretch"),
                           QStringLiteral("center"),
                           QStringLiteral("tile")};
    for (const auto &fit : fits) {
        controller.setSource(QStringLiteral("/tmp/selected.png"), fit);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
        QCOMPARE(controller.configuredFit(), fit);
        QCOMPARE(controller.effectiveFit(), fit);
    }
}

void SettingsWallpaperControllerTest::rejectsUnsupportedFitBeforeTransport()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    bool received = false;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        received = true;
    });

    SettingsWallpaperController controller(endpoint);
    controller.setSource(QStringLiteral("/tmp/image.png"), QStringLiteral("unknown"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QVERIFY(!received);
    QCOMPARE(controller.errorCode(), QStringLiteral("invalid-fit"));
}

void SettingsWallpaperControllerTest::waitsBeyondTransportForFinalCompletion()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            QTimer::singleShot(1500, socket, [socket] {
                if (!socket->isValid())
                    return;
                socket->write(response(snapshot(QStringLiteral("/tmp/selected.png"),
                                              QStringLiteral("ready"),
                                              QStringLiteral("none"))));
                socket->flush();
            });
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.setSource(QStringLiteral("/tmp/selected.png"), QStringLiteral("contain"));
    QVERIFY(controller.busy());
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 3500);
    QCOMPARE(controller.errorCode(), QString());
    QCOMPARE(controller.stateName(), QStringLiteral("ready"));
}

void SettingsWallpaperControllerTest::loadsPhysicalFactoryPreviewSourceAcrossProcessBoundary()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    const auto factory = QDir(QStringLiteral(ASTREA_ECLIPSE_SOURCE_DIR))
                             .filePath(QStringLiteral("Shell/Paper/assets/default.jpg"));
    QVERIFY(QFileInfo::exists(factory));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&, factory] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket, factory] {
            socket->readAll();
            socket->write(response(snapshot(factory, QStringLiteral("ready"), QStringLiteral("none"))));
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QVERIFY(!controller.effectiveSource().startsWith(QStringLiteral("qrc:")));
    QImageReader reader(controller.effectiveSource());
    QVERIFY2(reader.canRead(), qPrintable(reader.errorString()));
}

void SettingsWallpaperControllerTest::listsStableWallpaperIdsForSettings()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            const auto reply = QJsonObject{
                {QStringLiteral("ok"), true},
                {QStringLiteral("completed"), true},
                {QStringLiteral("snapshot"),
                 snapshot(QStringLiteral("/tmp/default.png"),
                          QStringLiteral("ready"),
                          QStringLiteral("none"))},
                {QStringLiteral("wallpapers"),
                 QJsonArray{
                     QJsonObject{{QStringLiteral("logicalId"),
                                  QStringLiteral("astrea://wallpaper/default")},
                                 {QStringLiteral("displayName"),
                                  QStringLiteral("Astrea Default")}},
                     QJsonObject{{QStringLiteral("logicalId"),
                                  QStringLiteral("astrea://wallpaper/user/abc")},
                                 {QStringLiteral("displayName"), QStringLiteral("Blue")}},
                 }}};
            socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refreshLibrary();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.wallpapers().size(), 2);
    QCOMPARE(controller.wallpapers().at(1).toMap().value(QStringLiteral("logicalId")).toString(),
             QStringLiteral("astrea://wallpaper/user/abc"));
}

void SettingsWallpaperControllerTest::projectsNativePresentationMetadata()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            auto state = snapshot(QStringLiteral("/tmp/night-drive.png"),
                                  QStringLiteral("ready"),
                                  QStringLiteral("none"));
            state.insert(QStringLiteral("effective"),
                         QJsonObject{{QStringLiteral("logicalId"), QStringLiteral("astrea://wallpaper/system/night-drive")},
                                     {QStringLiteral("displayName"), QStringLiteral("Night Drive")},
                                     {QStringLiteral("source"), QStringLiteral("/tmp/night-drive.png")},
                                     {QStringLiteral("resolvedSource"), QStringLiteral("/tmp/night-drive.png")},
                                     {QStringLiteral("fit"), QStringLiteral("cover")}});
            const QJsonArray entries{
                QJsonObject{{QStringLiteral("logicalId"), QStringLiteral("astrea://wallpaper/system/dynamic")},
                            {QStringLiteral("kind"), QStringLiteral("dynamic")},
                            {QStringLiteral("origin"), QStringLiteral("system")},
                            {QStringLiteral("displayName"), QStringLiteral("Dynamic")},
                            {QStringLiteral("resolvedSource"), QStringLiteral("/tmp/dynamic.png")}},
                QJsonObject{{QStringLiteral("logicalId"), QStringLiteral("astrea://wallpaper/user/blue")},
                            {QStringLiteral("kind"), QStringLiteral("image")},
                            {QStringLiteral("origin"), QStringLiteral("user")},
                            {QStringLiteral("displayName"), QStringLiteral("Blue")},
                            {QStringLiteral("resolvedSource"), QStringLiteral("/tmp/blue.png")}},
                QJsonObject{{QStringLiteral("logicalId"), QStringLiteral("astrea://wallpaper/system/mountain")},
                            {QStringLiteral("kind"), QStringLiteral("image")},
                            {QStringLiteral("origin"), QStringLiteral("system")},
                            {QStringLiteral("displayName"), QStringLiteral("Mountain")},
                            {QStringLiteral("resolvedSource"), QStringLiteral("/tmp/mountain.png")}},
            };
            socket->write(QJsonDocument(QJsonObject{{QStringLiteral("ok"), true},
                                                    {QStringLiteral("completed"), true},
                                                    {QStringLiteral("snapshot"), state},
                                                    {QStringLiteral("wallpapers"), entries}})
                              .toJson(QJsonDocument::Compact)
                          + '\n');
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refreshLibrary();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.currentDisplayName(), QStringLiteral("Night Drive"));
    QCOMPARE(controller.dynamicWallpapers().size(), 1);
    QCOMPARE(controller.userWallpapers().size(), 1);
    QCOMPARE(controller.landscapeWallpapers().size(), 1);
    const auto user = controller.userWallpapers().constFirst().toMap();
    QCOMPARE(user.value(QStringLiteral("logicalId")).toString(), QStringLiteral("astrea://wallpaper/user/blue"));
    QCOMPARE(user.value(QStringLiteral("resolvedSource")).toString(), QStringLiteral("/tmp/blue.png"));
}

void SettingsWallpaperControllerTest::selectsStableIdsAndImportsPaths()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QByteArray history;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket] {
            const auto line = socket->readAll();
            history += line;
            const auto text = QString::fromUtf8(line).trimmed();
            auto state = snapshot(QStringLiteral("/tmp/managed.png"),
                                  QStringLiteral("ready"),
                                  QStringLiteral("none"));
            const auto fit = text.startsWith(QStringLiteral("wallpaper import"))
                ? QStringLiteral("contain")
                : QStringLiteral("center");
            state.insert(QStringLiteral("configured"),
                         QJsonObject{{QStringLiteral("logicalId"),
                                      QStringLiteral("astrea://wallpaper/user/abc")},
                                     {QStringLiteral("source"), QStringLiteral("/tmp/managed.png")},
                                     {QStringLiteral("fit"), fit}});
            auto effective = state.value(QStringLiteral("effective")).toObject();
            effective.insert(QStringLiteral("logicalId"),
                             QStringLiteral("astrea://wallpaper/user/abc"));
            effective.insert(QStringLiteral("fit"), fit);
            state.insert(QStringLiteral("effective"), effective);
            socket->write(response(state));
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.importWallpaper(QStringLiteral("/tmp/source.png"), QStringLiteral("contain"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    controller.selectWallpaper(QStringLiteral("astrea://wallpaper/user/abc"),
                               QStringLiteral("center"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QVERIFY(history.contains("wallpaper import"));
    QVERIFY(history.contains("\"path\":\"/tmp/source.png\""));
    QVERIFY(history.contains("wallpaper set"));
    QVERIFY(history.contains("\"id\":\"astrea://wallpaper/user/abc\""));
}

void SettingsWallpaperControllerTest::serializesImportAndCatalogAddWithDisplayNames()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QByteArray history;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket] {
            const auto line = socket->readAll();
            history += line;
            const auto text = QString::fromUtf8(line).trimmed();
            auto state = snapshot(QStringLiteral("/tmp/managed.png"),
                                  QStringLiteral("ready"),
                                  QStringLiteral("none"));
            if (text.startsWith(QStringLiteral("wallpaper import"))) {
                state.insert(QStringLiteral("configured"),
                             QJsonObject{{QStringLiteral("logicalId"),
                                          QStringLiteral("astrea://wallpaper/user/imported")},
                                         {QStringLiteral("displayName"), QStringLiteral("Snow Café")},
                                         {QStringLiteral("source"), QStringLiteral("/tmp/managed.png")},
                                         {QStringLiteral("fit"), QStringLiteral("contain")}});
            }
            socket->write(response(state));
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.importAndSelectWallpaper(QStringLiteral("/tmp/snow.png"),
                                         QStringLiteral("Snow Café"),
                                         QStringLiteral("contain"));
    QVERIFY(controller.busy());
    controller.addUserWallpaper(QStringLiteral("/tmp/library.png"), QStringLiteral("Library B"));
    QCOMPARE(controller.errorCode(), QStringLiteral("paper-request-busy"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);

    controller.addUserWallpaper(QStringLiteral("/tmp/library.png"), QStringLiteral("Library B"));
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QVERIFY(history.contains("wallpaper import"));
    QVERIFY(history.contains("wallpaper add"));
    QVERIFY(history.contains("\"displayName\":\"Snow Café\""));
    QVERIFY(history.contains("\"displayName\":\"Library B\""));
}

void SettingsWallpaperControllerTest::projectsPreviewUrlsAndSerializesRemoval()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QByteArray history;
    const auto currentId = QStringLiteral("astrea://wallpaper/user/")
        + QString(64, QLatin1Char('c'));
    const auto inactiveId = QStringLiteral("astrea://wallpaper/user/")
        + QString(64, QLatin1Char('d'));
    const auto currentPreview = temp.filePath(QStringLiteral("Current # 雪.png"));
    const auto inactivePreview = temp.filePath(QStringLiteral("Snow # Café.png"));
    QImage currentImage(16, 12, QImage::Format_ARGB32);
    currentImage.fill(Qt::blue);
    QVERIFY(currentImage.save(currentPreview));
    QImage inactiveImage(16, 12, QImage::Format_ARGB32);
    inactiveImage.fill(Qt::red);
    QVERIFY(inactiveImage.save(inactivePreview));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&, currentId, inactiveId] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket, currentId, inactiveId] {
            const auto line = QString::fromUtf8(socket->readAll()).trimmed();
            history += line.toUtf8();
            auto state = snapshot(QStringLiteral(":/Astrea/Paper/assets/default.jpg"),
                                  QStringLiteral("ready"),
                                  QStringLiteral("none"));
            state.insert(QStringLiteral("configured"),
                         QJsonObject{{QStringLiteral("logicalId"), currentId},
                                     {QStringLiteral("source"), QStringLiteral("/configured/raw.png")},
                                     {QStringLiteral("fit"), QStringLiteral("cover")} });
            auto effective = state.value(QStringLiteral("effective")).toObject();
            effective.insert(QStringLiteral("logicalId"), currentId);
            effective.insert(QStringLiteral("source"), QStringLiteral(":/Astrea/Paper/assets/default.jpg"));
            effective.insert(QStringLiteral("resolvedSource"), QStringLiteral(":/Astrea/Paper/assets/default.jpg"));
            effective.insert(QStringLiteral("previewSource"), currentPreview);
            state.insert(QStringLiteral("effective"), effective);
            QJsonArray entries;
            if (!line.startsWith(QStringLiteral("wallpaper remove"))) {
                entries = QJsonArray{
                    QJsonObject{{QStringLiteral("logicalId"), currentId},
                                {QStringLiteral("kind"), QStringLiteral("image")},
                                {QStringLiteral("origin"), QStringLiteral("user")},
                                {QStringLiteral("source"), QStringLiteral("/current/raw.png")},
                                {QStringLiteral("resolvedSource"), QStringLiteral(":/qt/qml/Astrea/Paper/assets/private.png")},
                                {QStringLiteral("previewSource"), currentPreview},
                                {QStringLiteral("displayName"), QStringLiteral("Current")}},
                    QJsonObject{{QStringLiteral("logicalId"), inactiveId},
                                {QStringLiteral("kind"), QStringLiteral("image")},
                                {QStringLiteral("origin"), QStringLiteral("user")},
                                {QStringLiteral("source"), QStringLiteral("relative.png")},
                                {QStringLiteral("previewSource"), QUrl::fromLocalFile(inactivePreview).toString()},
                                {QStringLiteral("displayName"), QStringLiteral("Inactive")}},
                    QJsonObject{{QStringLiteral("logicalId"), QStringLiteral("astrea://wallpaper/system/landscape")},
                                {QStringLiteral("kind"), QStringLiteral("image")},
                                {QStringLiteral("origin"), QStringLiteral("system")},
                                {QStringLiteral("source"), QStringLiteral(":/landscape.jpg")},
                                {QStringLiteral("previewSource"), QStringLiteral("qrc:/landscape.jpg")},
                                {QStringLiteral("displayName"), QStringLiteral("Landscape")}}
                };
            }
            socket->write(QJsonDocument(QJsonObject{{QStringLiteral("ok"), true},
                                                    {QStringLiteral("completed"), true},
                                                    {QStringLiteral("snapshot"), state},
                                                    {QStringLiteral("wallpapers"), entries}})
                              .toJson(QJsonDocument::Compact)
                          + '\n');
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    controller.refreshLibrary();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.effectivePreviewUrl(),
             QUrl::fromLocalFile(currentPreview));
    QCOMPARE(controller.userWallpapers().size(), 2);
    const auto current = controller.userWallpapers().at(0).toMap();
    const auto inactive = controller.userWallpapers().at(1).toMap();
    QCOMPARE(current.value(QStringLiteral("previewUrl")).toUrl(),
             QUrl::fromLocalFile(currentPreview));
    QCOMPARE(inactive.value(QStringLiteral("previewUrl")).toUrl(),
             QUrl::fromLocalFile(inactivePreview));
    QCOMPARE(current.value(QStringLiteral("isCurrent")).toBool(), true);
    QCOMPARE(current.value(QStringLiteral("managedUser")).toBool(), true);
    QCOMPARE(current.value(QStringLiteral("removable")).toBool(), false);
    QCOMPARE(inactive.value(QStringLiteral("isCurrent")).toBool(), false);
    QCOMPARE(inactive.value(QStringLiteral("managedUser")).toBool(), true);
    QCOMPARE(inactive.value(QStringLiteral("removable")).toBool(), true);
    const auto landscape = controller.landscapeWallpapers().constFirst().toMap();
    QVERIFY(!landscape.value(QStringLiteral("previewUrl")).toUrl().isValid());
    QCOMPARE(landscape.value(QStringLiteral("managedUser")).toBool(), false);
    QCOMPARE(landscape.value(QStringLiteral("removable")).toBool(), false);

    controller.removeUserWallpaper(inactiveId);
    QVERIFY(controller.busy());
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QVERIFY(history.contains("wallpaper remove"));
    QVERIFY(history.contains(inactiveId.toUtf8()));
    QCOMPARE(controller.userWallpapers().size(), 0);
}

void SettingsWallpaperControllerTest::surfacesOldShellWallpaperRemovalDiagnostic()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto endpoint = temp.filePath(QStringLiteral("w.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    QObject::connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [socket] {
            socket->readAll();
            socket->write(QJsonDocument(QJsonObject{
                                            {QStringLiteral("ok"), false},
                                            {QStringLiteral("completed"), true},
                                            {QStringLiteral("errorCode"),
                                             QStringLiteral("control-protocol-error")},
                                            {QStringLiteral("message"),
                                             QStringLiteral("Unknown Paper wallpaper action")},
                                        })
                              .toJson(QJsonDocument::Compact)
                          + '\n');
            socket->flush();
        });
    });

    SettingsWallpaperController controller(endpoint);
    const auto id = QStringLiteral("astrea://wallpaper/user/") + QString(64, QLatin1Char('a'));
    controller.removeUserWallpaper(id);
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 1000);
    QCOMPARE(controller.errorCode(), QStringLiteral("control-protocol-error"));
    QCOMPARE(controller.errorMessage(),
             QStringLiteral("The running Astrea Shell does not support wallpaper removal yet. "
                            "Restart the updated Astrea Shell and try again."));
    QVERIFY(controller.errorMessage() != QStringLiteral("wallpaper-not-found"));
}

QTEST_GUILESS_MAIN(SettingsWallpaperControllerTest)
#include "SettingsWallpaperControllerTest.moc"
