#include <QTest>
#include <QSignalSpy>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QRegularExpression>
#include <functional>

#include "../core/SpotlightResultsModel.hpp"
#include "../core/SpotlightBackend.hpp"
#include "../core/SpotlightLauncher.hpp"
#include "../core/SpotlightCatalogSource.hpp"
#include "../core/SpotlightControllerPaths.hpp"
#include "../platform/runtime/SpotlightRuntimePaths.hpp"
#include "../platform/rust/RustSpotlightBackend.hpp"
#include "../services/AstreaI18n.hpp"
#include "icons/AstreaIconProvider.hpp"
#include "../platform/ipc/SpotlightIpcServer.hpp"
#include "../services/GameModeMonitor.hpp"
#include "../services/SpotlightConfigWatcher.hpp"
#include "../services/SpotlightApplicationLauncherAdapter.hpp"
#include "../services/SpotlightDesktopCatalogAdapter.hpp"
#include "../core/SpotlightController.hpp"
#include "../services/SpotlightWeatherProcessService.hpp"
#include "apps/DesktopEntryCatalog.hpp"
#include "launch/ApplicationLauncher.hpp"
#include "icons/AstreaIconTheme.hpp"

class ScopedEnvironment final {
public:
    ScopedEnvironment(const char *name, const QByteArray &value)
        : m_name(name), m_wasSet(qEnvironmentVariableIsSet(name)), m_previous(qgetenv(name))
    {
        qputenv(m_name.constData(), value);
    }

    ~ScopedEnvironment()
    {
        if (m_wasSet)
            qputenv(m_name.constData(), m_previous);
        else
            qunsetenv(m_name.constData());
    }

private:
    QByteArray m_name;
    bool m_wasSet = false;
    QByteArray m_previous;
};

class FakeSpotlightBackend final : public SpotlightBackend {
public:
    bool create(const QString &astreaRoot, const QString &locale,
                QString *errorOut = nullptr) override
    {
        Q_UNUSED(errorOut);
        ++createCalls;
        lastAstreaRoot = astreaRoot;
        lastLocale = locale;
        return true;
    }

    bool createWithCatalog(const QString &astreaRoot, const QString &locale,
                           const QJsonArray &catalog, QString *errorOut = nullptr) override
    {
        Q_UNUSED(errorOut);
        ++createWithCatalogCalls;
        lastAstreaRoot = astreaRoot;
        lastLocale = locale;
        lastCatalog = catalog;
        return true;
    }

    bool reload(QString *errorOut = nullptr) override
    {
        Q_UNUSED(errorOut);
        ++reloadCalls;
        return true;
    }

    bool setCatalog(const QJsonArray &catalog, QString *errorOut = nullptr) override
    {
        ++setCatalogCalls;
        lastCatalog = catalog;
        if (eventLog)
            eventLog->append(QStringLiteral("setCatalog"));
        if (!setCatalogResult && errorOut)
            *errorOut = setCatalogError;
        return setCatalogResult;
    }

    QJsonArray search(const QString &query, int limit,
                      QString *errorOut = nullptr) override
    {
        Q_UNUSED(errorOut);
        ++searchCalls;
        lastQuery = query;
        lastLimit = limit;
        searchQueries.append(query);
        searchLimits.append(limit);
        return searchResults;
    }

    bool recordLaunch(const QString &desktopId, QString *errorOut = nullptr) override
    {
        Q_UNUSED(errorOut);
        if (eventLog)
            eventLog->append(QStringLiteral("recordLaunch"));
        recordedLaunches.append(desktopId);
        return true;
    }

    bool ensureConfig(QString *errorOut = nullptr) override
    {
        Q_UNUSED(errorOut);
        ++ensureConfigCalls;
        return true;
    }

    QJsonArray watchedDirectories() override { return watchedDirs; }

    int createCalls = 0;
    int createWithCatalogCalls = 0;
    int reloadCalls = 0;
    int setCatalogCalls = 0;
    int searchCalls = 0;
    int ensureConfigCalls = 0;
    QString lastAstreaRoot;
    QString lastLocale;
    QString lastQuery;
    int lastLimit = 0;
    QStringList searchQueries;
    QList<int> searchLimits;
    QJsonArray lastCatalog;
    QJsonArray searchResults;
    QJsonArray watchedDirs;
    QStringList recordedLaunches;
    QStringList *eventLog = nullptr;
    bool setCatalogResult = true;
    QString setCatalogError = QStringLiteral("catalog update failed");
};

class FakeSpotlightCatalog final : public SpotlightCatalogSource {
public:
    QJsonArray snapshotJson() const override { return m_snapshot; }
    QStringList watchedDirectories() const override { return m_watchedDirectories; }

    void setSnapshot(const QJsonArray &snapshot) { m_snapshot = snapshot; }
    void setWatchedDirectories(const QStringList &directories)
    {
        m_watchedDirectories = directories;
    }
    void publishUpdated() { emit updated(); }

private:
    QJsonArray m_snapshot;
    QStringList m_watchedDirectories;
};

class FakeSpotlightLauncher final : public SpotlightLauncher {
public:
    void launch(const SpotlightLaunchRequest &request) override
    {
        requests.append(request);
        if (eventLog)
            eventLog->append(QStringLiteral("launch"));
        if (isOpen)
            openWhenSubmitted = isOpen();
        launchCalled = true;
    }

    void publishFailure(const QString &desktopId, const QString &error)
    {
        emit launchFailed(desktopId, error);
    }

    void publishTimeout(const QString &desktopId) { emit launchTimedOut(desktopId); }

    QList<SpotlightLaunchRequest> requests;
    QStringList *eventLog = nullptr;
    std::function<bool()> isOpen;
    bool openWhenSubmitted = true;
    bool launchCalled = false;
};

class FakeSpotlightWeatherProvider final : public SpotlightWeatherProvider {
public:
    void refresh() override { ++refreshCalls; }
    void cancel() override { ++cancelCalls; }

    void publishReady(int temperature, const QString &city, const QString &condition)
    {
        emit ready(temperature, city, condition);
    }

    void publishFailure(Failure failure) { emit failed(failure); }

    void reset()
    {
        refreshCalls = 0;
        cancelCalls = 0;
    }

    int refreshCalls = 0;
    int cancelCalls = 0;
};

class RecordingApplicationLauncher final : public ApplicationLauncher {
public:
    RecordingApplicationLauncher() : ApplicationLauncher(QString()) {}

    void launchDesktop(const ApplicationLaunchRequest &request) override
    {
        lastRequest = request;
        ++launchCalls;
        launchCalled = true;
    }

    ApplicationLaunchRequest lastRequest;
    int launchCalls = 0;
    bool launchCalled = false;
};

static SpotlightControllerPaths testControllerPaths()
{
    return {
        QStringLiteral("/test/astrea"),
        QStringLiteral("/test/astrea/Apps/Weather/assets/icons/weather"),
    };
}

static QString writeExecutableScript(const QString &directory, const QString &name,
                                     const QByteArray &contents)
{
    const QString path = directory + QLatin1Char('/') + name;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)
        || file.write(contents) != contents.size())
        return {};
    file.close();
    if (!QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner))
        return {};
    return path;
}

class TestSpotlightBackend : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void testResultsRoles();
    void testResultsClear();
    void testExternalCatalogSnapshot();
    void testSharedCatalogSnapshot();
    void testSharedCatalogExternalProjectionIntegration();
    void testIpcParseCommands();
    void testIpcRoundtrip();
    void testIpcStatusResponse();
    void testIpcLargeCommandRejected();
    void testI18nFallback();
    void testI18nParams();
    void testIconProvider();
    void testGameModePoll();
    void testGameModeInactive();
    void testConfigWatcherDefaults();
    void testConfigWatcherWeatherFlag();
    void testSelectionWrapping();
    void testControllerBackendInitialization();
    void testControllerSearchUsesInjectedBackend();
    void testControllerActivationRecordsUsage();
    void testControllerCatalogUpdateRerunsActiveSearch();
    void testControllerCatalogUpdateFailureSkipsSearch();
    void testControllerNativeAndCatalogIndexModes();
    void testControllerLaunchRequestPreservesFieldsAndOrdering();
    void testControllerLaunchFailureStaysClosed();
    void testControllerLaunchTimeoutReopens();
    void testControllerWeatherSuccessAndRefreshStatus();
    void testControllerWeatherFailureMappings();
    void testControllerWeatherCloseCancelsAndRetainsCache();
    void testControllerWeatherGameModeCancelsAndResumes();
    void testControllerWeatherDisableCancelsAndBlocksRefresh();
    void testControllerWeatherStartupWarmupWhileHidden();
    void testWeatherProcessServiceSuccess();
    void testWeatherProcessServicePermissiveObject();
    void testWeatherProcessServiceNonzeroExit();
    void testWeatherProcessServiceInvalidJson();
    void testWeatherProcessServiceFailedStart();
    void testWeatherProcessServiceCancelSuppressesStaleResult();
    void testRuntimePathsConvertToControllerPaths();
    void testConfigSync_weatherDisabled();
    void testConfigSync_weatherEnabled();
    void testConfigSync_componentDisabled();
    void testDisabledComponentRejectsPresentation();
    void testConfigSync_liveUpdate();
    void testConfigSync_atomicReplacement();
    void testResolveIconJson_validJson();
    void testApplicationLauncher();
    void testSpotlightApplicationLauncherAdapter();
    void testSpotlightDesktopCatalogAdapter();
    void testIconThemePriority_astreaEnv();
    void testIconThemePriority_qsEnv();
    void testIconThemePriority_qt6ct();
    void testIconThemePriority_astreaOverridesQs();
    void testIconThemeFallback_hicolor();
    void testIconThemeFallback_compatibility();
    void testIconThemeWhitespaceIgnored();
    void testIconThemeProviderSwitch();
    void testIconThemeInheritance();

