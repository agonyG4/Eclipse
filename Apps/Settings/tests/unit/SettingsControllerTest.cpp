#include "core/SettingsController.hpp"
#include "core/navigation/SettingsNavigationModel.hpp"
#include "system/audio/AudioBackend.hpp"
#include "system/audio/AudioService.hpp"
#include "system/bluetooth/BluetoothBackend.hpp"
#include "system/bluetooth/BluetoothService.hpp"
#include "system/network/NetworkBackend.hpp"
#include "system/network/NetworkService.hpp"

#include <QFile>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QtTest>

namespace {

class ControllerBluetoothBackend final : public Astrea::System::BluetoothBackend {
public:
    bool start(const Callbacks &, QString *) override
    {
        ++startCount;
        return true;
    }
    void stop() override {}
    bool setPowered(bool) override { return true; }
    bool requestScan(const QString &) override { return true; }
    void releaseScan(const QString &) override {}
    bool connectDevice(const QString &) override { return true; }
    bool disconnectDevice(const QString &) override { return true; }
    bool pairDevice(const QString &) override { return true; }
    bool cancelPairing() override { return true; }
    bool setDeviceTrusted(const QString &, bool) override { return true; }
    bool forgetDevice(const QString &) override { return true; }
    bool submitAgentText(quint64, const QString &) override { return true; }
    bool confirmAgentRequest(quint64, bool) override { return true; }
    bool rejectAgentRequest(quint64) override { return true; }

    int startCount = 0;
};

class ControllerAudioBackend final : public Astrea::System::AudioBackend {
public:
    bool start(const Callbacks &, QString *) override
    {
        ++startCount;
        return true;
    }
    void stop() override {}
    bool setDefaultOutput(quint32) override { return true; }
    bool setVolume(quint32, double) override { return true; }
    bool setMute(quint32, bool) override { return true; }

    int startCount = 0;
};

class ControllerNetworkBackend final : public Astrea::System::NetworkBackend {
public:
    bool start(const Callbacks &, QString *) override
    {
        ++startCount;
        return true;
    }
    void stop() override {}
    bool setWifiEnabled(bool, quint64) override { return true; }
    bool requestWifiScan() override { return true; }
    bool applyDns(Astrea::System::NetworkDnsMode, const QStringList &, quint64,
                  QString *) override { return true; }

    int startCount = 0;
};

} // namespace

class SettingsControllerTest final : public QObject {
    Q_OBJECT

private slots:
    void startsWithPreferredCompositorDestination();
    void navigatesToBluetoothPage();
    void navigatesToAudioPage();
    void navigatesToDisplayPage();
    void navigatesToInternetPage();
    void navigatesToCustomizationHub();
    void navigatesToScreenshotSettings();
    void navigatesToVisualMigrationDestinations();
    void nestedDestinationsKeepSidebarAncestorSelected();
    void directNestedNavigationDerivesSidebarAncestor();
    void backAndForwardTraverseSessionHistory();
    void divergentNavigationClearsForwardHistory();
    void currentDestinationDoesNotDuplicateHistory();
    void invalidNavigationPreservesRouteAndHistory();
    void historyRemainsBounded();
    void usesInjectedProfileForIsSudo();
    void ownsBluetoothServiceWithoutStartingIt();
    void preservesInjectedBluetoothServiceWithoutStartingIt();
    void ownsAudioServiceWithoutStartingIt();
    void preservesInjectedAudioServiceWithoutStartingIt();
    void ownsNetworkServiceWithoutStartingIt();
    void preservesInjectedNetworkServiceWithoutStartingIt();
    void exposesRustBackedVisualEffectsController();
    void ownsRustBackedDisplayController();
    void tintsMonochromeSvgWithoutOffscreenOverlay();
};