private:
    FakeSpotlightWeatherProvider m_weatherProvider;
};

void TestSpotlightBackend::initTestCase() {
    QCoreApplication::setOrganizationName(QStringLiteral("AstreaOS"));
    QCoreApplication::setApplicationName(QStringLiteral("Astrea Spotlight Test"));
}

void TestSpotlightBackend::init()
{
    m_weatherProvider.reset();
}

void TestSpotlightBackend::testResultsRoles() {
    SpotlightResultsModel model;
    QHash<int, QByteArray> roles = model.roleNames();

    QVERIFY(roles.contains(Qt::UserRole + 1));
    QCOMPARE(roles.value(Qt::UserRole + 1), QByteArray("name"));
    QVERIFY(roles.contains(Qt::UserRole + 5));
    QCOMPARE(roles.value(Qt::UserRole + 5), QByteArray("entryId"));

    QVERIFY(model.rowCount() == 0);
}

void TestSpotlightBackend::testResultsClear() {
    SpotlightResultsModel model;
    QJsonArray arr;
    QJsonObject obj;
    obj[QStringLiteral("name")] = QStringLiteral("TestApp");
    obj[QStringLiteral("id")] = QStringLiteral("testapp");
    obj[QStringLiteral("icon")] = QStringLiteral("test-icon");
    arr.append(obj);

    model.setResults(arr);
    QCOMPARE(model.rowCount(), 1);

    model.clear();
    QCOMPARE(model.rowCount(), 0);
}

void TestSpotlightBackend::testExternalCatalogSnapshot() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QJsonObject entry{
        {QStringLiteral("id"), QStringLiteral("shared-spotlight")},
        {QStringLiteral("name"), QStringLiteral("Shared Spotlight")},
        {QStringLiteral("generic_name"), QStringLiteral("Unified Launcher")},
        {QStringLiteral("comment"), QStringLiteral("Provided by the shared catalog")},
        {QStringLiteral("icon"), QStringLiteral("shared-spotlight-icon")},
        {QStringLiteral("exec"), QStringLiteral("shared-spotlight")},
        {QStringLiteral("try_exec"), QString()},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("unified"), QStringLiteral("catalog")}},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("Utility")}},
        {QStringLiteral("path"), QStringLiteral("/shared/spotlight.desktop")},
        {QStringLiteral("startup_wm_class"), QStringLiteral("SharedSpotlight")},
        {QStringLiteral("desktop_file_name"), QStringLiteral("shared-spotlight.desktop")},
        {QStringLiteral("terminal"), false},
        {QStringLiteral("hidden"), false},
        {QStringLiteral("no_display"), false},
        {QStringLiteral("only_show_in"), QJsonArray{}},
        {QStringLiteral("not_show_in"), QJsonArray{}}
    };

    RustSpotlightBackend backend;
    QString error;
    QVERIFY2(backend.createWithCatalog(tempDir.path(), QStringLiteral("en_US"),
                                       QJsonArray{entry}, &error),
             qPrintable(error));

    QJsonArray results = backend.search(QStringLiteral("shared spotlight"), 6, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(results.size(), 1);
    QCOMPARE(results.first().toObject().value(QStringLiteral("id")).toString(),
             QStringLiteral("shared-spotlight"));

    QVERIFY2(backend.reload(&error), qPrintable(error));
    results = backend.search(QStringLiteral("unified launcher"), 6, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(results.size(), 1);
    QCOMPARE(results.first().toObject().value(QStringLiteral("desktopFileName")).toString(),
             QStringLiteral("shared-spotlight.desktop"));
}

void TestSpotlightBackend::testSharedCatalogSnapshot()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const QString applications = home.path() + QStringLiteral("/.local/share/applications");
    QVERIFY(QDir().mkpath(applications));
    QFile file(applications + QStringLiteral("/m7d-shared.desktop"));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("[Desktop Entry]\nType=Application\nName=M7D Unified Catalog\n"
               "GenericName=Shared Launcher\nComment=One catalog source\n"
               "Icon=m7d-shared-icon\nExec=m7d-shared\nKeywords=unified;shared;\n"
               "Categories=Utility;\n");
    file.close();

    DesktopEntryCatalog catalog;
    catalog.initialize(home.path());

    RustSpotlightBackend backend;
    QString error;
    QVERIFY2(backend.createWithCatalog(home.path(), QStringLiteral("en_US"),
                                       catalog.snapshotJson(), &error),
             qPrintable(error));
    const QJsonArray results = backend.search(QStringLiteral("m7d unified"), 6, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!results.isEmpty());
    QCOMPARE(results.first().toObject().value(QStringLiteral("icon")).toString(),
             QStringLiteral("m7d-shared-icon"));
}

void TestSpotlightBackend::testSharedCatalogExternalProjectionIntegration()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const QString applications = home.path()
        + QStringLiteral("/.local/share/applications/vendor/tools");
    const QString bin = home.path() + QStringLiteral("/bin");
    QVERIFY(QDir().mkpath(applications));
    QVERIFY(QDir().mkpath(bin));

    const QString validExecutable = bin + QStringLiteral("/bridge-runtime");
    QFile executable(validExecutable);
    QVERIFY(executable.open(QIODevice::WriteOnly | QIODevice::Text));
    executable.write("#!/bin/sh\n");
    executable.close();
    QVERIFY(QFile::setPermissions(validExecutable,
                                  QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner));

    auto write = [](const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        QCOMPARE(file.write(contents), static_cast<qint64>(contents.size()));
    };
    write(applications + QStringLiteral("/bridge.desktop"),
          "[Desktop Entry]\nType=Application\nName=Base Bridge\n"
          "Name[pt_BR]=Nome Ponte\nKeywords=base-bridge;\n"
          "Keywords[pt_BR]=palavra-ponte;\nExec=bridge\n"
          "TryExec=bridge-runtime\nStartupWMClass=BridgeApp\n");
    write(home.path() + QStringLiteral("/.local/share/applications/no-display.desktop"),
          "[Desktop Entry]\nType=Application\nName=Raw No Display\n"
          "NoDisplay=true\nExec=raw-no-display\n");
    write(home.path() + QStringLiteral("/.local/share/applications/incompatible.desktop"),
          "[Desktop Entry]\nType=Application\nName=Incompatible\n"
          "OnlyShowIn=GNOME;\nExec=incompatible\n");
    write(home.path() + QStringLiteral("/.local/share/applications/not-show.desktop"),
          "[Desktop Entry]\nType=Application\nName=Not Show\n"
          "NotShowIn=Astrea;\nExec=not-show\n");
    write(home.path() + QStringLiteral("/.local/share/applications/invalid-try-exec.desktop"),
          "[Desktop Entry]\nType=Application\nName=Invalid Try Exec\n"
          "TryExec=missing-bridge-runtime\nExec=invalid-try-exec\n");

    ScopedEnvironment desktop("XDG_CURRENT_DESKTOP", "Astrea");
    ScopedEnvironment path("PATH", bin.toUtf8());
    DesktopEntryCatalog catalog;
    catalog.initialize(home.path());

    QJsonObject nestedRaw;
    QJsonObject noDisplayRaw;
    QJsonObject incompatibleRaw;
    QJsonObject invalidTryExecRaw;
    for (const QJsonValue &value : catalog.snapshotJson()) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("id")).toString();
        if (id == QStringLiteral("vendor-tools-bridge"))
            nestedRaw = object;
        else if (id == QStringLiteral("no-display"))
            noDisplayRaw = object;
        else if (id == QStringLiteral("incompatible"))
            incompatibleRaw = object;
        else if (id == QStringLiteral("invalid-try-exec"))
            invalidTryExecRaw = object;
    }
    QVERIFY(!nestedRaw.isEmpty());
    QVERIFY(!noDisplayRaw.isEmpty());
    QVERIFY(!incompatibleRaw.isEmpty());
    QVERIFY(!invalidTryExecRaw.isEmpty());
    QCOMPARE(nestedRaw.value(QStringLiteral("desktop_file_name")).toString(),
             QStringLiteral("vendor-tools-bridge.desktop"));
    QCOMPARE(nestedRaw.value(QStringLiteral("localized_keywords")).toObject()
                 .value(QStringLiteral("pt_BR")).toArray().first().toString(),
             QStringLiteral("palavra-ponte"));
    QCOMPARE(noDisplayRaw.value(QStringLiteral("no_display")).toBool(), true);
    QCOMPARE(incompatibleRaw.value(QStringLiteral("only_show_in")).toArray().first().toString(),
             QStringLiteral("GNOME"));

    RustSpotlightBackend backend;
    QString error;
    QVERIFY2(backend.createWithCatalog(home.path(), QStringLiteral("pt_BR.UTF-8"),
                                       catalog.snapshotJson(), &error),
             qPrintable(error));

    QJsonArray results = backend.search(QStringLiteral("nome ponte"), 6, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(results.size(), 1);
    const QJsonObject nestedResult = results.first().toObject();
    QCOMPARE(nestedResult.value(QStringLiteral("id")).toString(),
             QStringLiteral("vendor-tools-bridge"));
    QCOMPARE(nestedResult.value(QStringLiteral("desktopFileName")).toString(),
             QStringLiteral("vendor-tools-bridge.desktop"));
    const QJsonArray keywordResults = backend.search(QStringLiteral("palavra ponte"), 6, &error);
    bool foundLocalizedKeyword = false;
    for (const QJsonValue &value : keywordResults) {
        if (value.toObject().value(QStringLiteral("id")).toString()
            == QStringLiteral("vendor-tools-bridge")) {
            foundLocalizedKeyword = true;
            break;
        }
    }
    QVERIFY(foundLocalizedKeyword);
    auto resultContainsId = [](const QJsonArray &values, const QString &id) {
        for (const QJsonValue &value : values) {
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                return true;
        }
        return false;
    };
    QVERIFY(!resultContainsId(backend.search(QStringLiteral("raw no display"), 6, &error),
                             QStringLiteral("no-display")));
    QVERIFY(!resultContainsId(backend.search(QStringLiteral("incompatible"), 6, &error),
                             QStringLiteral("incompatible")));
    QVERIFY(!resultContainsId(backend.search(QStringLiteral("not show"), 6, &error),
                             QStringLiteral("not-show")));
    QVERIFY(!resultContainsId(backend.search(QStringLiteral("invalid try exec"), 6, &error),
                             QStringLiteral("invalid-try-exec")));
}

void TestSpotlightBackend::testIpcParseCommands() {
    using IpcCommand = SpotlightIpcServer::IpcCommand;

    auto cmd = SpotlightIpcServer::parseCommand(QStringLiteral("show"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Show);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("hide"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Hide);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("toggle"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Toggle);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("query firefox"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Query);
    QCOMPARE(cmd.text, QStringLiteral("firefox"));

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("status"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Status);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("activate"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Activate);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("reload-index"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::ReloadIndex);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("unknown-command"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Unknown);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("--toggle"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Toggle);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("--query firefox test"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Query);

    cmd = SpotlightIpcServer::parseCommand(QStringLiteral("--daemon"));
    QCOMPARE(cmd.type, SpotlightIpcServer::Command::Hide);
}

void TestSpotlightBackend::testIpcRoundtrip() {
    QString serverName = QStringLiteral("astrea-spotlight-test-ipc");
    QLocalServer::removeServer(serverName);

    SpotlightIpcServer server;
    QSignalSpy spy(&server, &SpotlightIpcServer::commandReceived);
    QVERIFY(server.listen(serverName));

    {
        SpotlightIpcServer::IpcCommand cmd;
        cmd.type = SpotlightIpcServer::Command::Toggle;
        QVERIFY(SpotlightIpcServer::sendCommand(serverName, cmd));
    }

    QTRY_COMPARE(spy.count(), 1);
    auto received = spy.at(0).at(0).value<SpotlightIpcServer::IpcCommand>();
    QCOMPARE(received.type, SpotlightIpcServer::Command::Toggle);

    server.stopListening();
    QLocalServer::removeServer(serverName);
}

void TestSpotlightBackend::testIpcStatusResponse() {
    QString serverName = QStringLiteral("astrea-spotlight-test-status2");
    QLocalServer::removeServer(serverName);

    SpotlightIpcServer server;
    QSignalSpy spy(&server, &SpotlightIpcServer::commandReceived);
    QVERIFY(server.listen(serverName));

    bool callbackCalled = false;
    server.setReplyCallback([&](const SpotlightIpcServer::IpcCommand &cmd) {
        Q_UNUSED(cmd);
        callbackCalled = true;
        return QStringLiteral("visible=0;open=0;results=0;component=1;gamemode=0;layershell=unavailable");
    });

    SpotlightIpcServer::IpcCommand statusCmd;
    statusCmd.type = SpotlightIpcServer::Command::Status;
    QByteArray replyBytes = SpotlightIpcServer::requestReply(serverName, statusCmd, 500);
    QVERIFY(!replyBytes.isEmpty());
    QString reply = QString::fromUtf8(replyBytes);
    QVERIFY(spy.count() == 1 || spy.wait(500));
    QCOMPARE(spy.count(), 1);
    QVERIFY(callbackCalled);

    QVERIFY(reply.contains(QStringLiteral("visible=0")));
    QVERIFY(reply.contains(QStringLiteral("open=0")));
    QVERIFY(reply.contains(QStringLiteral("results=0")));
    QVERIFY(reply.contains(QStringLiteral("component=1")));
    QVERIFY(reply.contains(QStringLiteral("gamemode=0")));
    QVERIFY(reply.contains(QStringLiteral("layershell=unavailable")));

    server.stopListening();
    QLocalServer::removeServer(serverName);
}

void TestSpotlightBackend::testIpcLargeCommandRejected() {
    QString serverName = QStringLiteral("astrea-spotlight-test-large");
    QLocalServer::removeServer(serverName);

    SpotlightIpcServer server;
    QSignalSpy spy(&server, &SpotlightIpcServer::commandReceived);
    QVERIFY(server.listen(serverName));

    QString longQuery = QStringLiteral("a").repeated(5000);
    QLocalSocket socket;
    socket.connectToServer(serverName);
    QVERIFY(socket.waitForConnected(500));
    QByteArray data = "query " + longQuery.toUtf8() + "\n";
    QVERIFY(data.size() > 4096);
    socket.write(data);
    socket.waitForBytesWritten(500);
    socket.disconnectFromServer();

    QTest::qWait(200);
    QCOMPARE(spy.count(), 0);

    server.stopListening();
    QLocalServer::removeServer(serverName);
}

void TestSpotlightBackend::testI18nFallback() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QDir dir(tempDir.path());
    QFile file(dir.filePath(QStringLiteral("en_US.json")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{\"test.key\": \"Test Value\"}");
    file.close();

    AstreaI18n i18n(tempDir.path());
    QCOMPARE(i18n.tr(QStringLiteral("test.key")), QStringLiteral("Test Value"));
    QCOMPARE(i18n.tr(QStringLiteral("missing.key"), QStringLiteral("Fallback")), QStringLiteral("Fallback"));
    QCOMPARE(i18n.tr(QStringLiteral("missing.key")), QStringLiteral("missing.key"));
}

void TestSpotlightBackend::testI18nParams() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QDir dir(tempDir.path());
    QFile file(dir.filePath(QStringLiteral("en_US.json")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{\"greeting\": \"Hello {name}!\"}");
    file.close();

    AstreaI18n i18n(tempDir.path());
    QVariantMap params;
    params[QStringLiteral("name")] = QStringLiteral("World");
    QCOMPARE(i18n.tr(QStringLiteral("greeting"), {}, params), QStringLiteral("Hello World!"));
}

void TestSpotlightBackend::testIconProvider() {
    AstreaIconProvider provider;
    QSize size;

    // Missing icon returns null pixmap (QML shows initials fallback)
    QPixmap missing = provider.requestPixmap(QStringLiteral("non-existent-icon-that-wont-crash"), &size, QSize(48, 48));
    QVERIFY(missing.isNull());

    // Empty icon name returns null
    QPixmap empty = provider.requestPixmap(QString(), &size, QSize(48, 48));
    QVERIFY(empty.isNull());

    // Blank icon name returns null
    QPixmap blank = provider.requestPixmap(QStringLiteral(" "), &size, QSize(48, 48));
    QVERIFY(blank.isNull());
}

void TestSpotlightBackend::testGameModePoll() {
    QVERIFY(GameModeMonitor::parseGameModeOutput("gamemoded is active"));
    QVERIFY(GameModeMonitor::parseGameModeOutput("active"));
    QVERIFY(GameModeMonitor::parseGameModeOutput("  GAMEMODED IS ACTIVE  "));

    QVERIFY(!GameModeMonitor::parseGameModeOutput("gamemoded is not active"));
    QVERIFY(!GameModeMonitor::parseGameModeOutput("inactive"));
    QVERIFY(!GameModeMonitor::parseGameModeOutput(""));
    QVERIFY(!GameModeMonitor::parseGameModeOutput("gamemoded: no client connected"));
    QVERIFY(!GameModeMonitor::parseGameModeOutput("garbage text"));
}

void TestSpotlightBackend::testGameModeInactive() {
    QVERIFY(!GameModeMonitor::parseGameModeOutput("gamemoded is not active"));
    QVERIFY(!GameModeMonitor::parseGameModeOutput("is not active"));
    QVERIFY(!GameModeMonitor::parseGameModeOutput("inactive"));
    QVERIFY(!GameModeMonitor::parseGameModeOutput("INACTIVE"));
    QVERIFY(!GameModeMonitor::parseGameModeOutput(""));
}

void TestSpotlightBackend::testConfigWatcherDefaults() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString configPath = tempDir.path() + QStringLiteral("/spotlight.json");
    QString componentsPath = tempDir.path() + QStringLiteral("/components.json");

    {
        QFile f(componentsPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"spotlight\": false}");
        f.close();
    }

    SpotlightConfigWatcher watcher(configPath, componentsPath);
    QVERIFY(!watcher.componentEnabled());

    watcher.refresh();
    QVERIFY(!watcher.componentEnabled());
}

void TestSpotlightBackend::testConfigWatcherWeatherFlag() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString configPath = tempDir.path() + QStringLiteral("/spotlight.json");
    QString componentsPath = tempDir.path() + QStringLiteral("/components.json");

    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": false}");
        f.close();
    }

    SpotlightConfigWatcher watcher(configPath, componentsPath);
    QVERIFY(!watcher.weatherEnabled());

    // Update config with weather: true
    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": true}");
        f.close();
    }
    watcher.refresh();
    QVERIFY(watcher.weatherEnabled());
}