void SettingsControllerTest::startsWithPreferredCompositorDestination()
{
    SettingsController controller;

    QCOMPARE(controller.currentDestinationId(), QStringLiteral("compositor"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("compositor"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/system/Compositor.qml")));
    QVERIFY(!controller.canGoBack());
    QVERIFY(!controller.canGoForward());
}

void SettingsControllerTest::navigatesToBluetoothPage()
{
    SettingsController controller;

    QVERIFY(controller.navigateTo(QStringLiteral("bluetooth")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("bluetooth"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("bluetooth"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/system/Bluetooth.qml")));
}

void SettingsControllerTest::navigatesToAudioPage()
{
    SettingsController controller;

    QVERIFY(controller.navigateTo(QStringLiteral("audio")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("audio"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("audio"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/system/Audio.qml")));
}

void SettingsControllerTest::navigatesToDisplayPage()
{
    SettingsController controller;

    QVERIFY(controller.navigateTo(QStringLiteral("display")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("display"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/system/Display.qml")));
}

void SettingsControllerTest::navigatesToInternetPage()
{
    SettingsController controller;

    QVERIFY(controller.navigateTo(QStringLiteral("internet")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("internet"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("internet"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/system/Internet.qml")));
}

void SettingsControllerTest::navigatesToCustomizationHub()
{
    SettingsController controller;
    QSignalSpy navigationSpy(&controller, &SettingsController::navigationChanged);

    QVERIFY(controller.navigateTo(QStringLiteral("customization")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("customization"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/navigation/Hub.qml")));
    QCOMPARE(controller.currentDestination().value(QStringLiteral("kind")).toString(), QStringLiteral("hub"));
    QCOMPARE(controller.currentDestinationChildren().size(), 9);
    QVERIFY(controller.navigateTo(QStringLiteral("animations")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("animations"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QCOMPARE(navigationSpy.count(), 2);
    QVERIFY(controller.canGoBack());
    QVERIFY(!controller.canGoForward());
}

void SettingsControllerTest::navigatesToScreenshotSettings()
{
    SettingsController controller;
    QVERIFY(controller.navigateTo(QStringLiteral("screenshots")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("screenshots"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Screenshots.qml")));
}

void SettingsControllerTest::navigatesToVisualMigrationDestinations()
{
    SettingsController controller;
    const struct RouteExpectation {
        const char *id;
        const char *parent;
        const char *source;
    } routes[] = {
        {"performance-settings", "performance", "system/Performance.qml"},
        {"proton", "performance", "gaming/Proton.qml"},
        {"compatibility", "more-settings", "gaming/Compatibility.qml"},
        {"language", "more-settings", "system/Language.qml"},
        {"apps", "more-settings", "apps/Applications.qml"},
        {"island", "customization", "appearance/Island.qml"},
        {"user-profile", "more-settings", "personalization/UserProfile.qml"},
        {"spotlight", "more-settings", "system/Spotlight.qml"},
    };
    for (const auto &route : routes) {
        QVERIFY(controller.navigateTo(QString::fromLatin1(route.id)));
        QCOMPARE(controller.currentDestinationId(), QString::fromLatin1(route.id));
        QCOMPARE(controller.selectedSidebarId(), QString::fromLatin1(route.parent));
        QVERIFY(controller.selectedPageSource().toString().endsWith(QString::fromLatin1(route.source)));
    }
}

void SettingsControllerTest::nestedDestinationsKeepSidebarAncestorSelected()
{
    SettingsController controller;

    QVERIFY(controller.navigateTo(QStringLiteral("customization")));
    QVERIFY(controller.navigateTo(QStringLiteral("dock")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("dock"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QCOMPARE(controller.selectedPageSource(),
             QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Dock.qml")));

    QVERIFY(controller.navigateTo(QStringLiteral("wallpaper")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("wallpaper"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));

    QVERIFY(controller.navigateTo(QStringLiteral("visual-effects")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("visual-effects"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QVERIFY(controller.navigateTo(QStringLiteral("icons")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("icons"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QVERIFY(!controller.navigateTo(QStringLiteral("themes")));
    controller.goBack();
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("visual-effects"));
    controller.goForward();
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("icons"));
}

void SettingsControllerTest::directNestedNavigationDerivesSidebarAncestor()
{
    SettingsController controller;

    QVERIFY(controller.navigateTo(QStringLiteral("dock")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("dock"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
}

void SettingsControllerTest::backAndForwardTraverseSessionHistory()
{
    SettingsController controller;
    QSignalSpy navigationSpy(&controller, &SettingsController::navigationChanged);

    QVERIFY(controller.navigateTo(QStringLiteral("customization")));
    QVERIFY(controller.navigateTo(QStringLiteral("dock")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("dock"));

    controller.goBack();
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("customization"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QVERIFY(controller.canGoForward());

    controller.goForward();
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("dock"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QVERIFY(!controller.canGoForward());
    QCOMPARE(navigationSpy.count(), 4);
}

void SettingsControllerTest::divergentNavigationClearsForwardHistory()
{
    SettingsController controller;

    QVERIFY(controller.navigateTo(QStringLiteral("customization")));
    QVERIFY(controller.navigateTo(QStringLiteral("dock")));
    controller.goBack();
    QVERIFY(controller.canGoForward());

    QVERIFY(controller.navigateTo(QStringLiteral("wallpaper")));
    QVERIFY(!controller.canGoForward());
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("wallpaper"));
    controller.goForward();
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("wallpaper"));
}

void SettingsControllerTest::currentDestinationDoesNotDuplicateHistory()
{
    SettingsController controller;
    QSignalSpy navigationSpy(&controller, &SettingsController::navigationChanged);
    QSignalSpy historySpy(&controller, &SettingsController::historyChanged);

    QVERIFY(controller.navigateTo(QStringLiteral("customization")));
    QCOMPARE(navigationSpy.count(), 1);
    QCOMPARE(historySpy.count(), 1);

    QVERIFY(controller.navigateTo(QStringLiteral("customization")));
    QCOMPARE(navigationSpy.count(), 1);
    QCOMPARE(historySpy.count(), 1);

    controller.goBack();
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("compositor"));
    QVERIFY(!controller.canGoBack());
    QVERIFY(controller.canGoForward());
}

void SettingsControllerTest::invalidNavigationPreservesRouteAndHistory()
{
    SettingsController controller;
    QSignalSpy navigationSpy(&controller, &SettingsController::navigationChanged);

    QVERIFY(controller.navigateTo(QStringLiteral("customization")));
    QVERIFY(controller.navigateTo(QStringLiteral("dock")));
    const qsizetype signalCount = navigationSpy.count();

    QVERIFY(!controller.navigateTo(QStringLiteral("missing")));
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("dock"));
    QCOMPARE(controller.selectedSidebarId(), QStringLiteral("customization"));
    QCOMPARE(navigationSpy.count(), signalCount);
    QVERIFY(!controller.canGoForward());
}

void SettingsControllerTest::historyRemainsBounded()
{
    SettingsController controller;

    for (int i = 0; i < 80; ++i)
        QVERIFY(controller.navigateTo(i % 2 == 0 ? QStringLiteral("customization") : QStringLiteral("dock")));

    int backSteps = 0;
    while (controller.canGoBack()) {
        controller.goBack();
        ++backSteps;
    }
    QCOMPARE(backSteps, 63);
    QCOMPARE(controller.currentDestinationId(), QStringLiteral("customization"));
    QVERIFY(!controller.canGoBack());
}

void SettingsControllerTest::usesInjectedProfileForIsSudo()
{
    SettingsUserProfile profile;
    profile.userName = QStringLiteral("test-user");
    profile.administrator = true;
    SettingsController controller{profile};

    QVERIFY(controller.isSudo());
    QVERIFY(controller.property("isSudo").toBool());
}

void SettingsControllerTest::ownsBluetoothServiceWithoutStartingIt()
{
    SettingsController controller;

    QVERIFY(controller.bluetooth() != nullptr);
    QCOMPARE(controller.bluetooth()->state(), Astrea::System::SystemServiceState::Stopped);
    QCOMPARE(controller.property("bluetooth").value<Astrea::System::BluetoothService *>(),
             controller.bluetooth());
}

void SettingsControllerTest::preservesInjectedBluetoothServiceWithoutStartingIt()
{
    auto backend = std::make_unique<ControllerBluetoothBackend>();
    ControllerBluetoothBackend *backendPointer = backend.get();
    auto service = std::make_unique<Astrea::System::BluetoothService>(std::move(backend));
    Astrea::System::BluetoothService *servicePointer = service.get();
    auto navigationModel = std::make_unique<SettingsNavigationModel>();

    SettingsController controller(std::move(navigationModel), {}, {}, std::move(service));

    QCOMPARE(controller.bluetooth(), servicePointer);
    QCOMPARE(backendPointer->startCount, 0);
    QCOMPARE(controller.bluetooth()->state(), Astrea::System::SystemServiceState::Stopped);
}

void SettingsControllerTest::ownsAudioServiceWithoutStartingIt()
{
    SettingsController controller;

    QVERIFY(controller.audio() != nullptr);
    QCOMPARE(controller.audio()->state(), Astrea::System::SystemServiceState::Stopped);
    QCOMPARE(controller.property("audio").value<Astrea::System::AudioService *>(),
             controller.audio());
}

void SettingsControllerTest::preservesInjectedAudioServiceWithoutStartingIt()
{
    auto backend = std::make_unique<ControllerAudioBackend>();
    ControllerAudioBackend *backendPointer = backend.get();
    auto service = std::make_unique<Astrea::System::AudioService>(std::move(backend));
    Astrea::System::AudioService *servicePointer = service.get();
    auto navigationModel = std::make_unique<SettingsNavigationModel>();

    SettingsController controller(std::move(navigationModel), {}, {}, {}, std::move(service));

    QCOMPARE(controller.audio(), servicePointer);
    QCOMPARE(backendPointer->startCount, 0);
    QCOMPARE(controller.audio()->state(), Astrea::System::SystemServiceState::Stopped);
}

void SettingsControllerTest::ownsNetworkServiceWithoutStartingIt()
{
    SettingsController controller;

    QVERIFY(controller.network() != nullptr);
    QCOMPARE(controller.network()->state(), Astrea::System::SystemServiceState::Stopped);
    QCOMPARE(controller.property("network").value<Astrea::System::NetworkService *>(),
             controller.network());
}

void SettingsControllerTest::preservesInjectedNetworkServiceWithoutStartingIt()
{
    auto backend = std::make_unique<ControllerNetworkBackend>();
    ControllerNetworkBackend *backendPointer = backend.get();
    auto service = std::make_unique<Astrea::System::NetworkService>(std::move(backend));
    Astrea::System::NetworkService *servicePointer = service.get();

    SettingsController controller(std::make_unique<SettingsNavigationModel>(), {}, {}, {}, {},
                                   std::move(service));

    QCOMPARE(controller.network(), servicePointer);
    QCOMPARE(controller.property("network").value<Astrea::System::NetworkService *>(),
             servicePointer);
    QCOMPARE(backendPointer->startCount, 0);
    QCOMPARE(controller.network()->state(), Astrea::System::SystemServiceState::Stopped);
}

void SettingsControllerTest::exposesRustBackedVisualEffectsController()
{
    SettingsController controller;

    QVERIFY(controller.visualEffects() != nullptr);
    QCOMPARE(controller.property("visualEffects")
                 .value<SettingsVisualEffectsController *>(),
             controller.visualEffects());
    QCOMPARE(QString::fromLatin1(controller.visualEffects()->metaObject()->className()),
             QStringLiteral("SettingsVisualEffectsController"));
}

void SettingsControllerTest::ownsRustBackedDisplayController()
{
    SettingsController controller;

    QVERIFY(controller.display() != nullptr);
    QCOMPARE(controller.property("display").value<SettingsDisplayController *>(),
             controller.display());
    QCOMPARE(QString::fromLatin1(controller.display()->metaObject()->className()),
             QStringLiteral("SettingsDisplayController"));
    QCOMPARE(controller.display()->property("available").toBool(), false);
    QCOMPARE(controller.display()->property("busy").toBool(), false);
    QCOMPARE(controller.display()->property("outputs").toList().size(), 0);
}

void SettingsControllerTest::tintsMonochromeSvgWithoutOffscreenOverlay()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString fileName = temporary.filePath(QStringLiteral("test-symbol.svg"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QByteArray original =
        "<svg xmlns='http://www.w3.org/2000/svg' width='1em' height='1em' "
        "viewBox=\"0 0 24 24\">"
        "<path fill='black' d='M2 2h20v20H2z'/>"
        "<path stroke=\"#000000\" d='M4 4h16'/>"
        "<path fill='none' d='M7 7h10'/>"
        "</svg>";
    QCOMPARE(file.write(original), original.size());
    file.close();

    SettingsController controller;
    const QUrl source = QUrl::fromLocalFile(fileName);
    const QUrl tinted = controller.tintedSymbolSource(source, QStringLiteral("#42aaff"));
    QVERIFY(tinted.toString().startsWith(QStringLiteral("data:image/svg+xml;base64,")));
    const QByteArray svg = QByteArray::fromBase64(
        tinted.toString().section(QLatin1Char(','), 1).toLatin1());
    QVERIFY(svg.contains("fill='#42aaff'"));
    QVERIFY(svg.contains("stroke=\"#42aaff\""));
    QVERIFY(svg.contains("fill='none'"));
    QVERIFY(!svg.contains("fill='black'"));
    QVERIFY(svg.contains("viewBox=\""));
    QVERIFY(svg.contains("width='") && !svg.contains("width='1em'"));
    QVERIFY(svg.contains("height='") && !svg.contains("height='1em'"));
    QCOMPARE(controller.tintedSymbolSource(source, QStringLiteral("#42aaff")), tinted);
    QVERIFY(controller.tintedSymbolSource(source, QStringLiteral("#ff0000")) != tinted);
    QVERIFY(controller.tintedSymbolSource(source, QStringLiteral("not-a-color")).isEmpty());

    // The original Apple/custom SVG remains byte-for-byte untouched.
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original);
    file.close();

    // Multicolor/raster overrides remain on the original image path.
    const QString otherName = temporary.filePath(QStringLiteral("override.png"));
    QFile raster(otherName);
    QVERIFY(raster.open(QIODevice::WriteOnly));
    QVERIFY(raster.write("raw-raster") > 0);
    raster.close();
    const QUrl rasterUrl = QUrl::fromLocalFile(otherName);
    QCOMPARE(controller.tintedSymbolSource(rasterUrl, QStringLiteral("#ffffff")), rasterUrl);
}

QTEST_MAIN(SettingsControllerTest)
#include "SettingsControllerTest.moc"