void TestSpotlightBackend::testSelectionWrapping() {
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    controller.setWeatherEnabled(false);
    SpotlightResultsModel *model = controller.resultsModel();

    QJsonArray arr;
    for (int i = 0; i < 3; i++) {
        QJsonObject obj;
        obj[QStringLiteral("name")] = QStringLiteral("App%1").arg(i);
        obj[QStringLiteral("id")] = QStringLiteral("app%1").arg(i);
        arr.append(obj);
    }
    model->setResults(arr);
    QCOMPARE(model->rowCount(), 3);

    controller.setSelectedIndex(0);
    QCOMPARE(controller.selectedIndex(), 0);
    controller.setSelectedIndex(2);
    QCOMPARE(controller.selectedIndex(), 2);
    controller.setSelectedIndex(-1);
    QCOMPARE(controller.selectedIndex(), 0);
    controller.setSelectedIndex(100);
    QCOMPARE(controller.selectedIndex(), 2);

    controller.setSelectedIndex(0);
    controller.moveSelection(1);
    QCOMPARE(controller.selectedIndex(), 1);
    controller.moveSelection(1);
    QCOMPARE(controller.selectedIndex(), 2);
    controller.moveSelection(1);
    QCOMPARE(controller.selectedIndex(), 0);
    controller.moveSelection(-1);
    QCOMPARE(controller.selectedIndex(), 2);
}

void TestSpotlightBackend::testControllerBackendInitialization()
{
    const SpotlightControllerPaths paths = testControllerPaths();
    QString error;

    FakeSpotlightBackend nativeBackend;
    FakeSpotlightLauncher nativeLauncher;
    SpotlightController nativeController(paths, nativeBackend, nativeLauncher, m_weatherProvider);
    QVERIFY2(nativeController.init(QStringLiteral("pt_BR"), &error), qPrintable(error));
    QCOMPARE(nativeBackend.createCalls, 1);
    QCOMPARE(nativeBackend.createWithCatalogCalls, 0);
    QCOMPARE(nativeBackend.lastAstreaRoot, paths.astreaRoot);
    QCOMPARE(nativeBackend.lastLocale, QStringLiteral("pt_BR"));

    FakeSpotlightCatalog catalog;
    const QJsonArray snapshot{QJsonObject{{QStringLiteral("id"), QStringLiteral("catalog-app")}}};
    catalog.setSnapshot(snapshot);
    FakeSpotlightBackend catalogBackend;
    FakeSpotlightLauncher catalogLauncher;
    SpotlightController catalogController(paths, catalogBackend, catalogLauncher,
                                           m_weatherProvider, &catalog);
    QVERIFY2(catalogController.init(QStringLiteral("fr_FR"), &error), qPrintable(error));
    QCOMPARE(catalogBackend.createCalls, 0);
    QCOMPARE(catalogBackend.createWithCatalogCalls, 1);
    QCOMPARE(catalogBackend.lastAstreaRoot, paths.astreaRoot);
    QCOMPARE(catalogBackend.lastLocale, QStringLiteral("fr_FR"));
    QCOMPARE(catalogBackend.lastCatalog, snapshot);
}

void TestSpotlightBackend::testControllerSearchUsesInjectedBackend()
{
    FakeSpotlightBackend backend;
    backend.searchResults = QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("fake-app")},
        {QStringLiteral("name"), QStringLiteral("Fake Application")},
    }};
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    controller.setWeatherEnabled(false);
    controller.setQuery(QStringLiteral("  test query  "));

    QCOMPARE(backend.searchCalls, 1);
    QCOMPARE(backend.lastQuery, QStringLiteral("test query"));
    QCOMPARE(backend.lastLimit, 6);
    QCOMPARE(controller.resultsModel()->resultCount(), 1);
    QCOMPARE(controller.resultsModel()->resultAt(0).id, QStringLiteral("fake-app"));
}

void TestSpotlightBackend::testControllerActivationRecordsUsage()
{
    FakeSpotlightBackend backend;
    backend.searchResults = QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("fake-app.desktop")},
        {QStringLiteral("name"), QStringLiteral("Fake Application")},
    }};
    FakeSpotlightLauncher launcher;
    QStringList events;
    backend.eventLog = &events;
    launcher.eventLog = &events;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    launcher.isOpen = [&controller] { return controller.isOpen(); };
    controller.setWeatherEnabled(false);
    controller.setQuery(QStringLiteral("fake"));
    events.clear();
    controller.launch(0);

    QCOMPARE(backend.recordedLaunches, QStringList{QStringLiteral("fake-app.desktop")});
    QCOMPARE(events, (QStringList{QStringLiteral("recordLaunch"), QStringLiteral("launch")}));
    QVERIFY(!launcher.openWhenSubmitted);
    QVERIFY(launcher.launchCalled);
}

void TestSpotlightBackend::testControllerCatalogUpdateRerunsActiveSearch()
{
    FakeSpotlightBackend backend;
    backend.searchResults = QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("active-app")},
        {QStringLiteral("name"), QStringLiteral("Active Application")},
    }};
    FakeSpotlightLauncher launcher;
    FakeSpotlightCatalog catalog;
    const QJsonArray currentSnapshot{
        QJsonObject{{QStringLiteral("id"), QStringLiteral("updated-app")}}
    };
    catalog.setSnapshot(currentSnapshot);
    SpotlightController controller(testControllerPaths(), backend, launcher,
                                    m_weatherProvider, &catalog);
    controller.setWeatherEnabled(false);
    controller.setQuery(QStringLiteral("  active query  "));
    QCOMPARE(backend.searchCalls, 1);
    QCOMPARE(backend.lastQuery, QStringLiteral("active query"));
    QCOMPARE(backend.lastLimit, 6);

    catalog.publishUpdated();

    QCOMPARE(backend.setCatalogCalls, 1);
    QCOMPARE(backend.lastCatalog, currentSnapshot);
    QCOMPARE(backend.searchCalls, 2);
    QCOMPARE(backend.searchQueries.last(), QStringLiteral("active query"));
    QCOMPARE(backend.searchLimits.last(), 6);
}

void TestSpotlightBackend::testControllerCatalogUpdateFailureSkipsSearch()
{
    FakeSpotlightBackend backend;
    backend.searchResults = QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("active-app")},
        {QStringLiteral("name"), QStringLiteral("Active Application")},
    }};
    backend.setCatalogResult = false;
    FakeSpotlightLauncher launcher;
    FakeSpotlightCatalog catalog;
    catalog.setSnapshot(QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("rejected-snapshot")},
    }});
    SpotlightController controller(testControllerPaths(), backend, launcher,
                                    m_weatherProvider, &catalog);
    controller.setWeatherEnabled(false);
    controller.setQuery(QStringLiteral("active query"));
    QCOMPARE(backend.searchCalls, 1);

    catalog.publishUpdated();

    QCOMPARE(backend.setCatalogCalls, 1);
    QCOMPARE(backend.lastCatalog, catalog.snapshotJson());
    QCOMPARE(backend.searchCalls, 1);
    QCOMPARE(controller.query(), QStringLiteral("active query"));
}

void TestSpotlightBackend::testControllerNativeAndCatalogIndexModes()
{
    const SpotlightControllerPaths paths = testControllerPaths();
    const QJsonArray backendDirectories{QStringLiteral("/native/apps")};

    FakeSpotlightBackend nativeBackend;
    nativeBackend.watchedDirs = backendDirectories;
    FakeSpotlightLauncher nativeLauncher;
    SpotlightController nativeController(paths, nativeBackend, nativeLauncher, m_weatherProvider);
    nativeController.setWeatherEnabled(false);
    QVERIFY(nativeController.init(QStringLiteral("en_US")));
    QCOMPARE(nativeBackend.createCalls, 1);
    QCOMPARE(nativeBackend.createWithCatalogCalls, 0);
    nativeController.reloadIndex();
    QCOMPARE(nativeBackend.reloadCalls, 1);
    QCOMPARE(nativeBackend.setCatalogCalls, 0);
    QCOMPARE(nativeController.watchedDirectories(), backendDirectories);
    QVERIFY(nativeController.setLocale(QStringLiteral("pt_BR")));
    QCOMPARE(nativeBackend.createCalls, 2);
    QCOMPARE(nativeBackend.createWithCatalogCalls, 0);
    QCOMPARE(nativeBackend.reloadCalls, 2);

    FakeSpotlightCatalog catalog;
    const QJsonArray catalogSnapshot{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("catalog-app")},
    }};
    catalog.setSnapshot(catalogSnapshot);
    catalog.setWatchedDirectories({QStringLiteral("/catalog/apps")});
    FakeSpotlightBackend catalogBackend;
    FakeSpotlightLauncher catalogLauncher;
    SpotlightController catalogController(paths, catalogBackend, catalogLauncher,
                                           m_weatherProvider, &catalog);
    catalogController.setWeatherEnabled(false);
    QVERIFY(catalogController.init(QStringLiteral("en_US")));
    QCOMPARE(catalogBackend.createCalls, 0);
    QCOMPARE(catalogBackend.createWithCatalogCalls, 1);
    QCOMPARE(catalogBackend.lastCatalog, catalogSnapshot);
    catalogController.reloadIndex();
    QCOMPARE(catalogBackend.reloadCalls, 0);
    QCOMPARE(catalogBackend.setCatalogCalls, 1);
    QCOMPARE(catalogController.watchedDirectories(), QJsonArray{QStringLiteral("/catalog/apps")});
    QVERIFY(catalogController.setLocale(QStringLiteral("pt_BR")));
    QCOMPARE(catalogBackend.createCalls, 0);
    QCOMPARE(catalogBackend.createWithCatalogCalls, 2);
    QCOMPARE(catalogBackend.setCatalogCalls, 2);
    QCOMPARE(catalogBackend.lastCatalog, catalogSnapshot);
}

void TestSpotlightBackend::testControllerLaunchRequestPreservesFieldsAndOrdering()
{
    FakeSpotlightBackend backend;
    backend.searchResults = QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("launch-id")},
        {QStringLiteral("name"), QStringLiteral("Launch App")},
        {QStringLiteral("icon"), QStringLiteral("launch-icon")},
        {QStringLiteral("exec"), QStringLiteral("launch-command --flag")},
        {QStringLiteral("desktopFileName"), QStringLiteral("launch-app.desktop")},
        {QStringLiteral("desktopFilePath"), QStringLiteral("/apps/launch-app.desktop")},
    }};
    FakeSpotlightLauncher launcher;
    QStringList events;
    backend.eventLog = &events;
    launcher.eventLog = &events;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    launcher.isOpen = [&controller] { return controller.isOpen(); };
    controller.setWeatherEnabled(false);
    controller.setQuery(QStringLiteral("launch app"));
    events.clear();

    controller.launch(0);

    QCOMPARE(launcher.requests.size(), 1);
    const SpotlightLaunchRequest request = launcher.requests.first();
    QCOMPARE(request.desktopId, QStringLiteral("launch-id"));
    QCOMPARE(request.desktopFileName, QStringLiteral("launch-app.desktop"));
    QCOMPARE(request.exec, QStringLiteral("launch-command --flag"));
    QCOMPARE(request.appName, QStringLiteral("Launch App"));
    QCOMPARE(request.iconName, QStringLiteral("launch-icon"));
    QCOMPARE(request.desktopFilePath, QStringLiteral("/apps/launch-app.desktop"));
    QCOMPARE(events, (QStringList{QStringLiteral("recordLaunch"), QStringLiteral("launch")}));
    QVERIFY(!launcher.openWhenSubmitted);
}

void TestSpotlightBackend::testControllerLaunchFailureStaysClosed()
{
    FakeSpotlightBackend backend;
    backend.searchResults = QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("failure-id")},
        {QStringLiteral("name"), QStringLiteral("Failure App")},
    }};
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    controller.setWeatherEnabled(false);
    controller.setQuery(QStringLiteral("failure"));
    controller.launch(0);
    QVERIFY(!controller.isOpen());
    QSignalSpy failureSpy(&controller, &SpotlightController::launchFailed);

    launcher.publishFailure(QStringLiteral("failure-id"), QStringLiteral("launch denied"));

    QCOMPARE(failureSpy.count(), 1);
    QCOMPARE(failureSpy.takeFirst().at(0).toString(), QStringLiteral("launch denied"));
    QVERIFY(!controller.isOpen());
}

void TestSpotlightBackend::testControllerLaunchTimeoutReopens()
{
    FakeSpotlightBackend backend;
    backend.searchResults = QJsonArray{QJsonObject{
        {QStringLiteral("id"), QStringLiteral("timeout-id")},
        {QStringLiteral("name"), QStringLiteral("Timeout App")},
    }};
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    controller.setWeatherEnabled(false);
    controller.setQuery(QStringLiteral("timeout"));
    controller.launch(0);
    QVERIFY(!controller.isOpen());
    QSignalSpy failureSpy(&controller, &SpotlightController::launchFailed);

    launcher.publishTimeout(QStringLiteral("timeout-id"));

    QCOMPARE(failureSpy.count(), 1);
    QCOMPARE(failureSpy.takeFirst().at(0).toString(),
             QStringLiteral("Launch timed out: timeout-id"));
    QVERIFY(controller.isOpen());
}

void TestSpotlightBackend::testControllerWeatherSuccessAndRefreshStatus()
{
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    QSignalSpy weatherChangedSpy(&controller, &SpotlightController::weatherChanged);

    QVERIFY(controller.weatherEnabled());
    controller.refreshWeather();

    QCOMPARE(m_weatherProvider.refreshCalls, 1);
    QVERIFY(controller.weatherLoading());
    QVERIFY(!controller.weatherReady());
    QCOMPARE(controller.weatherStatusText(), QStringLiteral("Loading"));
    controller.refreshWeather();
    QCOMPARE(m_weatherProvider.refreshCalls, 1);

    m_weatherProvider.publishReady(23, QStringLiteral("Test City"),
                                   QStringLiteral("Partly sunny"));

    QVERIFY(controller.weatherReady());
    QVERIFY(!controller.weatherLoading());
    QCOMPARE(controller.weatherTemp(), 23);
    QCOMPARE(controller.weatherCity(), QStringLiteral("Test City"));
    QCOMPARE(controller.weatherCondition(), QStringLiteral("Partly sunny"));
    QVERIFY(controller.weatherStatusText().isEmpty());
    QCOMPARE(controller.weatherIconSource(), QUrl::fromLocalFile(
                 QStringLiteral("/test/astrea/Apps/Weather/assets/icons/weather/partially_cloudy.png")));
    QCOMPARE(weatherChangedSpy.count(), 2);

    controller.refreshWeather();

    QCOMPARE(m_weatherProvider.refreshCalls, 2);
    QVERIFY(controller.weatherLoading());
    QCOMPARE(controller.weatherStatusText(), QStringLiteral("Updating"));
}

void TestSpotlightBackend::testControllerWeatherFailureMappings()
{
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    QSignalSpy weatherChangedSpy(&controller, &SpotlightController::weatherChanged);

    const QList<QPair<SpotlightWeatherProvider::Failure, QString>> failures{
        {SpotlightWeatherProvider::Failure::NoData, QStringLiteral("No weather data")},
        {SpotlightWeatherProvider::Failure::InvalidData, QStringLiteral("Invalid weather data")},
        {SpotlightWeatherProvider::Failure::ConnectionFailed, QStringLiteral("Connection failed")},
    };
    controller.refreshWeather();
    m_weatherProvider.publishReady(12, QStringLiteral("Previous City"),
                                   QStringLiteral("Overcast"));
    const int previousTemperature = controller.weatherTemp();
    const QString previousCity = controller.weatherCity();
    const QString previousCondition = controller.weatherCondition();
    const QUrl previousIcon = controller.weatherIconSource();

    for (const auto &[failure, expectedText] : failures) {
        controller.refreshWeather();
        QVERIFY(controller.weatherLoading());
        const int changeCount = weatherChangedSpy.count();

        m_weatherProvider.publishFailure(failure);

        QVERIFY(!controller.weatherReady());
        QVERIFY(!controller.weatherLoading());
        QCOMPARE(controller.weatherStatusText(), expectedText);
        QCOMPARE(controller.weatherTemp(), previousTemperature);
        QCOMPARE(controller.weatherCity(), previousCity);
        QCOMPARE(controller.weatherCondition(), previousCondition);
        QCOMPARE(controller.weatherIconSource(), previousIcon);
        QCOMPARE(weatherChangedSpy.count(), changeCount + 1);
    }
    QCOMPARE(m_weatherProvider.refreshCalls, failures.size() + 1);
}

void TestSpotlightBackend::testControllerWeatherCloseCancelsAndRetainsCache()
{
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);

    controller.show();
    QCOMPARE(m_weatherProvider.refreshCalls, 1);
    QVERIFY(controller.isOpen());
    m_weatherProvider.publishReady(18, QStringLiteral("Cached City"),
                                   QStringLiteral("Overcast"));

    const int cachedTemperature = controller.weatherTemp();
    const QString cachedCity = controller.weatherCity();
    const QString cachedCondition = controller.weatherCondition();
    const QUrl cachedIcon = controller.weatherIconSource();
    controller.refreshWeather();
    QCOMPARE(m_weatherProvider.refreshCalls, 2);
    QCOMPARE(controller.weatherStatusText(), QStringLiteral("Updating"));

    controller.close();

    QCOMPARE(m_weatherProvider.cancelCalls, 1);
    QVERIFY(!controller.isOpen());
    QVERIFY(!controller.weatherLoading());
    QVERIFY(controller.weatherReady());
    QCOMPARE(controller.weatherTemp(), cachedTemperature);
    QCOMPARE(controller.weatherCity(), cachedCity);
    QCOMPARE(controller.weatherCondition(), cachedCondition);
    QCOMPARE(controller.weatherIconSource(), cachedIcon);

    controller.show();
    QCOMPARE(m_weatherProvider.refreshCalls, 2);
}

void TestSpotlightBackend::testControllerWeatherGameModeCancelsAndResumes()
{
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    QSignalSpy openChangedSpy(&controller, &SpotlightController::openChanged);

    controller.show();
    QCOMPARE(m_weatherProvider.refreshCalls, 1);
    QVERIFY(controller.weatherLoading());
    const int openChangeCount = openChangedSpy.count();

    controller.setGameModeActive(true);

    QCOMPARE(m_weatherProvider.cancelCalls, 1);
    QVERIFY(controller.isOpen());
    QVERIFY(!controller.weatherLoading());
    QCOMPARE(openChangedSpy.count(), openChangeCount);
    controller.refreshWeather();
    QCOMPARE(m_weatherProvider.refreshCalls, 1);

    controller.setGameModeActive(false);

    QCOMPARE(m_weatherProvider.refreshCalls, 2);
    QVERIFY(controller.weatherLoading());
}

void TestSpotlightBackend::testControllerWeatherDisableCancelsAndBlocksRefresh()
{
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);

    controller.show();
    QCOMPARE(m_weatherProvider.refreshCalls, 1);
    controller.setWeatherEnabled(false);

    QCOMPARE(m_weatherProvider.cancelCalls, 1);
    QVERIFY(!controller.weatherEnabled());
    QVERIFY(!controller.weatherReady());
    QVERIFY(!controller.weatherLoading());
    QCOMPARE(controller.weatherStatusText(), QStringLiteral("Disabled"));
    controller.refreshWeather();
    QCOMPARE(m_weatherProvider.refreshCalls, 1);

    controller.close();
    controller.setWeatherEnabled(true);
    QCOMPARE(m_weatherProvider.refreshCalls, 1);
}

void TestSpotlightBackend::testControllerWeatherStartupWarmupWhileHidden()
{
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    QElapsedTimer elapsed;
    elapsed.start();
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);

    QTRY_VERIFY_WITH_TIMEOUT(m_weatherProvider.refreshCalls == 1, 1500);

    QVERIFY(!controller.isOpen());
    QVERIFY(controller.weatherLoading());
    QVERIFY(elapsed.elapsed() >= 450);
}

void TestSpotlightBackend::testWeatherProcessServiceSuccess()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString executable = writeExecutableScript(
        tempDir.path(), QStringLiteral("weather-cli"),
        "#!/bin/sh\n[ \"$#\" -eq 1 ] && [ \"$1\" = summary ] || exit 73\n"
        "printf '%s\\n' '{\"temp\":23,\"city\":\"Test City\",\"condition\":\"Partly cloudy\"}'\n");
    QVERIFY(!executable.isEmpty());

    SpotlightWeatherProcessService service(executable);
    QSignalSpy readySpy(&service, &SpotlightWeatherProvider::ready);
    QSignalSpy failedSpy(&service, &SpotlightWeatherProvider::failed);
    service.refresh();

    QTRY_COMPARE_WITH_TIMEOUT(readySpy.count(), 1, 3000);
    QCOMPARE(failedSpy.count(), 0);
    const QList<QVariant> values = readySpy.takeFirst();
    QCOMPARE(values.at(0).toInt(), 23);
    QCOMPARE(values.at(1).toString(), QStringLiteral("Test City"));
    QCOMPARE(values.at(2).toString(), QStringLiteral("Partly cloudy"));
}

void TestSpotlightBackend::testWeatherProcessServicePermissiveObject()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString executable = writeExecutableScript(
        tempDir.path(), QStringLiteral("weather-cli"),
        "#!/bin/sh\n[ \"$#\" -eq 1 ] && [ \"$1\" = summary ] || exit 73\n"
        "printf '%s\\n' '{}'\n");
    QVERIFY(!executable.isEmpty());

    SpotlightWeatherProcessService service(executable);
    QSignalSpy readySpy(&service, &SpotlightWeatherProvider::ready);
    QSignalSpy failedSpy(&service, &SpotlightWeatherProvider::failed);
    service.refresh();

    QTRY_COMPARE_WITH_TIMEOUT(readySpy.count(), 1, 3000);
    QCOMPARE(failedSpy.count(), 0);
    const QList<QVariant> values = readySpy.takeFirst();
    QCOMPARE(values.at(0).toInt(), 0);
    QCOMPARE(values.at(1).toString(), QString());
    QCOMPARE(values.at(2).toString(), QString());
}

void TestSpotlightBackend::testWeatherProcessServiceNonzeroExit()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString executable = writeExecutableScript(
        tempDir.path(), QStringLiteral("weather-cli"),
        "#!/bin/sh\n[ \"$#\" -eq 1 ] && [ \"$1\" = summary ] || exit 73\nexit 5\n");
    QVERIFY(!executable.isEmpty());

    SpotlightWeatherProcessService service(executable);
    QSignalSpy readySpy(&service, &SpotlightWeatherProvider::ready);
    QSignalSpy failedSpy(&service, &SpotlightWeatherProvider::failed);
    service.refresh();

    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 3000);
    QCOMPARE(readySpy.count(), 0);
    QCOMPARE(failedSpy.takeFirst().at(0).value<SpotlightWeatherProvider::Failure>(),
             SpotlightWeatherProvider::Failure::NoData);
}

void TestSpotlightBackend::testWeatherProcessServiceInvalidJson()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString executable = writeExecutableScript(
        tempDir.path(), QStringLiteral("weather-cli"),
        "#!/bin/sh\n[ \"$#\" -eq 1 ] && [ \"$1\" = summary ] || exit 73\n"
        "printf '%s\\n' 'not-json'\n");
    QVERIFY(!executable.isEmpty());

    SpotlightWeatherProcessService service(executable);
    QSignalSpy readySpy(&service, &SpotlightWeatherProvider::ready);
    QSignalSpy failedSpy(&service, &SpotlightWeatherProvider::failed);
    service.refresh();

    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 3000);
    QCOMPARE(readySpy.count(), 0);
    QCOMPARE(failedSpy.takeFirst().at(0).value<SpotlightWeatherProvider::Failure>(),
             SpotlightWeatherProvider::Failure::InvalidData);
}

void TestSpotlightBackend::testWeatherProcessServiceFailedStart()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString executable = tempDir.path() + QStringLiteral("/missing-weather-cli");

    SpotlightWeatherProcessService service(executable);
    QSignalSpy readySpy(&service, &SpotlightWeatherProvider::ready);
    QSignalSpy failedSpy(&service, &SpotlightWeatherProvider::failed);
    service.refresh();

    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 3000);
    QCOMPARE(readySpy.count(), 0);
    QTest::qWait(50);
    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(failedSpy.takeFirst().at(0).value<SpotlightWeatherProvider::Failure>(),
             SpotlightWeatherProvider::Failure::ConnectionFailed);
}

void TestSpotlightBackend::testWeatherProcessServiceCancelSuppressesStaleResult()
{
    QTest::failOnWarning(QRegularExpression(
        QStringLiteral("^QProcess: Destroyed while process .* is still running")));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString executable = writeExecutableScript(
        tempDir.path(), QStringLiteral("weather-cli"),
        "#!/bin/sh\n[ \"$#\" -eq 1 ] && [ \"$1\" = summary ] || exit 73\n"
        "sleep 0.15\n"
        "printf '%s\\n' '{\"temp\":23,\"city\":\"Test City\",\"condition\":\"Clear\"}'\n");
    QVERIFY(!executable.isEmpty());

    SpotlightWeatherProcessService service(executable);
    QSignalSpy readySpy(&service, &SpotlightWeatherProvider::ready);
    QSignalSpy failedSpy(&service, &SpotlightWeatherProvider::failed);
    service.refresh();
    service.cancel();

    QTest::qWait(350);
    QCOMPARE(readySpy.count(), 0);
    QCOMPARE(failedSpy.count(), 0);

    service.refresh();
    QTRY_COMPARE_WITH_TIMEOUT(readySpy.count(), 1, 3000);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(readySpy.takeFirst().at(0).toInt(), 23);
}

void TestSpotlightBackend::testRuntimePathsConvertToControllerPaths()
{
    ScopedEnvironment root("ASTREA_ROOT", "/test/resolved-root");
    const SpotlightRuntimePaths runtimePaths = SpotlightRuntimePaths::fromEnvironment();
    const SpotlightControllerPaths paths = runtimePaths.controllerPaths();

    QCOMPARE(paths.astreaRoot, QStringLiteral("/test/resolved-root"));
    QCOMPARE(paths.weatherAssetDirectory,
             QStringLiteral("/test/resolved-root/Apps/Weather/assets/icons/weather"));
    QCOMPARE(runtimePaths.weatherCli(), QStringLiteral("/test/resolved-root/bin/weather-cli"));
}

void TestSpotlightBackend::testApplicationLauncher() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString launchPath = tempDir.path() + QStringLiteral("/astrea-launch");
    QFile f(launchPath);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("#!/bin/sh\necho \"$@\" > \"$0.output\"\n");
    f.close();
    f.setPermissions(QFileDevice::ExeOwner | QFileDevice::ExeUser |
                     QFileDevice::ReadOwner | QFileDevice::ReadUser |
                     QFileDevice::WriteOwner);

    // The session may provide a Typhon shell bridge, which otherwise overrides
    // launchPath and sends this test's requests to the real shell.
    ScopedEnvironment compositor("ASTREA_COMPOSITOR", "TYPHON");
    ScopedEnvironment bridge("ASTREA_SHELL_CONTROL_BRIDGE", QFile::encodeName(launchPath));
    ApplicationLauncher launcher(launchPath);
    QSignalSpy successSpy(&launcher, &ApplicationLauncher::launchSucceeded);
    QSignalSpy failSpy(&launcher, &ApplicationLauncher::launchFailed);

    launcher.launchDesktop(QString(), QString(), QString());
    QCOMPARE(failSpy.count(), 1);

    launcher.launchDesktop(QStringLiteral("firefox"), QStringLiteral("firefox.desktop"), QString());
    QTRY_VERIFY(successSpy.count() >= 1);

    QString outputFile = launchPath + QStringLiteral(".output");
    QFile output(outputFile);
    QVERIFY(output.open(QIODevice::ReadOnly));
    QString written = QString::fromUtf8(output.readAll()).trimmed();
    QCOMPARE(written, QStringLiteral("--desktop firefox.desktop"));
    QCOMPARE(successSpy.last().at(0).toString(), QStringLiteral("firefox.desktop"));

    successSpy.clear();
    failSpy.clear();
    output.remove();

    launcher.launchDesktop(QString(), QString(), QStringLiteral("myapp --option"));
    QTRY_VERIFY(successSpy.count() >= 1);

    QFile output2(outputFile);
    QVERIFY(output2.open(QIODevice::ReadOnly));
    QString written2 = QString::fromUtf8(output2.readAll()).trimmed();
    QVERIFY(written2.startsWith(QStringLiteral("--argv-json")));
    QVERIFY(written2.contains(QStringLiteral("myapp")));
    QVERIFY(written2.contains(QStringLiteral("--option")));
}

void TestSpotlightBackend::testSpotlightApplicationLauncherAdapter()
{
    RecordingApplicationLauncher launcher;
    SpotlightApplicationLauncherAdapter adapter(launcher);
    QSignalSpy failureSpy(&adapter, &SpotlightLauncher::launchFailed);
    QSignalSpy timeoutSpy(&adapter, &SpotlightLauncher::launchTimedOut);
    const SpotlightLaunchRequest request{
        QStringLiteral("mapped-id"),
        QStringLiteral("mapped.desktop"),
        QStringLiteral("mapped-exec --flag"),
        QStringLiteral("Mapped App"),
        QStringLiteral("mapped-icon"),
        QStringLiteral("/mapped/mapped.desktop"),
    };

    adapter.launch(request);

    QCOMPARE(launcher.launchCalls, 1);
    QCOMPARE(launcher.lastRequest.desktopId, QStringLiteral("mapped-id"));
    QCOMPARE(launcher.lastRequest.desktopFileName, QStringLiteral("mapped.desktop"));
    QCOMPARE(launcher.lastRequest.exec, QStringLiteral("mapped-exec --flag"));
    QCOMPARE(launcher.lastRequest.appName, QStringLiteral("Mapped App"));
    QCOMPARE(launcher.lastRequest.iconName, QStringLiteral("mapped-icon"));
    QCOMPARE(launcher.lastRequest.desktopFilePath, QStringLiteral("/mapped/mapped.desktop"));

    emit launcher.launchFailed(QStringLiteral("mapped-id"), QStringLiteral("mapped failure"));
    emit launcher.launchTimedOut(QStringLiteral("mapped-id"));
    QCOMPARE(failureSpy.count(), 1);
    QCOMPARE(failureSpy.takeFirst().at(0).toString(), QStringLiteral("mapped-id"));
    QCOMPARE(timeoutSpy.count(), 1);
    QCOMPARE(timeoutSpy.takeFirst().at(0).toString(), QStringLiteral("mapped-id"));
}

void TestSpotlightBackend::testSpotlightDesktopCatalogAdapter()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const QString applications = home.path() + QStringLiteral("/.local/share/applications");
    QVERIFY(QDir().mkpath(applications));
    QFile entry(applications + QStringLiteral("/adapter-entry.desktop"));
    QVERIFY(entry.open(QIODevice::WriteOnly | QIODevice::Text));
    const QByteArray desktopFile("[Desktop Entry]\nType=Application\nName=Adapter Entry\n"
                                 "Icon=adapter-icon\nExec=adapter-command\n");
    QCOMPARE(entry.write(desktopFile), static_cast<qint64>(desktopFile.size()));
    entry.close();

    DesktopEntryCatalog catalog;
    catalog.initialize(home.path());
    SpotlightDesktopCatalogAdapter adapter(catalog);
    QSignalSpy updateSpy(&adapter, &SpotlightCatalogSource::updated);

    QCOMPARE(adapter.snapshotJson(), catalog.snapshotJson());
    QVERIFY(!adapter.snapshotJson().isEmpty());
    QCOMPARE(adapter.watchedDirectories(), catalog.watchedDirectories());
    emit catalog.indexUpdated();
    QCOMPARE(updateSpy.count(), 1);
}

// ============================================================
// Icon theme helper functions
// ============================================================

static QString createFakeTheme(const QString &baseDir, const QString &themeName,
                               const QStringList &inherits = {}) {
    QString themeDir = baseDir + QStringLiteral("/icons/") + themeName;
    QDir().mkpath(themeDir);
    QFile index(themeDir + QStringLiteral("/index.theme"));
    if (index.open(QIODevice::WriteOnly)) {
        QTextStream out(&index);
        out << "[Icon Theme]\n";
        out << "Name=" << themeName << "\n";
        if (!inherits.isEmpty())
            out << "Inherits=" << inherits.join(QStringLiteral(",")) << "\n";
        out << "Directories=scalable/apps\n\n";
        out << "[scalable/apps]\nSize=48\nMinSize=1\nMaxSize=256\n"
                "Context=Applications\nType=Scalable\n";
        index.close();
    }
    return themeDir;
}

static void createFakeIcon(const QString &path) {
    QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        QTextStream out(&f);
        out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            << "<svg xmlns=\"http://www.w3.org/2000/svg\" "
            << "width=\"48\" height=\"48\" viewBox=\"0 0 48 48\">\n"
            << "<rect width=\"48\" height=\"48\" fill=\"red\"/>\n"
            << "</svg>\n";
        f.close();
    }
}

// ============================================================
// Icon theme tests (inside TestSpotlightBackend)
// ============================================================

void TestSpotlightBackend::testIconThemePriority_astreaEnv() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeA"));
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeB"));

    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());
    qputenv("ASTREA_ICON_THEME", "ThemeA");
    qunsetenv("QS_ICON_THEME");

    QString theme = AstreaIconTheme::resolve();
    QCOMPARE(theme, QStringLiteral("ThemeA"));
    QCOMPARE(AstreaIconTheme::themeSource(), QStringLiteral("ASTREA_ICON_THEME"));

    qunsetenv("ASTREA_ICON_THEME");
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

void TestSpotlightBackend::testIconThemePriority_qsEnv() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeB"));

    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());
    qputenv("QS_ICON_THEME", "ThemeB");

    QString theme = AstreaIconTheme::resolve();
    QCOMPARE(theme, QStringLiteral("ThemeB"));
    QCOMPARE(AstreaIconTheme::themeSource(), QStringLiteral("QS_ICON_THEME"));

    qunsetenv("QS_ICON_THEME");
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

void TestSpotlightBackend::testIconThemePriority_qt6ct() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeA"));

    QString configDir = tempDir.path() + QStringLiteral("/qt6ct");
    QDir().mkpath(configDir);
    QFile cfg(configDir + QStringLiteral("/qt6ct.conf"));
    QVERIFY(cfg.open(QIODevice::WriteOnly));
    QTextStream out(&cfg);
    out << "[Appearance]\nicon_theme=ThemeA\n";
    cfg.close();

    QByteArray oldConfigHome = qgetenv("XDG_CONFIG_HOME");
    qputenv("XDG_CONFIG_HOME", tempDir.path().toUtf8());

    // Temporarily override HOME so the AstreaIconTheme uses the right config path
    // Actually themeExists checks XDG_DATA_HOME/icons, so set that too
    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());

    QString theme = AstreaIconTheme::resolve();
    QCOMPARE(theme, QStringLiteral("ThemeA"));
    QCOMPARE(AstreaIconTheme::themeSource(), QStringLiteral("qt6ct"));

    if (oldConfigHome.isEmpty()) qunsetenv("XDG_CONFIG_HOME");
    else qputenv("XDG_CONFIG_HOME", oldConfigHome);
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

void TestSpotlightBackend::testIconThemePriority_astreaOverridesQs() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeA"));
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeB"));

    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());
    qputenv("ASTREA_ICON_THEME", "ThemeA");
    qputenv("QS_ICON_THEME", "ThemeB");

    // ASTREA_ICON_THEME should win over QS_ICON_THEME
    QString theme = AstreaIconTheme::resolve();
    QCOMPARE(theme, QStringLiteral("ThemeA"));

    qunsetenv("ASTREA_ICON_THEME");
    qunsetenv("QS_ICON_THEME");
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

void TestSpotlightBackend::testIconThemeFallback_hicolor() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("hicolor"));

    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());
    QIcon::setThemeName(QStringLiteral("NonExistentTheme"));

    QString theme = AstreaIconTheme::resolve();
    QCOMPARE(theme, QStringLiteral("hicolor"));
    QCOMPARE(AstreaIconTheme::themeSource(), QStringLiteral("fallback"));

    QIcon::setThemeName(QStringLiteral("hicolor"));
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

void TestSpotlightBackend::testIconThemeFallback_compatibility() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("WhiteSur-dark"));
    createFakeTheme(tempDir.path(), QStringLiteral("hicolor"));

    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());
    QIcon::setThemeName(QStringLiteral("NonExistentTheme"));

    QString theme = AstreaIconTheme::resolve();
    QCOMPARE(theme, QStringLiteral("WhiteSur-dark"));
    QCOMPARE(AstreaIconTheme::themeSource(), QStringLiteral("compatibility"));

    QIcon::setThemeName(QStringLiteral("hicolor"));
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

void TestSpotlightBackend::testIconThemeWhitespaceIgnored() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("WhiteSur-dark"));

    // Override both XDG_DATA_HOME and XDG_DATA_DIRS so only our temp dir is searched
    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    QByteArray oldDataDirs = qgetenv("XDG_DATA_DIRS");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());
    qputenv("XDG_DATA_DIRS", tempDir.path().toUtf8());

    // Make sure platform theme doesn't exist anywhere accessible
    QIcon::setThemeName(QStringLiteral("NonExistentPlatformTheme"));

    qputenv("ASTREA_ICON_THEME", "");
    qputenv("QS_ICON_THEME", "  ");

    QString theme = AstreaIconTheme::resolve();
    QCOMPARE(theme, QStringLiteral("WhiteSur-dark"));

    qunsetenv("ASTREA_ICON_THEME");
    qunsetenv("QS_ICON_THEME");
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
    if (oldDataDirs.isEmpty()) qunsetenv("XDG_DATA_DIRS");
    else qputenv("XDG_DATA_DIRS", oldDataDirs);
    QIcon::setThemeName(QStringLiteral("hicolor"));
}

void TestSpotlightBackend::testIconThemeProviderSwitch() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeA"));
    createFakeTheme(tempDir.path(), QStringLiteral("ThemeB"));
    createFakeTheme(tempDir.path(), QStringLiteral("hicolor"));
    createFakeIcon(tempDir.path() + QStringLiteral("/icons/ThemeA/scalable/apps/app.svg"));
    createFakeIcon(tempDir.path() + QStringLiteral("/icons/ThemeB/scalable/apps/app.svg"));
    createFakeIcon(tempDir.path() + QStringLiteral("/icons/hicolor/scalable/apps/app.svg"));

    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());

    QIcon::setThemeName(QStringLiteral("ThemeA"));
    AstreaIconProvider provider;
    QSize size;
    const int initialRevision = provider.themeRevision();

    QPixmap pmA = provider.requestPixmap(QStringLiteral("app"), &size, QSize(48, 48));
    QVERIFY(!pmA.isNull());

    QIcon::setThemeName(QStringLiteral("ThemeB"));
    provider.clearCache();
    QCOMPARE(provider.themeRevision(), initialRevision + 1);

    QPixmap pmB = provider.requestPixmap(QStringLiteral("app"), &size, QSize(48, 48));
    QVERIFY(!pmB.isNull());

    QIcon::setThemeName(QStringLiteral("hicolor"));
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

void TestSpotlightBackend::testIconThemeInheritance() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    createFakeTheme(tempDir.path(), QStringLiteral("ParentTheme"));
    createFakeTheme(tempDir.path(), QStringLiteral("ChildTheme"),
                    {QStringLiteral("ParentTheme")});
    createFakeTheme(tempDir.path(), QStringLiteral("hicolor"));
    createFakeIcon(tempDir.path() + QStringLiteral("/icons/ParentTheme/scalable/apps/parent-app.svg"));

    QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());

    QIcon::setThemeName(QStringLiteral("ChildTheme"));
    AstreaIconProvider provider;
    QSize size;

    QPixmap pm = provider.requestPixmap(QStringLiteral("parent-app"), &size, QSize(48, 48));
    QVERIFY(!pm.isNull());

    QIcon::setThemeName(QStringLiteral("hicolor"));
    if (oldDataHome.isEmpty()) qunsetenv("XDG_DATA_HOME");
    else qputenv("XDG_DATA_HOME", oldDataHome);
}

// ============================================================
// Config sync tests — verify initial state propagation
// ============================================================

void TestSpotlightBackend::testConfigSync_weatherDisabled() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString configPath = tempDir.path() + QStringLiteral("/spotlight.json");
    QString componentsPath = tempDir.path() + QStringLiteral("/components.json");

    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": false}");
        f.close();
    }
    {
        QFile f(componentsPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{}");
        f.close();
    }

    SpotlightConfigWatcher watcher(configPath, componentsPath);
    QVERIFY(!watcher.weatherEnabled());

    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    QVERIFY(controller.weatherEnabled()); // default is true

    // Simulate the fix: apply initial watcher state after signal wiring
    controller.applyConfig(watcher.spotlightConfig());

    QVERIFY(!controller.weatherEnabled());
}

void TestSpotlightBackend::testConfigSync_weatherEnabled() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString configPath = tempDir.path() + QStringLiteral("/spotlight.json");
    QString componentsPath = tempDir.path() + QStringLiteral("/components.json");

    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": true}");
        f.close();
    }
    {
        QFile f(componentsPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{}");
        f.close();
    }

    SpotlightConfigWatcher watcher(configPath, componentsPath);
    QVERIFY(watcher.weatherEnabled());

    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    QVERIFY(controller.weatherEnabled());

    controller.applyConfig(watcher.spotlightConfig());

    QVERIFY(controller.weatherEnabled());
}

void TestSpotlightBackend::testConfigSync_componentDisabled() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString configPath = tempDir.path() + QStringLiteral("/spotlight.json");
    QString componentsPath = tempDir.path() + QStringLiteral("/components.json");

    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{}");
        f.close();
    }
    {
        QFile f(componentsPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"spotlight\": false}");
        f.close();
    }

    SpotlightConfigWatcher watcher(configPath, componentsPath);
    QVERIFY(!watcher.componentEnabled());

    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);

    // The fix: sync component enabled state
    controller.setComponentEnabled(watcher.componentEnabled());

    // Should remain closed (was never open)
    QVERIFY(!controller.isOpen());
}

void TestSpotlightBackend::testDisabledComponentRejectsPresentation() {
    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);
    controller.setWeatherEnabled(false);
    controller.setComponentEnabled(false);

    QVERIFY(!controller.componentEnabled());
    controller.show();
    QVERIFY(!controller.isOpen());
    controller.toggle();
    QVERIFY(!controller.isOpen());
    controller.setQuery(QStringLiteral("settings"));
    QVERIFY(!controller.isOpen());

    controller.setComponentEnabled(true);
    QVERIFY(controller.componentEnabled());
    controller.show();
    QVERIFY(controller.isOpen());
}

void TestSpotlightBackend::testConfigSync_liveUpdate() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString configPath = tempDir.path() + QStringLiteral("/spotlight.json");
    QString componentsPath = tempDir.path() + QStringLiteral("/components.json");

    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": true}");
        f.close();
    }
    {
        QFile f(componentsPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{}");
        f.close();
    }

    SpotlightConfigWatcher watcher(configPath, componentsPath);
    QVERIFY(watcher.weatherEnabled());

    FakeSpotlightBackend backend;
    FakeSpotlightLauncher launcher;
    SpotlightController controller(testControllerPaths(), backend, launcher, m_weatherProvider);

    controller.applyConfig(watcher.spotlightConfig());
    QVERIFY(controller.weatherEnabled());

    // Live update: change config file and refresh
    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": false}");
        f.close();
    }

    watcher.refresh();
    QVERIFY(!watcher.weatherEnabled());

    controller.applyConfig(watcher.spotlightConfig());
    QVERIFY(!controller.weatherEnabled());
}

void TestSpotlightBackend::testConfigSync_atomicReplacement() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString configPath = tempDir.path() + QStringLiteral("/spotlight.json");
    QString componentsPath = tempDir.path() + QStringLiteral("/components.json");

    {
        QFile f(configPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": true}");
        f.close();
    }
    {
        QFile f(componentsPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{}");
        f.close();
    }

    SpotlightConfigWatcher watcher(configPath, componentsPath);
    QVERIFY(watcher.weatherEnabled());

    // Atomic replace: write new file, rename over original
    QString tmpPath = tempDir.path() + QStringLiteral("/spotlight.json.new");
    {
        QFile f(tmpPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"weather\": false}");
        f.close();
    }

    QFile::remove(configPath);
    QVERIFY(QFile::rename(tmpPath, configPath));

    // The watcher must detect the new file
    watcher.refresh();
    QVERIFY(!watcher.weatherEnabled());
}

// ============================================================
// Resolve-icon JSON validity tests
// ============================================================

void TestSpotlightBackend::testResolveIconJson_validJson() {
    auto buildAndValidate = [](const QString &iconName) {
        AstreaIconProvider provider;
        QSize size;
        QPixmap pm = provider.requestPixmap(iconName, &size, QSize(48, 48));
        QJsonObject result;
        result.insert(QStringLiteral("iconName"), iconName);
        result.insert(QStringLiteral("selectedTheme"), QIcon::themeName());
        result.insert(QStringLiteral("fallbackTheme"), QIcon::fallbackThemeName());
        result.insert(QStringLiteral("resolved"), !pm.isNull());
        result.insert(QStringLiteral("requestedSize"), QStringLiteral("48x48"));
        if (!pm.isNull()) {
            result.insert(QStringLiteral("size"),
                          QStringLiteral("%1x%2").arg(size.width()).arg(size.height()));
        }
        QByteArray json = QJsonDocument(result).toJson(QJsonDocument::Indented);
        QJsonParseError err;
        QJsonDocument parsed = QJsonDocument::fromJson(json, &err);
        QVERIFY2(err.error == QJsonParseError::NoError,
                 qPrintable(QStringLiteral("JSON parse error for iconName '%1': %2")
                                .arg(iconName, err.errorString())));
        QVERIFY(parsed.isObject());
        QCOMPARE(parsed.object().value(QStringLiteral("iconName")).toString(), iconName);
    };

    buildAndValidate(QStringLiteral("firefox"));
    buildAndValidate(QStringLiteral("org.example.App"));
    buildAndValidate(QStringLiteral("name with spaces"));
    buildAndValidate(QStringLiteral("quotes: \"app\""));
    buildAndValidate(QStringLiteral("backslash: app\\name"));
    buildAndValidate(QStringLiteral("unicode: Configuração"));
    buildAndValidate(QString());
}

QTEST_MAIN(TestSpotlightBackend)
#include "SpotlightBackendTest.moc"
