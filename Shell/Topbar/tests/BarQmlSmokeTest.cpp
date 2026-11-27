#include "services/BarClockService.hpp"
#include "core/BarController.hpp"
#include "core/BarLayoutMetrics.hpp"
#include "core/BarPopupController.hpp"
#include "core/WorkspaceModel.hpp"
#include "theme/ThemeController.hpp"
#include "statusnotifier/StatusNotifierService.hpp"
#include "statusnotifier/StatusNotifierIconProvider.hpp"
#include "statusnotifier/StatusNotifierIconStore.hpp"
#include "statusnotifier/StatusNotifierTypes.hpp"
#include "platform/wayland/effects/AstreaBackdropRegion.hpp"
#include "shared/system/SystemServiceState.hpp"
#include "shared/system/ui/TopbarPreferences.hpp"

#include <QAbstractListModel>
#include <QGuiApplication>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QScopeGuard>
#include <QColor>
#include <QFont>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QMetaEnum>
#include <QMetaProperty>
#include <QTest>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>

Q_IMPORT_QML_PLUGIN(Astrea_EffectsPlugin)

// An audio device list with the roles the popovers read.
class FakeAudioDeviceModel final : public QAbstractListModel {
    Q_OBJECT
public:
    struct Device { int nodeId; QString displayName; bool isDefault; };
    explicit FakeAudioDeviceModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : int(devices.size());
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= devices.size())
            return {};
        const Device &device = devices.at(index.row());
        switch (role) {
        case Qt::UserRole + 1: return device.nodeId;
        case Qt::UserRole + 2: return device.displayName;
        case Qt::UserRole + 3: return device.isDefault;
        default: return {};
        }
    }
    QHash<int, QByteArray> roleNames() const override
    {
        return {{Qt::UserRole + 1, "nodeId"}, {Qt::UserRole + 2, "displayName"},
                {Qt::UserRole + 3, "isDefault"}};
    }
    void setDevices(QList<Device> next)
    {
        beginResetModel();
        devices = std::move(next);
        endResetModel();
    }
    QList<Device> devices;
};

class FakeAudioService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(double volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
    Q_PROPERTY(bool defaultStateAvailable READ defaultStateAvailable NOTIFY defaultStateAvailableChanged)
    Q_PROPERTY(bool microphoneInUse MEMBER microphoneInUse NOTIFY microphoneInUseChanged)
    Q_PROPERTY(bool inputStateAvailable MEMBER inputStateAvailable NOTIFY inputStateAvailableChanged)
    Q_PROPERTY(bool inputMuted MEMBER inputMuted NOTIFY inputMutedChanged)
    Q_PROPERTY(double inputPeak MEMBER inputPeak NOTIFY inputPeakChanged)
    Q_PROPERTY(double inputVolume MEMBER inputVolume NOTIFY inputVolumeChanged)
    Q_PROPERTY(QObject *outputsModel READ outputsModel CONSTANT)
    Q_PROPERTY(QObject *inputsModel READ inputsModel CONSTANT)

public:
    explicit FakeAudioService(QObject *parent = nullptr) : QObject(parent) {}
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    bool defaultStateAvailable() const { return m_defaultStateAvailable; }
    bool available() const { return true; }
    Q_INVOKABLE void adjustVolume(double delta) {
        m_lastDelta = delta;
        m_volume += delta;
        emit volumeChanged();
    }
    Q_INVOKABLE void setMuted(bool muted) {
        m_muted = muted;
        emit mutedChanged();
    }
    void setVolumeForTest(double volume) {
        m_volume = volume;
        emit volumeChanged();
    }
    void setDefaultStateAvailableForTest(bool available) {
        if (m_defaultStateAvailable == available)
            return;
        m_defaultStateAvailable = available;
        emit defaultStateAvailableChanged();
    }
    double m_lastDelta = 0.0;
    bool microphoneInUse = false;
    bool inputStateAvailable = true;
    bool inputMuted = false;
    double inputPeak = 0;
    bool inputMeterActive = false;
    Q_INVOKABLE void setInputMuted(bool muted) { setProperty("inputMuted", muted); }
    Q_INVOKABLE void setInputMeterActive(QObject *, bool active) { inputMeterActive = active; }
    double inputVolume = 40;
    int defaultOutput = 0;
    int defaultInput = 0;
    FakeAudioDeviceModel outputs;
    FakeAudioDeviceModel inputs;
    QObject *outputsModel() { return &outputs; }
    QObject *inputsModel() { return &inputs; }
    Q_INVOKABLE bool setInputVolume(double percent) {
        setProperty("inputVolume", percent);
        return true;
    }
    Q_INVOKABLE bool setDefaultOutput(int nodeId) { defaultOutput = nodeId; return true; }
    Q_INVOKABLE bool setDefaultInput(int nodeId) { defaultInput = nodeId; return true; }

signals:
    void volumeChanged();
    void mutedChanged();
    void defaultStateAvailableChanged();
    void microphoneInUseChanged();
    void inputStateAvailableChanged();
    void inputMutedChanged();
    void inputPeakChanged();
    void inputVolumeChanged();

private:
    double m_volume = 50.0;
    bool m_muted = false;
    bool m_defaultStateAvailable = true;
};

class FakeNetworkService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY changed)
    Q_PROPERTY(int connectionType READ connectionType NOTIFY changed)
    Q_PROPERTY(QString connectionName READ connectionName NOTIFY changed)

public:
    explicit FakeNetworkService(QObject *parent = nullptr) : QObject(parent) {}
    bool available() const { return m_available; }
    bool connected() const { return m_connected; }
    bool wifiAvailable() const { return m_wifiAvailable; }
    int connectionType() const { return m_connectionType; }
    QString connectionName() const { return m_connectionName; }

    void setState(bool connected, bool wifiAvailable, int connectionType,
                  const QString &connectionName)
    {
        m_connected = connected;
        m_wifiAvailable = wifiAvailable;
        m_connectionType = connectionType;
        m_connectionName = connectionName;
        emit changed();
    }

    void setAvailable(bool available)
    {
        m_available = available;
        emit changed();
    }

signals:
    void changed();

private:
    bool m_available = true;
    bool m_connected = true;
    bool m_wifiAvailable = true;
    int m_connectionType = 1;
    QString m_connectionName = QStringLiteral("Office");
};

class FakeBluetoothDeviceModel final : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        ObjectPathRole,
        NameRole,
        PairedRole,
        ConnectedRole,
        RssiRole,
        BatteryPercentRole,
        DeviceKindRole,
    };

    struct Device {
        QString id;
        QString objectPath;
        QString name;
        bool paired = false;
        bool connected = false;
        int rssi = -1;
        int batteryPercent = -1;
        Astrea::System::BluetoothDeviceKind deviceKind =
            Astrea::System::BluetoothDeviceKind::Unknown;
    };

    explicit FakeBluetoothDeviceModel(QObject *parent = nullptr)
        : QAbstractListModel(parent)
    {
    }

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : m_devices.size();
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_devices.size())
            return {};
        const Device &device = m_devices.at(index.row());
        switch (role) {
        case IdRole: return device.id;
        case ObjectPathRole: return device.objectPath;
        case NameRole: return device.name;
        case PairedRole: return device.paired;
        case ConnectedRole: return device.connected;
        case RssiRole: return device.rssi;
        case BatteryPercentRole: return device.batteryPercent;
        case DeviceKindRole: return QVariant::fromValue(device.deviceKind);
        case Qt::DisplayRole: return device.name;
        default: return {};
        }
    }

    QHash<int, QByteArray> roleNames() const override
    {
        return {
            {IdRole, "id"},
            {ObjectPathRole, "objectPath"},
            {NameRole, "name"},
            {PairedRole, "paired"},
            {ConnectedRole, "connected"},
            {RssiRole, "rssi"},
            {BatteryPercentRole, "batteryPercent"},
            {DeviceKindRole, "deviceKind"},
        };
    }

    void replace(QVector<Device> devices)
    {
        beginResetModel();
        m_devices = std::move(devices);
        endResetModel();
    }

private:
    QVector<Device> m_devices;
};

class FakeBluetoothService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool adapterAvailable READ adapterAvailable NOTIFY changed)
    Q_PROPERTY(bool powered READ powered NOTIFY changed)
    Q_PROPERTY(int connectedCount READ connectedCount NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(QAbstractItemModel *devicesModel READ devicesModel CONSTANT)

public:
    explicit FakeBluetoothService(QObject *parent = nullptr)
        : QObject(parent)
        , m_devicesModel(new FakeBluetoothDeviceModel(this))
    {
    }
    bool available() const { return m_available; }
    bool powered() const { return m_powered; }
    bool adapterAvailable() const { return m_adapterAvailable; }
    int connectedCount() const { return m_connectedCount; }
    bool scanning() const { return m_scanning; }
    QAbstractItemModel *devicesModel() const { return m_devicesModel; }

    void setDevices(QVector<FakeBluetoothDeviceModel::Device> devices)
    {
        m_devicesModel->replace(std::move(devices));
        emit changed();
    }

    Q_INVOKABLE bool setPowered(bool powered)
    {
        m_powered = powered;
        emit changed();
        return true;
    }

    Q_INVOKABLE bool requestScan(const QString &)
    {
        m_scanning = true;
        emit changed();
        return true;
    }

    Q_INVOKABLE void releaseScan(const QString &)
    {
        m_scanning = false;
        emit changed();
    }

    Q_INVOKABLE bool connectDevice(const QString &objectPath)
    {
        m_lastDeviceAction = QStringLiteral("connect:") + objectPath;
        return true;
    }

    Q_INVOKABLE bool disconnectDevice(const QString &objectPath)
    {
        m_lastDeviceAction = QStringLiteral("disconnect:") + objectPath;
        return true;
    }

    QString lastDeviceAction() const { return m_lastDeviceAction; }

    void setState(bool available, bool adapterAvailable, bool powered,
                  int connectedCount, bool scanning)
    {
        m_available = available;
        m_adapterAvailable = adapterAvailable;
        m_powered = powered;
        m_connectedCount = connectedCount;
        m_scanning = scanning;
        emit changed();
    }

signals:
    void changed();

private:
    bool m_available = true;
    bool m_adapterAvailable = true;
    bool m_powered = true;
    int m_connectedCount = 1;
    bool m_scanning = false;
    FakeBluetoothDeviceModel *m_devicesModel = nullptr;
    QString m_lastDeviceAction;
};

class BarQmlSmokeTest final : public QObject {
    Q_OBJECT

private slots:
    void loadsAllProductionSurfaces();
    void barPaletteMatchesBorealisForAllSixCombinations();
    void barSegmentExposesAuthoritativeSurfaceRadius();
    void launcherAndStatusBackdropUseVisiblePillRadius();
    void barSegmentUsesBorealisInteractionTokens();
    void statusSurfaceUsesProductionGeometryAuthority();
    void statusSurfaceUsesInjectedSystemServices();
    void traySurfaceUsesNativeModelAndTooltipBoundary();
    void trayHeaderUsesExactProductionFallbacks();
    void traySubmenuPlacementChecksFullBoundsAtEveryDepth();
    void popupSurfaceUsesProductionClampAndClosingLifecycle();
    void popupEntersAndCompletesAnimation();
    void popupReopenCancelsExitAnimation();
    void popupKindSwitchCancelsPreviousExit();
    void floatingPopupBlurShrinksWithTheExit();
    void attachedPopupSlidesOutFromUnderTheBar();
    void topbarPreferencesPersistAndFollowExternalEdits();
    void clockUsesReferenceHorizontalStructure();
    void barPaletteFollowsSharedThemeState();
    void appleIconsFollowThemeSelection();
    void launcherAndStatusUsePerIndicatorHitTargets();
    void indicatorGlyphsMatchReferenceStates();
    void bluetoothIndicatorCentersGlyphInVisualContainer();
    void volumeSliderAnimatesProgrammaticChangesOnly();
    void networkPopupProjectsOneCoherentConnectionState();
    void menuItemMatchesReferenceRightPadding();
    void bluetoothPopupOrganizesPairedAndAvailableDevices();
    void bluetoothPopupUsesSemanticDeviceIdentity();
    void popupOverlayRejectsUnsupportedKinds();
    void workspaceDelegatesExposeReferenceHitboxes();
    void workspaceAndLauncherReserveStableWidth();
    void workspaceStripIsVerticallyCenteredInLauncherPill();
    void workspaceActivationIsTruthfullyUnavailable();
    void popupVisualsUseNativeServiceInputs();
    void volumeUiDisablesWhenDefaultStateUnavailable();

private:
    void loadsProductionSurface(const QString &fileName);
};

AstreaBackdropRegion *backdropFor(QObject *owner, QQuickItem *item)
{
    for (auto *region : owner->findChildren<AstreaBackdropRegion *>()) {
        if (region->item() == item)
            return region;
    }
    return nullptr;
}

void BarQmlSmokeTest::loadsProductionSurface(const QString &fileName)
{
    QQmlEngine engine;
    const QUrl url(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/") + fileName);
    QQmlComponent component(&engine, url);
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("Bar QML component is not ready")
                 : component.errors().constFirst().toString()));
    QVariantMap properties;
    QObject *object = component.createWithInitialProperties(properties);
    QVERIFY2(object, qPrintable(component.errors().isEmpty()
        ? QStringLiteral("Bar QML component did not instantiate")
        : component.errors().constFirst().toString()));
    QVERIFY(qobject_cast<QQuickWindow *>(object));
    if (fileName == QStringLiteral("surfaces/LauncherSurface.qml")) {
        QObject *logo = object->findChild<QObject *>(QStringLiteral("logoImage"));
        QVERIFY(logo != nullptr);
        QCOMPARE(logo->property("source").toUrl(),
                 QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/assets/astrea.png")));
        QTRY_COMPARE_WITH_TIMEOUT(logo->property("status").toInt(), 1, 1000);
    }
    delete object;
}

void BarQmlSmokeTest::loadsAllProductionSurfaces()
{
    const QStringList files{
        QStringLiteral("surfaces/ReserveSurface.qml"),
        QStringLiteral("surfaces/LauncherSurface.qml"),
        QStringLiteral("surfaces/StatusSurface.qml"),
        QStringLiteral("surfaces/PopupOverlaySurface.qml"),
    };
    for (const QString &file : files)
        loadsProductionSurface(file);
}

void BarQmlSmokeTest::barPaletteMatchesBorealisForAllSixCombinations()
{
    struct ExpectedPalette {
        int themeMode;
        int shellStyle;
        QColor background;
        QColor surface;
        QColor border;
        QColor borderHover;
        QColor hover;
        QColor textPrimary;
        QColor textSecondary;
        QColor separator;
    };
    const auto rgba = [](qreal red, qreal green, qreal blue, qreal alpha) {
        return QColor::fromRgbF(red, green, blue, alpha);
    };
    const QColor darkTextMain(QStringLiteral("#f5f5f7"));
    const QColor darkTextSecondary = rgba(1, 1, 1, 0.60);
    const QColor darkHover = rgba(1, 1, 1, 0.08);
    const QColor darkBorderHover = rgba(1, 1, 1, 0.28);
    const QColor darkSeparator = rgba(1, 1, 1, 0.08);
    const QColor lightTextMain = rgba(0.05, 0.06, 0.07, 0.94);
    const QColor lightTextSecondary = rgba(0.13, 0.15, 0.18, 0.68);
    const QColor lightHover = rgba(0, 0, 0, 0.055);
    const QColor lightBorderHover = rgba(0, 0, 0, 0.20);
        const QList<ExpectedPalette> expected{
        {0, 0, rgba(0, 0, 0, 0.06), rgba(1, 1, 1, 0.06),
         rgba(1, 1, 1, 0.14), darkBorderHover, darkHover, darkTextMain,
         darkTextSecondary, darkSeparator},
        {0, 1, rgba(0.10, 0.10, 0.11, 0.96), rgba(1, 1, 1, 0.08),
         rgba(1, 1, 1, 0.11), darkBorderHover, darkHover, darkTextMain,
         darkTextSecondary, darkSeparator},
        {0, 2, rgba(0, 0, 0, 0.06), rgba(1, 1, 1, 0.06),
         rgba(1, 1, 1, 0.14), darkBorderHover, darkHover, darkTextMain,
         darkTextSecondary, darkSeparator},
        {1, 0, rgba(1, 1, 1, 0.16), rgba(1, 1, 1, 0.22),
         rgba(0, 0, 0, 0.08), lightBorderHover, lightHover, lightTextMain,
         lightTextSecondary, rgba(0, 0, 0, 0.065)},
        {1, 1, rgba(0.985, 0.987, 0.994, 0.92), rgba(1, 1, 1, 0.86),
         rgba(0, 0, 0, 0.12), lightBorderHover, lightHover, lightTextMain,
         lightTextSecondary, rgba(0, 0, 0, 0.055)},
        {1, 2, rgba(0.96, 0.985, 1, 0.30), rgba(0.98, 0.99, 1, 0.38),
         rgba(0, 0, 0, 0.10), lightBorderHover, lightHover, lightTextMain,
         lightTextSecondary, rgba(0, 0, 0, 0.065)},
    };

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ThemeController controller(directory.filePath(QStringLiteral("missing-theme.json")));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &controller);
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/ShellBarTheme.qml")));
    QVERIFY(component.status() == QQmlComponent::Ready);
    QObject *theme = component.create();
    QVERIFY(theme != nullptr);

    for (const ExpectedPalette &values : expected) {
        controller.setThemeMode(values.themeMode);
        controller.setShellStyle(values.shellStyle);
        QCoreApplication::processEvents();
        QCOMPARE(theme->property("shellBackground").value<QColor>(), values.background);
        QCOMPARE(theme->property("shellSurface").value<QColor>(), values.surface);
        QCOMPARE(theme->property("shellBorder").value<QColor>(), values.border);
        QCOMPARE(theme->property("shellBorderHover").value<QColor>(), values.borderHover);
        QCOMPARE(theme->property("shellHover").value<QColor>(), values.hover);
        QCOMPARE(theme->property("shellTextMain").value<QColor>(), values.textPrimary);
        QCOMPARE(theme->property("shellTextSecondary").value<QColor>(), values.textSecondary);
        QCOMPARE(theme->property("shellSeparator").value<QColor>(), values.separator);
    }
    delete theme;
}

void BarQmlSmokeTest::appleIconsFollowThemeSelection()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray oldData = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", directory.filePath(QStringLiteral("data")).toUtf8());
    const auto restoreData = qScopeGuard([oldData] {
        if (oldData.isNull()) qunsetenv("XDG_DATA_HOME");
        else qputenv("XDG_DATA_HOME", oldData);
    });

    const QString appleRoot = directory.filePath(
        QStringLiteral("data/AstreaOS/Themes/AppleOS"));
    QVERIFY(QDir().mkpath(appleRoot));
    const QString svgPath = appleRoot + QStringLiteral("/bar-wifi-off.svg");
    QFile appleSvg(svgPath);
    QVERIFY(appleSvg.open(QIODevice::WriteOnly));
    QVERIFY(appleSvg.write("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path d='M3 3L21 21'/></svg>") > 0);
    appleSvg.close();

    const QString iconsPath = directory.filePath(QStringLiteral("navigation-icons.json"));
    QFile file(iconsPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write(R"({"theme":"apple","weight":"regular"})") > 0);
    file.close();
    ThemeController controller(directory.filePath(QStringLiteral("theme.json")));
    QCOMPARE(controller.navigationIconTheme(), QStringLiteral("apple"));

    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &controller);
    QQmlComponent component(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/indicators/NetworkIndicator.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errorString()));
    std::unique_ptr<QObject> indicator(component.create());
    QVERIFY2(indicator != nullptr, qPrintable(component.errorString()));
    auto *apple = indicator->findChild<QObject *>(QStringLiteral("networkAppleIcon"));
    auto *legacy = indicator->findChild<QObject *>(QStringLiteral("networkIcon"));
    QVERIFY(apple != nullptr);
    QVERIFY(legacy != nullptr);
    QVERIFY(apple->property("hasIcon").toBool());
    QCOMPARE(apple->property("resolvedUrl").toUrl(), QUrl::fromLocalFile(svgPath));
    QVERIFY(!legacy->property("visible").toBool());
    // White itself must activate colorization: AppleOS path fills may be black.
    auto *artwork = apple->findChild<QObject *>(QStringLiteral("barThemedIconArtwork"));
    QVERIFY(artwork != nullptr);
    QVERIFY(QQmlProperty(artwork, QStringLiteral("layer.enabled")).read().toBool());
    // Force a white foreground as in connected indicators in dark mode:
    // the effect must still be enabled instead of passing black pixels through.
    QVERIFY(apple->setProperty("foreground", QColor(Qt::white)));
    QCOMPARE(artwork->property("resolvedTint").value<QColor>(), QColor(Qt::white));
    QVERIFY(QQmlProperty(artwork, QStringLiteral("layer.enabled")).read().toBool());
    QFile iconQml(QStringLiteral(
        ":/qt/qml/Astrea/Shell/Bar/qml/components/AppleIcon.qml"));
    QVERIFY(iconQml.open(QIODevice::ReadOnly));
    const QByteArray content = iconQml.readAll();
    QVERIFY(content.contains("layer.effect: Legacy.ColorOverlay"));
    QVERIFY(!content.contains("colorizationColor: artwork.resolvedTint"));

    // Instantiate the real animated AppleOS volume component with local SVGs.
    // Verify it does not disappear when selecting muted/low/mid/high.
    for (const QString &name : {
             QStringLiteral("bar-volume-muted"),
             QStringLiteral("bar-volume-speaker"),
             QStringLiteral("bar-volume-wave-near"),
             QStringLiteral("bar-volume-wave-middle"),
             QStringLiteral("bar-volume-wave-far")}) {
        QFile svg(appleRoot + QLatin1Char('/') + name + QStringLiteral(".svg"));
        QVERIFY(svg.open(QIODevice::WriteOnly));
        QVERIFY(svg.write(
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 27 22'>"
            "<path fill='black' d='M3 3h12v14H3z'/></svg>") > 0);
    }
    QQmlComponent volumeComponent(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/VolumeStateIcon.qml")));
    QVERIFY2(volumeComponent.status() == QQmlComponent::Ready,
             qPrintable(volumeComponent.errorString()));
    std::unique_ptr<QObject> volumeIcon(volumeComponent.create());
    QVERIFY2(volumeIcon != nullptr, qPrintable(volumeComponent.errorString()));
    QCOMPARE(volumeIcon->property("width").toDouble(), 16.0);
    QCOMPARE(volumeIcon->property("height").toDouble(), 16.0);
    auto *voicedGroup = volumeIcon->findChild<QQuickItem *>(
        QStringLiteral("volumeVoicedGroup"));
    auto *muteSlash = volumeIcon->findChild<QQuickItem *>(
        QStringLiteral("volumeMuteSlash"));
    QVERIFY(voicedGroup != nullptr);
    QVERIFY(muteSlash != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(volumeIcon->property("hasIcon").toBool(), 1500);
    QCOMPARE(volumeIcon->property("mutedOpticalOffsetX").toDouble(), 2.0);
    QCOMPARE(muteSlash->x(), 2.0);

    // All volumes within one icon band share the same settled geometry.
    // Only a change of band triggers the unified animation.
    auto *nearWave = volumeIcon->findChild<QQuickItem *>(
        QStringLiteral("volumeNearWave"));
    auto *middleWave = volumeIcon->findChild<QQuickItem *>(
        QStringLiteral("volumeMiddleWave"));
    auto *farWave = volumeIcon->findChild<QQuickItem *>(
        QStringLiteral("volumeFarWave"));
    QVERIFY(nearWave != nullptr);
    QVERIFY(middleWave != nullptr);
    QVERIFY(farWave != nullptr);

    const auto closeTo = [](double actual, double expected) {
        return qAbs(actual - expected) < 0.035;
    };
    for (const auto [level, expectedWaves, expectedProgress] : {
             std::tuple{0, 0, 0.0}, {1, 1, 1.0},
             {17, 1, 1.0}, {33, 1, 1.0}, {34, 2, 2.0},
             {50, 2, 2.0}, {66, 2, 2.0}, {67, 3, 3.0},
             {83, 3, 3.0}, {100, 3, 3.0}, {150, 3, 3.0}}) {
        QVERIFY(volumeIcon->setProperty("volume", level));
        QCOMPARE(volumeIcon->property("waveCount").toInt(), expectedWaves);
        QVERIFY(closeTo(volumeIcon->property("targetWaveProgress").toDouble(),
                        expectedProgress));
        QTRY_VERIFY_WITH_TIMEOUT(
            closeTo(volumeIcon->property("animatedWaveProgress").toDouble(),
                    expectedProgress), 1000);
        // Derive optical geometry from the actual animated frame rather
        // than prematurely comparing a mid-transition frame to its target.
        const double frameProgress =
            volumeIcon->property("animatedWaveProgress").toDouble();
        const double near = qBound(0., frameProgress, 1.);
        const double middle = qBound(0., frameProgress - 1., 1.);
        const double far = qBound(0., frameProgress - 2., 1.);
        const double centerOffset = expectedWaves <= 1 ? 3.0
                                    : expectedWaves == 2 ? 1.0 : 0.0;
        QVERIFY(closeTo(volumeIcon->property("nearProgress").toDouble(), near));
        QVERIFY(closeTo(volumeIcon->property("middleProgress").toDouble(), middle));
        QVERIFY(closeTo(volumeIcon->property("farProgress").toDouble(), far));
        QCOMPARE(volumeIcon->property("voicedOpticalScale").toDouble(), 1.0);
        QCOMPARE(voicedGroup->scale(), 1.0);
        QCOMPARE(nearWave->scale(), 1.0);
        QCOMPARE(middleWave->scale(), 1.0);
        QCOMPARE(farWave->scale(), 1.0);
        QVERIFY(closeTo(volumeIcon->property("voicedOpticalOffsetX").toDouble(),
                        centerOffset));
        QTRY_VERIFY_WITH_TIMEOUT(closeTo(voicedGroup->x(), centerOffset), 1000);
        QVERIFY(closeTo(nearWave->opacity(), near));
        QVERIFY(closeTo(middleWave->opacity(), middle));
        QVERIFY(closeTo(farWave->opacity(), far));
        QVERIFY(volumeIcon->property("hasIcon").toBool());
        QCOMPARE(volumeIcon->property("width").toDouble(), 16.0);
    }

    // Within each band the icon must remain stationary, even after a timer
    // has advanced. Volume changes without an icon change are not animated.
    for (const auto [startVolume, nextVolume, expectedState] : {
             std::tuple{5, 30, 1.0}, {40, 65, 2.0},
             {70, 99, 3.0}}) {
        QVERIFY(volumeIcon->setProperty("volume", startVolume));
        QTRY_VERIFY_WITH_TIMEOUT(
            closeTo(volumeIcon->property("animatedWaveProgress").toDouble(),
                    expectedState), 1000);
        const double initialX =
            volumeIcon->property("voicedOpticalOffsetX").toDouble();
        QVERIFY(volumeIcon->setProperty("volume", nextVolume));
        QCOMPARE(volumeIcon->property("targetWaveProgress").toDouble(),
                 expectedState);
        QTest::qWait(80);
        QVERIFY(closeTo(volumeIcon->property("animatedWaveProgress").toDouble(),
                        expectedState));
        QVERIFY(closeTo(volumeIcon->property("voicedOpticalOffsetX").toDouble(),
                        initialX));
        QVERIFY(closeTo(voicedGroup->x(), initialX));
    }

    // One icon-state change must move the group smoothly, rather than
    // instantaneously snapping the speaker to its new optical center.
    QVERIFY(volumeIcon->setProperty("volume", 1));
    QTRY_VERIFY_WITH_TIMEOUT(closeTo(voicedGroup->x(), 3.0), 1000);
    QVERIFY(volumeIcon->setProperty("volume", 100));
    QTest::qWait(32);
    QVERIFY(voicedGroup->x() > 0.0);
    QVERIFY(voicedGroup->x() < 3.0);
    QTRY_VERIFY_WITH_TIMEOUT(closeTo(voicedGroup->x(), 0.0), 1000);

    // Retarget an active transition. Qt's Behavior must start from its current
    // frame rather than abruptly snapping to an endpoint when volume reverses.
    QVERIFY(volumeIcon->setProperty("volume", 100));
    QTRY_VERIFY_WITH_TIMEOUT(
        closeTo(volumeIcon->property("animatedWaveProgress").toDouble(), 3.), 1000);
    QVERIFY(volumeIcon->setProperty("volume", 1));
    QTest::qWait(45);
    const double interrupted = volumeIcon->property("animatedWaveProgress").toDouble();
    QVERIFY2(interrupted > 0.28 && interrupted < 3.0,
             qPrintable(QString::number(interrupted)));
    QVERIFY(volumeIcon->setProperty("volume", 100));
    const double afterRetarget = volumeIcon->property("animatedWaveProgress").toDouble();
    QVERIFY(qAbs(afterRetarget - interrupted) < 0.25);
    QTRY_VERIFY_WITH_TIMEOUT(
        closeTo(volumeIcon->property("animatedWaveProgress").toDouble(), 3.), 1000);
    QVERIFY(volumeIcon->setProperty("muted", true));
    QCOMPARE(volumeIcon->property("waveCount").toInt(), 0);
    QCOMPARE(volumeIcon->property("targetWaveProgress").toDouble(), 0.0);
    QVERIFY(volumeIcon->property("hasIcon").toBool());
    QVERIFY(volumeIcon->setProperty("muted", false));
    QCOMPARE(volumeIcon->property("targetWaveProgress").toDouble(), 3.0);
    QVERIFY(volumeIcon->property("hasIcon").toBool());

    // Local AppleOS SVGs use their native geometry for every weight.
    QFile changeWeight(iconsPath);
    QVERIFY(changeWeight.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(changeWeight.write(R"({"theme":"apple","weight":"bold"})") > 0);
    changeWeight.close();
    QTRY_COMPARE_WITH_TIMEOUT(controller.navigationIconWeight(), QStringLiteral("bold"), 2000);
    QCOMPARE(controller.themedNavigationIcon(QStringLiteral("wifi-off")),
             QUrl::fromLocalFile(svgPath));
    // Missing AppleOS SVGs use the bundled Lucide geometry.
    QVERIFY(controller.themedNavigationIcon(QStringLiteral("power")).toString()
            .contains(QStringLiteral("/lucide/weights/bold/power.svg")));

    QFile restoreLucide(iconsPath);
    QVERIFY(restoreLucide.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(restoreLucide.write(R"({"theme":"lucide","weight":"thin"})") > 0);
    restoreLucide.close();
    QTRY_COMPARE_WITH_TIMEOUT(controller.navigationIconTheme(), QStringLiteral("lucide"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(apple->property("resolvedUrl").toUrl().toString()
                                 .contains(QStringLiteral("/lucide/weights/thin/wifi-off.svg")),
                             2000);
    QVERIFY(apple->property("hasIcon").toBool());
    QVERIFY(!legacy->property("visible").toBool());

    // Removed icon-pack IDs are not revived by an old config file.
    QFile legacyConfig(iconsPath);
    QVERIFY(legacyConfig.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(legacyConfig.write(R"({"theme":"astrea"})") > 0);
    legacyConfig.close();
    QTRY_COMPARE_WITH_TIMEOUT(controller.navigationIconTheme(), QStringLiteral("lucide"), 2000);
}

void BarQmlSmokeTest::barSegmentExposesAuthoritativeSurfaceRadius()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ThemeController controller(directory.filePath(QStringLiteral("missing-theme.json")));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &controller);
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/BarSegment.qml")));
    QVERIFY(component.status() == QQmlComponent::Ready);
    auto *segment = qobject_cast<QQuickItem *>(component.create());
    QVERIFY(segment != nullptr);
    auto *surface = segment->findChild<QQuickItem *>(QStringLiteral("barSegmentSurface"));
    QVERIFY(surface != nullptr);

    QVERIFY(segment->property("surfaceRadius").isValid());
    QVERIFY(segment->property("surfaceRadius").toReal() > 0.0);
    QCOMPARE(surface->property("radius").toReal(),
             segment->property("surfaceRadius").toReal());
    delete segment;
}

void BarQmlSmokeTest::launcherAndStatusBackdropUseVisiblePillRadius()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    WorkspaceModel workspaceModel;
    workspaceModel.replaceWorkspaces({
        {QStringLiteral("1"), true, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
    });

    QQmlComponent launcherComponent(
        &engine, QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/LauncherSurface.qml")));
    auto *launcher = launcherComponent.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&workspaceModel)},
    });
    QVERIFY2(launcher != nullptr, qPrintable(launcherComponent.errorString()));
    auto *launcherPill = qobject_cast<QQuickItem *>(launcher->findChild<QObject *>(
        QStringLiteral("launcherPill")));
    QVERIFY(launcherPill != nullptr);
    // The blur follows the pill's drawn surface, which trails the window while
    // a gap opens or closes.
    auto *launcherSurface = launcherPill->findChild<QQuickItem *>(
        QStringLiteral("barSegmentSurface"));
    QVERIFY(launcherSurface != nullptr);
    auto *launcherBackdrop = backdropFor(launcher, launcherSurface);
    QVERIFY(launcherBackdrop != nullptr);
    QVERIFY(launcherPill->property("surfaceRadius").toReal() > 0.0);
    QCOMPARE(launcherBackdrop->radius(), launcherSurface->property("radius").toReal());
    QCOMPARE(launcherBackdrop->radius(), launcherPill->property("surfaceRadius").toReal());
    delete launcher;

    QQmlComponent statusComponent(
        &engine, QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")));
    auto *status = statusComponent.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("clockService"), QVariant::fromValue(new BarClockService(&engine))},
        {QStringLiteral("outputWidth"), 800},
        {QStringLiteral("launcherWidth"), 100},
    });
    QVERIFY2(status != nullptr, qPrintable(statusComponent.errorString()));
    auto *statusPill = qobject_cast<QQuickItem *>(status->findChild<QObject *>(
        QStringLiteral("statusPill")));
    QVERIFY(statusPill != nullptr);
    auto *statusSurface = statusPill->findChild<QQuickItem *>(
        QStringLiteral("barSegmentSurface"));
    QVERIFY(statusSurface != nullptr);
    auto *statusBackdrop = backdropFor(status, statusSurface);
    QVERIFY(statusBackdrop != nullptr);
    QVERIFY(statusPill->property("surfaceRadius").toReal() > 0.0);
    QCOMPARE(statusBackdrop->radius(), statusSurface->property("radius").toReal());
    QCOMPARE(statusBackdrop->radius(), statusPill->property("surfaceRadius").toReal());
    delete status;
}

void BarQmlSmokeTest::barSegmentUsesBorealisInteractionTokens()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ThemeController controller(directory.filePath(QStringLiteral("missing-theme.json")));
    controller.setShellStyle(0);
    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &controller);
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/BarSegment.qml")));
    QVERIFY(component.status() == QQmlComponent::Ready);
    QObject *object = component.create();
    auto *segment = qobject_cast<QQuickItem *>(object);
    QVERIFY(segment != nullptr);
    QObject *surface = object->findChild<QObject *>(QStringLiteral("barSegmentSurface"));
    QVERIFY(surface != nullptr);

    const auto color = [surface] { return surface->property("color").value<QColor>(); };
    const auto borderColor = [surface] {
        return QQmlProperty(surface, QStringLiteral("border.color")).read().value<QColor>();
    };
    QCOMPARE(color(), QColor::fromRgbF(0, 0, 0, 0.06));
    QCOMPARE(borderColor(), QColor::fromRgbF(1, 1, 1, 0.14));

    QQuickWindow window;
    window.resize(120, 50);
    segment->setParentItem(window.contentItem());
    segment->setProperty("interactive", true);
    segment->setWidth(80);
    segment->setHeight(36);
    window.show();
    QTest::qWait(20);

    QTest::mouseMove(&window, QPoint(30, 25));
    QCoreApplication::processEvents();
    QTRY_COMPARE_WITH_TIMEOUT(color(), QColor::fromRgbF(0, 0, 0, 0.06), 500);
    QTRY_COMPARE_WITH_TIMEOUT(borderColor(), QColor::fromRgbF(1, 1, 1, 0.28), 500);

    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(30, 25));
    QCoreApplication::processEvents();
    QTRY_COMPARE_WITH_TIMEOUT(color(), QColor::fromRgbF(0, 0, 0, 0.06), 500);
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(30, 25));

    segment->setProperty("active", true);
    QCoreApplication::processEvents();
    QTRY_COMPARE_WITH_TIMEOUT(color(), QColor::fromRgbF(0, 0, 0, 0.06), 500);
    delete object;
}

void BarQmlSmokeTest::statusSurfaceUsesProductionGeometryAuthority()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarClockService clock;
    clock.start();
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("Status surface is not ready")
                 : component.errors().constFirst().toString()));
    QObject *status = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("clockService"), QVariant::fromValue(&clock)},
        {QStringLiteral("outputWidth"), 800},
        {QStringLiteral("launcherWidth"), 100},
    });
    QVERIFY(status != nullptr);
    QCoreApplication::processEvents();
    QObject *pill = status->findChild<QObject *>(QStringLiteral("statusPill"));
    QVERIFY(pill != nullptr);
    const int pillWidth = qRound(pill->property("implicitWidth").toReal());
    QCOMPARE(status->property("width").toInt(), metrics.statusWidth(800, 100, pillWidth));
    QCOMPARE(status->property("clockAnchorX").toInt(),
             metrics.statusAnchorX(800, status->property("width").toInt(),
                                   qRound(status->property("clockIndicatorLocalX").toReal())));
    delete status;
}

void BarQmlSmokeTest::statusSurfaceUsesInjectedSystemServices()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    BarClockService clock;
    clock.start();
    FakeAudioService audio;
    FakeNetworkService network;
    FakeBluetoothService bluetooth;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")));
    QObject *status = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("clockService"), QVariant::fromValue(&clock)},
        {QStringLiteral("audioService"), QVariant::fromValue(&audio)},
        {QStringLiteral("networkService"), QVariant::fromValue(&network)},
        {QStringLiteral("bluetoothService"), QVariant::fromValue(&bluetooth)},
        {QStringLiteral("outputWidth"), 800},
        {QStringLiteral("launcherWidth"), 100},
    });
    QVERIFY(status != nullptr);
    auto *window = qobject_cast<QQuickWindow *>(status);
    QVERIFY(window != nullptr);
    QObject *networkIndicator = status->findChild<QObject *>(
        QStringLiteral("networkIndicator"));
    QObject *bluetoothIndicator = status->findChild<QObject *>(
        QStringLiteral("bluetoothIndicator"));
    QObject *volumeIndicator = status->findChild<QObject *>(
        QStringLiteral("volumeIndicator"));
    QVERIFY(networkIndicator != nullptr);
    QVERIFY(bluetoothIndicator != nullptr);
    QVERIFY(volumeIndicator != nullptr);
    QCOMPARE(networkIndicator->property("networkService").value<QObject *>(), &network);
    QCOMPARE(bluetoothIndicator->property("bluetoothService").value<QObject *>(), &bluetooth);
    QCOMPARE(volumeIndicator->property("audioService").value<QObject *>(), &audio);
    QCOMPARE(networkIndicator->findChild<QObject *>(QStringLiteral("networkIcon"))
                 ->property("text").toString(), QStringLiteral("󰖩"));
    QCOMPARE(bluetoothIndicator->findChild<QObject *>(QStringLiteral("bluetoothIcon"))
                 ->property("text").toString(), QStringLiteral("󰂯"));
    QCOMPARE(volumeIndicator->findChild<QObject *>(QStringLiteral("volumeIcon"))
                 ->property("text").toString(), QStringLiteral("󰖀"));
    QObject *volumeWheel = volumeIndicator->findChild<QObject *>(
        QStringLiteral("volumeWheelArea"));
    auto *wheelItem = qobject_cast<QQuickItem *>(volumeWheel);
    QVERIFY(wheelItem != nullptr);
    window->resize(800, 36);
    window->show();
    QTest::qWait(20);
    const QPointF position = wheelItem->mapToItem(window->contentItem(),
                                                   QPointF(wheelItem->width() / 2,
                                                            wheelItem->height() / 2));
    QTest::wheelEvent(window, position, QPoint(0, 120));
    QCoreApplication::processEvents();
    QCOMPARE(audio.m_lastDelta, 2.0);

    auto *microphone = status->findChild<QQuickItem *>(QStringLiteral("microphoneIndicator"));
    auto *layout = status->findChild<QQuickItem *>(QStringLiteral("statusItemLayout"));
    QVERIFY(microphone);
    QVERIFY(layout);
    const auto idleWidth = layout->implicitWidth();
    QVERIFY(!microphone->isVisible());
    QVERIFY(audio.setProperty("microphoneInUse", true));
    QTRY_VERIFY(microphone->isVisible());
    QTRY_VERIFY(layout->implicitWidth() > idleWidth);
    QVERIFY(microphone->property("interactive").toBool());
    // In use, the item is the coloured privacy capsule.
    auto *dot = microphone->findChild<QQuickItem *>(QStringLiteral("microphoneActivityPill"));
    QVERIFY(dot && dot->isVisible());
    QVERIFY(dot->width() > dot->height());
    QCOMPARE(dot->property("radius").toReal(), dot->height() / 2);
    const auto microphoneCenter = [&] {
        return microphone->mapToItem(window->contentItem(), microphone->width() / 2,
                                     microphone->height() / 2).toPoint();
    };
    QTRY_VERIFY(window->width() > microphoneCenter().x());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, microphoneCenter());
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::Microphone);
    QVERIFY(audio.setProperty("inputMuted", true));
    QVERIFY(audio.setProperty("microphoneInUse", false));
    QVERIFY(!dot->isVisible());
    popup.clearForOutput();
    QVERIFY(microphone->isVisible());
    QVERIFY(audio.setProperty("inputMuted", false));
    QTRY_VERIFY(!microphone->isVisible());
    QTRY_COMPARE(layout->implicitWidth(), idleWidth);
    delete status;
}

void BarQmlSmokeTest::traySurfaceUsesNativeModelAndTooltipBoundary()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarClockService clock;
    clock.start();
    Astrea::StatusNotifier::StatusNotifierService service;
    engine.addImageProvider(QStringLiteral("astrea-tray"),
        new Astrea::StatusNotifier::StatusNotifierIconProvider(service.iconStore()));
    Astrea::StatusNotifier::ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Tray"), QStringLiteral("/StatusNotifierItem"),
                        QStringLiteral(":1.81")};
    snapshot.id = QStringLiteral("example");
    snapshot.title = QStringLiteral("Example tray");
    snapshot.tooltipTitle = QStringLiteral("Example tooltip");
    snapshot.ready = true;
    service.upsertTestItem(snapshot);

    QQmlComponent statusComponent(&engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")));
    QObject *status = statusComponent.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("clockService"), QVariant::fromValue(&clock)},
        {QStringLiteral("statusNotifierService"), QVariant::fromValue(&service)},
        {QStringLiteral("outputWidth"), 800},
        {QStringLiteral("launcherWidth"), 100},
    });
    QVERIFY(status != nullptr);
    QCoreApplication::processEvents();
    QObject *tray = status->findChild<QObject *>(QStringLiteral("tray"));
    QVERIFY(tray != nullptr);
    QCOMPARE(tray->property("itemCount").toInt(), 1);
    QCOMPARE(tray->property("trayService").value<QObject *>(), &service);
    QCOMPARE(tray->property("firstDelegateHeight").toInt(), 28);

    QQmlComponent tooltipComponent(&engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/tray/TrayTooltipSurface.qml")));
    QObject *tooltip = tooltipComponent.createWithInitialProperties({
        {QStringLiteral("statusNotifierService"), QVariant::fromValue(&service)},
        {QStringLiteral("outputWidth"), 800},
    });
    QVERIFY(tooltip != nullptr);
    QVERIFY(QMetaObject::invokeMethod(tooltip, "showTooltip",
                                      Q_ARG(QVariant, QVariant(snapshot.address.key())),
                                      Q_ARG(QVariant, QVariant(700.0))));
    QCOMPARE(tooltip->property("tooltipVisible").toBool(), true);
    QCOMPARE(tooltip->property("tooltipTitle").toString(), QStringLiteral("Example tooltip"));
    QObject *tooltipCard = tooltip->findChild<QObject *>(QStringLiteral("tooltipCard"));
    QVERIFY(tooltipCard != nullptr);
    QCOMPARE(tooltipCard->property("height").toInt(), 28);
    QVERIFY(tooltipCard->property("width").toInt() <= 260);

    snapshot.tooltipTitle = QStringLiteral("Updated tooltip");
    service.upsertTestItem(snapshot);
    QTRY_COMPARE_WITH_TIMEOUT(tooltip->property("tooltipTitle").toString(),
                              QStringLiteral("Updated tooltip"), 1000);
    QCOMPARE(tooltip->property("itemKey").toString(), snapshot.address.key());

    snapshot.tooltipTitle.clear();
    snapshot.title.clear();
    service.upsertTestItem(snapshot);
    QTRY_VERIFY_WITH_TIMEOUT(!tooltipCard->property("visible").toBool(), 1000);
    QCOMPARE(tooltip->property("itemKey").toString(), snapshot.address.key());

    snapshot.title = QStringLiteral("Restored tooltip");
    service.upsertTestItem(snapshot);
    QTRY_VERIFY_WITH_TIMEOUT(tooltipCard->property("visible").toBool(), 1000);
    QTRY_COMPARE_WITH_TIMEOUT(tooltip->property("tooltipTitle").toString(),
                              QStringLiteral("Restored tooltip"), 1000);
    QCOMPARE(tooltip->property("itemKey").toString(), snapshot.address.key());

    service.removeTestItem(snapshot.address.key());
    QTRY_VERIFY_WITH_TIMEOUT(!tooltip->property("tooltipVisible").toBool(), 1000);
    QCOMPARE(tooltip->property("itemKey").toString(), QString());
    delete tooltip;
    delete status;
}

void BarQmlSmokeTest::trayHeaderUsesExactProductionFallbacks()
{
    QQmlEngine engine;
    Astrea::StatusNotifier::StatusNotifierService service;
    Astrea::StatusNotifier::ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Header"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.213")};
    snapshot.id = QStringLiteral("Header id");
    snapshot.title = QStringLiteral("Header title");
    snapshot.tooltipTitle = QStringLiteral("Header tooltip");
    snapshot.generation = 13;
    snapshot.ready = true;
    service.upsertTestItem(snapshot);

    QQmlComponent component(&engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/tray/TrayContextMenu.qml")));
    QObject *menu = component.createWithInitialProperties({
        {QStringLiteral("trayService"), QVariant::fromValue(&service)},
        {QStringLiteral("contextKey"), snapshot.address.key()},
    });
    QVERIFY(menu != nullptr);
    QObject *headerTitle = menu->findChild<QObject *>(QStringLiteral("trayMenuHeaderTitle"));
    QVERIFY(headerTitle != nullptr);

    const auto verifyTitle = [&](const QString &expected) {
        QTRY_COMPARE_WITH_TIMEOUT(headerTitle->property("text").toString(), expected, 1000);
    };
    verifyTitle(QStringLiteral("Header tooltip"));
    snapshot.tooltipTitle.clear();
    service.upsertTestItem(snapshot);
    verifyTitle(QStringLiteral("Header title"));
    snapshot.title.clear();
    service.upsertTestItem(snapshot);
    verifyTitle(QStringLiteral("Header id"));
    snapshot.id.clear();
    service.upsertTestItem(snapshot);
    verifyTitle(QStringLiteral("Tray item"));

    delete menu;
}

void BarQmlSmokeTest::traySubmenuPlacementChecksFullBoundsAtEveryDepth()
{
    QQmlEngine engine;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/tray/TrayContextMenu.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("Tray context menu is not ready")
                 : component.errors().constFirst().toString()));
    QObject *menu = component.create();
    QVERIFY(menu);

    QVariant x;
    QVERIFY(QMetaObject::invokeMethod(menu, "cascadeXFor", Q_RETURN_ARG(QVariant, x),
                                      Q_ARG(QVariant, 300), Q_ARG(QVariant, 220),
                                      Q_ARG(QVariant, 220), Q_ARG(QVariant, 800)));
    QCOMPARE(x.toInt(), 516);
    QVERIFY(QMetaObject::invokeMethod(menu, "cascadeXFor", Q_RETURN_ARG(QVariant, x),
                                      Q_ARG(QVariant, 500), Q_ARG(QVariant, 220),
                                      Q_ARG(QVariant, 220), Q_ARG(QVariant, 800)));
    QCOMPARE(x.toInt(), 284);

    QVariant y;
    QVERIFY(QMetaObject::invokeMethod(menu, "cascadeYFor", Q_RETURN_ARG(QVariant, y),
                                      Q_ARG(QVariant, 500), Q_ARG(QVariant, 32),
                                      Q_ARG(QVariant, 180), Q_ARG(QVariant, 600)));
    QCOMPARE(y.toInt(), 420);
    delete menu;
}

void BarQmlSmokeTest::popupSurfaceUsesProductionClampAndClosingLifecycle()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("Popup surface is not ready")
                 : component.errors().constFirst().toString()));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("floating")},
        {QStringLiteral("outputWidth"), 100},
        {QStringLiteral("outputHeight"), 300},
    });
    QVERIFY(overlay != nullptr);
    popup.open(BarPopupController::PopupKind::AstreaMenu, 96);
    QObject *menu = overlay->findChild<QObject *>(QStringLiteral("astreaMenu"));
    QVERIFY(menu != nullptr);
    QCOMPARE(overlay->property("hiddenScale").toReal(), 0.94);
    QCOMPARE(overlay->property("enterDuration").toInt(), 280);
    QCOMPARE(overlay->property("exitDuration").toInt(), 220);
    QCOMPARE(menu->property("cardPadding").toInt(), 12);
    QCOMPARE(menu->property("contentSpacing").toInt(), 4);
    QCOMPARE(menu->property("radius").toReal(), 14.0);
    QCOMPARE(menu->property("backgroundColor").value<QColor>(),
             QColor::fromRgbF(0, 0, 0, 0.06));
    QCOMPARE(menu->property("borderColor").value<QColor>(),
             QColor::fromRgbF(1, 1, 1, 0.14));
    QObject *enter = overlay->findChild<QObject *>(QStringLiteral("popupEnter"));
    QObject *exit = overlay->findChild<QObject *>(QStringLiteral("popupExit"));
    QVERIFY(enter != nullptr);
    QVERIFY(exit != nullptr);
    QCOMPARE(enter->property("duration").toInt(), 280);
    QCOMPARE(exit->property("duration").toInt(), 220);

    QCoreApplication::processEvents();
    QCOMPARE(menu->property("width").toInt(), metrics.popupWidth(100, 200));
    QCOMPARE(menu->property("x").toInt(), metrics.popupX(100, menu->property("width").toInt(), 96));

    popup.close();
    QCoreApplication::processEvents();
    QVERIFY(popup.closing());
    QVERIFY(popup.surfaceRequired());
    QVERIFY(menu->property("visible").toBool());
    QTRY_VERIFY(!popup.surfaceRequired());
    QTRY_VERIFY(!overlay->findChild<QObject *>(QStringLiteral("astreaMenu")));
    delete overlay;
}

void BarQmlSmokeTest::popupEntersAndCompletesAnimation()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("floating")},
        {QStringLiteral("outputWidth"), 1200},
        {QStringLiteral("outputHeight"), 700},
    });
    QVERIFY(overlay != nullptr);
    QVERIFY(overlay->findChild<QObject *>(QStringLiteral("clockPopup")) == nullptr);
    popup.open(BarPopupController::PopupKind::AstreaMenu, 600);
    QObject *menu = overlay->findChild<QObject *>(QStringLiteral("astreaMenu"));
    QVERIFY(menu != nullptr);

    QCoreApplication::processEvents();
    QVERIFY(menu->property("visible").toBool());
    QVERIFY(menu->property("opacity").toReal() < 1.0);
    QVERIFY(menu->property("scale").toReal() < 1.0);
    QTRY_VERIFY_WITH_TIMEOUT(menu->property("opacity").toReal() > 0.99, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(menu->property("scale").toReal() > 0.99, 1000);
    QVERIFY(popup.isOpen());
    delete overlay;
}

void BarQmlSmokeTest::popupReopenCancelsExitAnimation()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("floating")},
    });
    QVERIFY(overlay != nullptr);
    popup.open(BarPopupController::PopupKind::AstreaMenu, 500);
    QTest::qWait(40);
    popup.close();
    QCoreApplication::processEvents();
    QVERIFY(popup.closing());
    popup.open(BarPopupController::PopupKind::AstreaMenu, 520);
    QCoreApplication::processEvents();
    QVERIFY(popup.isOpen());
    QVERIFY(!popup.closing());
    QTest::qWait(300);
    QVERIFY(popup.surfaceRequired());
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::AstreaMenu);
    QCOMPARE(popup.anchorX(), 520);
    delete overlay;
}

void BarQmlSmokeTest::popupKindSwitchCancelsPreviousExit()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("floating")},
    });
    QVERIFY(overlay != nullptr);
    QVERIFY(!overlay->findChild<QObject *>(QStringLiteral("astreaMenu")));
    QVERIFY(!overlay->findChild<QObject *>(QStringLiteral("volumePopup")));
    popup.open(BarPopupController::PopupKind::AstreaMenu, 500);
    QTest::qWait(40);
    popup.close();
    QCoreApplication::processEvents();
    QVERIFY(overlay->findChild<QObject *>(QStringLiteral("astreaMenu")));
    popup.open(BarPopupController::PopupKind::Volume, 120);
    QCoreApplication::processEvents();
    QTest::qWait(300);
    QVERIFY(popup.surfaceRequired());
    QVERIFY(popup.isOpen());
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::Volume);
    QCOMPARE(popup.anchorX(), 120);
    QVERIFY(!overlay->findChild<QObject *>(QStringLiteral("astreaMenu")));
    QVERIFY(overlay->findChild<QObject *>(QStringLiteral("volumePopup")));
    delete overlay;
}

void BarQmlSmokeTest::floatingPopupBlurShrinksWithTheExit()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("floating")},
        {QStringLiteral("outputWidth"), 1200},
        {QStringLiteral("outputHeight"), 700},
    });
    QVERIFY(overlay != nullptr);
    popup.open(BarPopupController::PopupKind::AstreaMenu, 600);
    auto *menu = overlay->findChild<QQuickItem *>(QStringLiteral("astreaMenu"));
    auto *proxy = overlay->findChild<QQuickItem *>(QStringLiteral("popupBlurProxy"));
    QVERIFY(menu && proxy);

    QTRY_VERIFY_WITH_TIMEOUT(overlay->property("presentation").toReal() > 0.999
                                 && !overlay->findChild<QObject *>(QStringLiteral("popupEnter"))
                                         ->property("running").toBool(), 1000);
    QCOMPARE(menu->y(), qreal(metrics.popupTop()));
    QVERIFY(qAbs(proxy->height() - menu->height()) < 0.5);

    popup.close();
    QTest::qWait(overlay->property("exitDuration").toInt() / 2);
    QVERIFY(popup.closing());
    // Mid-exit the blur covers only part of the card instead of staying whole.
    QVERIFY(proxy->height() < menu->height() * 0.9);
    QVERIFY(proxy->height() > 0);
    QVERIFY(menu->opacity() < 0.9);
    QTRY_VERIFY_WITH_TIMEOUT(!popup.surfaceRequired(), 1000);
    delete overlay;
}

void BarQmlSmokeTest::attachedPopupSlidesOutFromUnderTheBar()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("attached")},
        {QStringLiteral("outputWidth"), 1200},
        {QStringLiteral("outputHeight"), 700},
    });
    QVERIFY(overlay != nullptr);
    popup.open(BarPopupController::PopupKind::AstreaMenu, 600);
    auto *menu = overlay->findChild<QQuickItem *>(QStringLiteral("astreaMenu"));
    auto *frame = overlay->findChild<QQuickItem *>(QStringLiteral("popupFrame"));
    auto *proxy = overlay->findChild<QQuickItem *>(QStringLiteral("popupBlurProxy"));
    auto *strip = overlay->findChild<QQuickItem *>(QStringLiteral("popupBlurTopStrip"));
    QVERIFY(menu && frame && proxy && strip);
    const int barBottom = metrics.topMargin() + metrics.pillHeight();
    QCOMPARE(frame->y(), qreal(barBottom));
    QVERIFY(frame->clip());
    QCOMPARE(menu->property("topLeftRadius").toReal(), 0.0);
    QCOMPARE(menu->property("bottomLeftRadius").toReal(), menu->property("radius").toReal());

    QCoreApplication::processEvents();
    QVERIFY(menu->y() < 0);
    QCOMPARE(menu->scale(), 1.0);
    QTRY_VERIFY_WITH_TIMEOUT(qAbs(menu->y()) < 0.01
                                 && overlay->property("presentation").toReal() > 0.999, 1000);
    QCOMPARE(proxy->y(), qreal(barBottom));
    QVERIFY(qAbs(proxy->height() - menu->height()) < 0.5);
    QVERIFY(strip->isVisible());

    // The preference toggles the presentation without replacing the panel.
    overlay->setProperty("popupStyle", QStringLiteral("floating"));
    QCOMPARE(frame->y(), 0.0);
    QVERIFY(!frame->clip());
    QVERIFY(menu->property("topLeftRadius").toReal() > 0.0);
    overlay->setProperty("popupStyle", QStringLiteral("attached"));

    popup.close();
    QTest::qWait(overlay->property("exitDuration").toInt() / 2);
    QVERIFY(popup.closing());
    QVERIFY(menu->y() < -1);
    QVERIFY(proxy->height() < menu->height());
    QTRY_VERIFY_WITH_TIMEOUT(!popup.surfaceRequired(), 1000);

    delete overlay;
}

void BarQmlSmokeTest::topbarPreferencesPersistAndFollowExternalEdits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("AstreaOS/topbar.json"));

    TopbarPreferences writer;
    writer.setConfigPath(path);
    QCOMPARE(writer.popupStyle(), QStringLiteral("floating"));
    QVERIFY(!writer.attached());
    TopbarPreferences reader;
    QSignalSpy spy(&reader, &TopbarPreferences::popupStyleChanged);
    reader.setConfigPath(path);

    writer.setPopupStyle(QStringLiteral("attached"));
    QVERIFY(writer.attached());
    QVERIFY(QFileInfo::exists(path));

    QTRY_COMPARE_WITH_TIMEOUT(reader.popupStyle(), QStringLiteral("attached"), 2000);

    writer.setPopupStyle(QStringLiteral("floating"));
    QTRY_COMPARE_WITH_TIMEOUT(reader.popupStyle(), QStringLiteral("floating"), 2000);

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(R"({"popupStyle": "Attached", "other": 1})");
    file.close();
    QTRY_COMPARE_WITH_TIMEOUT(reader.popupStyle(), QStringLiteral("attached"), 2000);

    writer.reload();
    writer.setPopupStyle(QStringLiteral("bogus"));
    QCOMPARE(writer.popupStyle(), QStringLiteral("floating"));
    writer.setMicrophoneColor(QStringLiteral("#2c89e8"));
    writer.setMicrophoneAlwaysVisible(true);
    QTRY_COMPARE(reader.microphoneColor(), QStringLiteral("#2c89e8"));
    QTRY_VERIFY(reader.microphoneAlwaysVisible());
    QCOMPARE(reader.popupStyle(), QStringLiteral("floating"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().contains("\"other\""));
}

void BarQmlSmokeTest::clockUsesReferenceHorizontalStructure()
{
    QQmlEngine engine;
    BarClockService clock;
    clock.start();
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")));
    QObject *status = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(new BarLayoutMetrics(&engine))},
        {QStringLiteral("clockService"), QVariant::fromValue(&clock)},
        {QStringLiteral("outputWidth"), 800},
        {QStringLiteral("launcherWidth"), 80},
    });
    QVERIFY(status != nullptr);
    QObject *clockObject = status->findChild<QObject *>(QStringLiteral("clock"));
    QObject *clockButton = status->findChild<QObject *>(QStringLiteral("clockButton"));
    QObject *date = status->findChild<QObject *>(QStringLiteral("clockDate"));
    QObject *separator = status->findChild<QObject *>(QStringLiteral("clockSeparator"));
    QObject *time = status->findChild<QObject *>(QStringLiteral("clockTime"));
    QObject *row = status->findChild<QObject *>(QStringLiteral("clockRow"));
    QVERIFY(clockObject != nullptr);
    QVERIFY(clockButton != nullptr);
    QVERIFY(date != nullptr);
    QVERIFY(separator != nullptr);
    QVERIFY(time != nullptr);
    QVERIFY(row != nullptr);
    QCOMPARE(separator->property("width").toInt(), 1);
    QVERIFY(separator->property("height").toInt() > separator->property("width").toInt());
    QCOMPARE(date->property("y").toInt(), time->property("y").toInt());
    QCOMPARE(row->property("spacing").toInt(), 0);
    QCOMPARE(clockObject->property("height").toInt(), 36);
    QVERIFY(!clockButton->property("interactive").toBool());
    QCOMPARE(date->property("width").toReal() - date->property("implicitWidth").toReal(), 8.0);
    QCOMPARE(time->property("width").toReal() - time->property("implicitWidth").toReal(), 16.0);
    QCOMPARE(QQmlProperty(date, QStringLiteral("font.family")).read().toString(),
             QStringLiteral("Inter"));
    QCOMPARE(QQmlProperty(date, QStringLiteral("font.weight")).read().toInt(),
             static_cast<int>(QFont::Normal));
    QCOMPARE(QQmlProperty(time, QStringLiteral("font.weight")).read().toInt(),
             static_cast<int>(QFont::Normal));
    QVERIFY(clockObject->property("implicitWidth").toInt()
            > clockObject->property("implicitHeight").toInt());
    BarController bar(nullptr, nullptr);
    QSignalSpy historyRequested(&bar, &BarController::notificationHistoryRequested);
    status->setProperty("barController", QVariant::fromValue(&bar));
    bar.setNotificationHistoryAvailable(true);
    QVERIFY(clockButton->property("interactive").toBool());

    auto *statusWindow = qobject_cast<QQuickWindow *>(status);
    auto *clockItem = qobject_cast<QQuickItem *>(clockObject);
    QVERIFY(statusWindow && clockItem);
    statusWindow->show();
    QTest::qWait(20);
    const QPointF point = clockItem->mapToItem(statusWindow->contentItem(),
        QPointF(clockItem->width() / 2, clockItem->height() / 2));
    QTest::mouseClick(statusWindow, Qt::LeftButton, Qt::NoModifier, point.toPoint());
    QCOMPARE(historyRequested.size(), 1);
    QCOMPARE(qvariant_cast<QWindow *>(historyRequested.first().first()), statusWindow);
    delete status;
}

void BarQmlSmokeTest::barPaletteFollowsSharedThemeState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ThemeController controller(directory.filePath(QStringLiteral("missing-theme.json")));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &controller);
    QQmlComponent component(&engine,
                            QUrl(QStringLiteral(
                                "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/ShellBarTheme.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("ShellBarTheme is not ready")
                 : component.errors().constFirst().toString()));
    QObject *theme = component.create();
    QVERIFY(theme != nullptr);
    controller.setShellStyle(0);
    QCoreApplication::processEvents();

    const QColor darkDefault = theme->property("shellTextMain").value<QColor>();
    const QColor darkSurface = theme->property("shellSurface").value<QColor>();
    QVERIFY(!theme->property("isLight").toBool());
    QVERIFY(theme->property("isTransparent").toBool());

    controller.setThemeMode(1);
    QCoreApplication::processEvents();
    QVERIFY(theme->property("isLight").toBool());
    QVERIFY(theme->property("shellTextMain").value<QColor>() != darkDefault);

    controller.setShellStyle(2);
    QCoreApplication::processEvents();
    QVERIFY(theme->property("isFrosted").toBool());
    QVERIFY(theme->property("shellSurface").value<QColor>() != darkSurface);

    controller.setThemeMode(0);
    controller.setAccentHex(QStringLiteral("#30d158"));
    QCoreApplication::processEvents();
    QCOMPARE(theme->property("shellIconAccent").value<QColor>(), QColor(QStringLiteral("#30d158")));
    delete theme;
}

void BarQmlSmokeTest::launcherAndStatusUsePerIndicatorHitTargets()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    WorkspaceModel workspaceModel;
    workspaceModel.replaceWorkspaces({
        {QStringLiteral("1"), true, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
    });

    QQmlComponent launcherComponent(
        &engine, QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/LauncherSurface.qml")));
    QObject *launcher = launcherComponent.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&workspaceModel)},
    });
    QVERIFY(launcher != nullptr);
    QObject *launcherPill = launcher->findChild<QObject *>(QStringLiteral("launcherPill"));
    QObject *logoButton = launcher->findChild<QObject *>(QStringLiteral("logoButton"));
    QVERIFY(launcherPill != nullptr);
    QVERIFY(logoButton != nullptr);
    QVERIFY(!launcherPill->property("interactive").toBool());
    QVERIFY(logoButton->property("interactive").toBool());
    QCOMPARE(logoButton->property("fixedWidth").toInt(), 28);
    QCOMPARE(logoButton->property("width").toInt(), 28);
    QCOMPARE(logoButton->property("height").toInt(), 28);
    QObject *logoImage = launcher->findChild<QObject *>(QStringLiteral("logoImage"));
    QVERIFY(logoImage != nullptr);
    QCOMPARE(logoImage->property("width").toInt(), 18);
    QCOMPARE(logoImage->property("height").toInt(), 18);
    QCOMPARE(logoImage->property("opacity").toReal(), 0.80);

    auto *launcherWindow = qobject_cast<QQuickWindow *>(launcher);
    QVERIFY(launcherWindow != nullptr);
    launcherWindow->show();
    QTest::qWait(20);
    QTest::mouseClick(launcherWindow, Qt::LeftButton, Qt::NoModifier,
                      QPoint(qMax(0, launcherWindow->width() - 4), launcherWindow->height() / 2));
    QCoreApplication::processEvents();
    QVERIFY(!popup.isOpen());
    const QPointF logoPoint = qobject_cast<QQuickItem *>(logoButton)->mapToItem(
        launcherWindow->contentItem(), QPointF(logoButton->property("width").toReal() / 2,
                                               logoButton->property("height").toReal() / 2));
    QTest::mouseClick(launcherWindow, Qt::LeftButton, Qt::NoModifier, logoPoint.toPoint());
    QTRY_VERIFY_WITH_TIMEOUT(popup.isOpen(), 500);
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::AstreaMenu);
    popup.clearForOutput();

    QQmlComponent statusComponent(
        &engine, QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")));
    QObject *status = statusComponent.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&workspaceModel)},
        {QStringLiteral("outputWidth"), 1200},
        {QStringLiteral("launcherWidth"), 120},
    });
    QVERIFY(status != nullptr);
    QObject *statusPill = status->findChild<QObject *>(QStringLiteral("statusPill"));
    QVERIFY(statusPill != nullptr);
    QVERIFY(!statusPill->property("interactive").toBool());
    for (const QString &name : {QStringLiteral("networkIndicator"),
                                QStringLiteral("bluetoothIndicator"),
                                QStringLiteral("volumeIndicator"),
                                QStringLiteral("clock")}) {
        QObject *indicator = status->findChild<QObject *>(name);
        QVERIFY2(indicator != nullptr, qPrintable(name));
        if (name == QStringLiteral("clock"))
            continue;
        QVERIFY2(indicator->property("interactive").toBool(), qPrintable(name));
    }

    QObject *networkIndicator = status->findChild<QObject *>(QStringLiteral("networkIndicator"));
    QVERIFY(networkIndicator != nullptr);
    auto *statusWindow = qobject_cast<QQuickWindow *>(status);
    QVERIFY(statusWindow != nullptr);
    statusWindow->show();
    QTest::qWait(20);
    auto *clockItem = qobject_cast<QQuickItem *>(status->findChild<QObject *>(QStringLiteral("clock")));
    QVERIFY(clockItem != nullptr);
    const QPointF clockPoint = clockItem->mapToItem(
        statusWindow->contentItem(), QPointF(clockItem->width() / 2, clockItem->height() / 2));
    QTest::mouseClick(statusWindow, Qt::LeftButton, Qt::NoModifier, clockPoint.toPoint());
    QCoreApplication::processEvents();
    QVERIFY(!popup.isOpen());
    const auto clickIndicator = [statusWindow](QObject *object) {
        auto *item = qobject_cast<QQuickItem *>(object);
        QVERIFY(item != nullptr);
        const QPointF point = item->mapToItem(
            statusWindow->contentItem(), QPointF(item->width() / 2, item->height() / 2));
        QTest::mouseClick(statusWindow, Qt::LeftButton, Qt::NoModifier, point.toPoint());
        QCoreApplication::processEvents();
    };
    clickIndicator(networkIndicator);
    QTRY_COMPARE_WITH_TIMEOUT(popup.kind(), BarPopupController::PopupKind::Network, 500);
    QVERIFY(networkIndicator->property("active").toBool());
    popup.close();
    QCoreApplication::processEvents();
    QVERIFY(networkIndicator->property("active").toBool());
    popup.completeClose();
    clickIndicator(status->findChild<QObject *>(QStringLiteral("bluetoothIndicator")));
    QTRY_COMPARE_WITH_TIMEOUT(popup.kind(), BarPopupController::PopupKind::Bluetooth, 500);
    popup.completeClose();
    clickIndicator(status->findChild<QObject *>(QStringLiteral("volumeIndicator")));
    QTRY_COMPARE_WITH_TIMEOUT(popup.kind(), BarPopupController::PopupKind::Volume, 500);
    popup.clearForOutput();

    delete status;
    delete launcher;
}

void BarQmlSmokeTest::indicatorGlyphsMatchReferenceStates()
{
    QQmlEngine engine;
    FakeAudioService audio;
    FakeNetworkService network;
    FakeBluetoothService bluetooth;

    QQmlComponent networkComponent(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/indicators/NetworkIndicator.qml")));
    QObject *networkIndicator = networkComponent.createWithInitialProperties({
        {QStringLiteral("networkService"), QVariant::fromValue(&network)},
    });
    QVERIFY(networkIndicator != nullptr);
    QObject *networkIcon = networkIndicator->findChild<QObject *>(QStringLiteral("networkIcon"));
    QVERIFY(networkIcon != nullptr);
    QCOMPARE(networkIcon->property("text").toString(), QStringLiteral("󰖩"));
    QVERIFY(networkIndicator->findChild<QObject *>(QStringLiteral("networkLabel")) == nullptr);
    network.setState(false, false, 0, {});
    QCoreApplication::processEvents();
    QCOMPARE(networkIcon->property("text").toString(), QStringLiteral("󰖪"));
    network.setState(true, true, 2, QStringLiteral("Ethernet"));
    QCoreApplication::processEvents();
    QCOMPARE(networkIcon->property("text").toString(), QStringLiteral("󰈀"));

    QQmlComponent bluetoothComponent(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/indicators/BluetoothIndicator.qml")));
    QObject *bluetoothIndicator = bluetoothComponent.createWithInitialProperties({
        {QStringLiteral("bluetoothService"), QVariant::fromValue(&bluetooth)},
    });
    QVERIFY(bluetoothIndicator != nullptr);
    QObject *bluetoothIcon = bluetoothIndicator->findChild<QObject *>(QStringLiteral("bluetoothIcon"));
    QObject *scanPulse = bluetoothIndicator->findChild<QObject *>(QStringLiteral("scanPulse"));
    QVERIFY(bluetoothIcon != nullptr);
    QVERIFY(scanPulse != nullptr);
    QCOMPARE(scanPulse->property("width").toReal(), 16.0);
    QCOMPARE(scanPulse->property("height").toReal(), 16.0);
    QCOMPARE(QQmlProperty(scanPulse, QStringLiteral("border.width")).read().toReal(), 1.5);
    QCOMPARE(bluetoothIndicator->property("scanPulseAnimationDuration").toInt(), 900);
    QCOMPARE(bluetoothIndicator->property("scanPulseScaleEasing").toInt(), 6);
    bluetooth.setState(false, false, false, 0, false);
    QCoreApplication::processEvents();
    QCOMPARE(bluetoothIcon->property("text").toString(), QStringLiteral("󰂲"));
    bluetooth.setState(true, true, true, 1, true);
    QCoreApplication::processEvents();
    QCOMPARE(bluetoothIcon->property("text").toString(), QStringLiteral("󰂯"));
    QVERIFY(scanPulse->property("visible").toBool());

    QQmlComponent volumeComponent(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/indicators/VolumeIndicator.qml")));
    QObject *volumeIndicator = volumeComponent.createWithInitialProperties({
        {QStringLiteral("audioService"), QVariant::fromValue(&audio)},
    });
    QVERIFY(volumeIndicator != nullptr);
    QObject *volumeIcon = volumeIndicator->findChild<QObject *>(QStringLiteral("volumeIcon"));
    QObject *appleVolume = volumeIndicator->findChild<QObject *>(QStringLiteral("volumeAppleIcon"));
    QVERIFY(volumeIcon != nullptr);
    QVERIFY(appleVolume != nullptr);
    QCOMPARE(appleVolume->property("width").toDouble(), 16.0);
    QCOMPARE(appleVolume->property("height").toDouble(), 16.0);
    for (const QString &name : {QStringLiteral("volumeSpeakerBase"),
                                QStringLiteral("volumeNearWave"),
                                QStringLiteral("volumeMiddleWave"),
                                QStringLiteral("volumeFarWave"),
                                QStringLiteral("volumeMuteSlash")}) {
        auto *layer = appleVolume->findChild<QObject *>(name);
        QVERIFY2(layer != nullptr, qPrintable(name));
        QCOMPARE(layer->property("width").toDouble(), 16.0);
        QCOMPARE(layer->property("height").toDouble(), 16.0);
    }

    // The speaker silhouette remains stationary; independent rings animate
    // at 1-33%, 34-66%, and 67%+. Muting crossfades to sfSpeakerSlash.
    const auto expectAppleVolumeIcon = [&audio, appleVolume](int percent,
                                       const QString &expectedKey, int expectedWaves) {
        audio.setVolumeForTest(percent);
        QCoreApplication::processEvents();
        QCOMPARE(appleVolume->property("iconKey").toString(), expectedKey);
        QCOMPARE(appleVolume->property("waveCount").toInt(), expectedWaves);
        QCOMPARE(appleVolume->property("width").toDouble(), 16.0);
    };
    expectAppleVolumeIcon(0, QStringLiteral("volume-muted"), 0);
    expectAppleVolumeIcon(1, QStringLiteral("volume-low"), 1);
    expectAppleVolumeIcon(33, QStringLiteral("volume-low"), 1);
    expectAppleVolumeIcon(34, QStringLiteral("volume-high"), 2);
    expectAppleVolumeIcon(66, QStringLiteral("volume-high"), 2);
    expectAppleVolumeIcon(67, QStringLiteral("volume-high"), 3);
    expectAppleVolumeIcon(100, QStringLiteral("volume-high"), 3);
    expectAppleVolumeIcon(150, QStringLiteral("volume-high"), 3);
    audio.setVolumeForTest(0);
    QCoreApplication::processEvents();
    QCOMPARE(volumeIcon->property("text").toString(), QStringLiteral("󰝟"));
    audio.setVolumeForTest(50);
    QCoreApplication::processEvents();
    QCOMPARE(volumeIcon->property("text").toString(), QStringLiteral("󰖀"));
    audio.setVolumeForTest(90);
    QCoreApplication::processEvents();
    QCOMPARE(volumeIcon->property("text").toString(), QStringLiteral("󰕾"));
    audio.setMuted(true);
    QCoreApplication::processEvents();
    QCOMPARE(volumeIcon->property("text").toString(), QStringLiteral("󰝟"));
    QCOMPARE(appleVolume->property("iconKey").toString(), QStringLiteral("volume-muted"));
    QCOMPARE(appleVolume->property("waveCount").toInt(), 0);
    audio.setMuted(false);
    QCoreApplication::processEvents();
    QCOMPARE(appleVolume->property("waveCount").toInt(), 3);

    delete volumeIndicator;
    delete bluetoothIndicator;
    delete networkIndicator;
}

void BarQmlSmokeTest::bluetoothIndicatorCentersGlyphInVisualContainer()
{
    QQmlEngine engine;
    FakeBluetoothService bluetooth;
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/indicators/BluetoothIndicator.qml")));
    auto *indicator = qobject_cast<QQuickItem *>(component.createWithInitialProperties({
        {QStringLiteral("bluetoothService"), QVariant::fromValue(&bluetooth)},
    }));
    QVERIFY(indicator != nullptr);

    QQuickWindow window;
    window.resize(120, 50);
    indicator->setParentItem(window.contentItem());
    indicator->setWidth(28);
    indicator->setHeight(34);
    window.show();
    QTest::qWait(20);

    auto *visual = qobject_cast<QQuickItem *>(indicator->findChild<QObject *>(
        QStringLiteral("bluetoothVisual")));
    auto *icon = qobject_cast<QQuickItem *>(indicator->findChild<QObject *>(
        QStringLiteral("bluetoothIcon")));
    QVERIFY(visual != nullptr);
    QVERIFY(icon != nullptr);
    QCOMPARE(visual->width(), 16.0);
    QCOMPARE(visual->height(), 16.0);
    const QPointF visualCenter = visual->mapToItem(
        indicator, QPointF(visual->width() / 2.0, visual->height() / 2.0));
    const QPointF iconCenter = icon->mapToItem(
        indicator, QPointF(icon->width() / 2.0, icon->height() / 2.0));
    const qreal visualCenterX = visualCenter.x();
    const qreal visualCenterY = visualCenter.y();
    const qreal iconCenterX = iconCenter.x();
    const qreal iconCenterY = iconCenter.y();
    QVERIFY(QQmlProperty(icon, QStringLiteral("anchors.centerIn")).isValid());
    QVERIFY(qAbs(iconCenterX - visualCenterX) < 0.25);
    QVERIFY(qAbs(iconCenterY - visualCenterY) < 0.01);

    delete indicator;
}

void BarQmlSmokeTest::volumeSliderAnimatesProgrammaticChangesOnly()
{
    QQmlEngine engine;
    FakeAudioService audio;
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/popups/VolumePopup.qml")));
    auto *popup = qobject_cast<QQuickItem *>(component.createWithInitialProperties({
        {QStringLiteral("audioService"), QVariant::fromValue(&audio)},
    }));
    QVERIFY(popup != nullptr);
    auto *slider = qobject_cast<QQuickItem *>(popup->findChild<QObject *>(
        QStringLiteral("volumeSlider")));
    auto *sliderMouse = qobject_cast<QQuickItem *>(popup->findChild<QObject *>(
        QStringLiteral("volumeSliderMouse")));
    auto *thumb = qobject_cast<QQuickItem *>(popup->findChild<QObject *>(
        QStringLiteral("volumeThumb")));
    QObject *thumbBehavior = popup->findChild<QObject *>(
        QStringLiteral("volumeThumbXBehavior"));
    QVERIFY(slider != nullptr);
    QVERIFY(sliderMouse != nullptr);
    QVERIFY(thumb != nullptr);
    QVERIFY(thumbBehavior != nullptr);

    QQuickWindow window;
    window.resize(340, 120);
    popup->setParentItem(window.contentItem());
    popup->setWidth(300);
    popup->setHeight(popup->implicitHeight());
    window.show();
    QTest::qWait(20);

    const qreal oldX = thumb->x();
    audio.setVolumeForTest(75.0);
    QCoreApplication::processEvents();
    QTRY_VERIFY_WITH_TIMEOUT(thumb->x() != oldX, 500);
    QVERIFY(thumbBehavior->property("enabled").toBool());

    const QPointF sliderPoint = sliderMouse->mapToItem(
        window.contentItem(), QPointF(sliderMouse->width() / 2.0,
                                      sliderMouse->height() / 2.0));
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, sliderPoint.toPoint());
    QCoreApplication::processEvents();
    QVERIFY(!thumbBehavior->property("enabled").toBool());
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, sliderPoint.toPoint());

    delete popup;
}

void BarQmlSmokeTest::networkPopupProjectsOneCoherentConnectionState()
{
    QQmlEngine engine;
    FakeNetworkService network;
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/popups/NetworkPopup.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("NetworkPopup is not ready")
                 : component.errors().constFirst().toString()));
    QObject *popup = component.createWithInitialProperties({
        {QStringLiteral("networkService"), QVariant::fromValue(&network)},
    });
    QVERIFY(popup != nullptr);

    QObject *header = popup->findChild<QObject *>(QStringLiteral("networkPopupHeader"));
    QVERIFY(header != nullptr);
    auto state = [popup] { return popup->property("connectionState").toInt(); };
    auto title = [popup] { return popup->property("connectionTitle").toString(); };
    auto icon = [header] { return header->property("icon").toString(); };

    network.setAvailable(false);
    QCoreApplication::processEvents();
    QCOMPARE(state(), 0);
    QCOMPARE(title(), QStringLiteral("Network"));
    QCOMPARE(icon(), QStringLiteral("󰖪"));

    network.setAvailable(true);
    network.setState(false, true, 0, {});
    QCoreApplication::processEvents();
    QCOMPARE(state(), 1);
    QCOMPARE(title(), QStringLiteral("Network"));
    QCOMPARE(icon(), QStringLiteral("󰖪"));

    network.setState(true, true, 1, QStringLiteral("Office Wi-Fi"));
    QCoreApplication::processEvents();
    QCOMPARE(state(), 2);
    QCOMPARE(title(), QStringLiteral("Office Wi-Fi"));
    QCOMPARE(icon(), QStringLiteral("󰖩"));

    network.setState(true, false, 2, QStringLiteral("Ethernet"));
    QCoreApplication::processEvents();
    QCOMPARE(state(), 3);
    QCOMPARE(icon(), QStringLiteral("󰈀"));

    network.setState(true, false, 3, QStringLiteral("VPN"));
    QCoreApplication::processEvents();
    QCOMPARE(state(), 4);
    QCOMPARE(title(), QStringLiteral("VPN"));
    QVERIFY(icon() != QStringLiteral("󰈀"));

    delete popup;
}

void BarQmlSmokeTest::menuItemMatchesReferenceRightPadding()
{
    QQmlEngine engine;
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/MenuItem.qml")));
    QObject *item = component.createWithInitialProperties({
        {QStringLiteral("icon"), QStringLiteral("󰍉")},
        {QStringLiteral("text"), QStringLiteral("A long menu item that must elide")},
    });
    QVERIFY(item != nullptr);
    item->setProperty("width", 240);
    item->setProperty("enabled", false);
    QCoreApplication::processEvents();

    QObject *row = item->findChild<QObject *>(QStringLiteral("menuItemRow"));
    QObject *iconSlot = item->findChild<QObject *>(QStringLiteral("menuItemIconSlot"));
    QObject *text = item->findChild<QObject *>(QStringLiteral("menuItemText"));
    QVERIFY(row != nullptr);
    QVERIFY(iconSlot != nullptr);
    QVERIFY(text != nullptr);
    QCOMPARE(row->property("x").toReal(), 12.0);
    QVERIFY(iconSlot->property("width").toReal() > 0.0);
    QCOMPARE(text->property("width").toReal(),
             row->property("width").toReal() - text->property("x").toReal() - 12.0);
    QCOMPARE(text->property("elide").toInt(), static_cast<int>(Qt::ElideRight));

    item->setProperty("icon", QString());
    item->setProperty("text", QStringLiteral("Short"));
    QCoreApplication::processEvents();
    QCOMPARE(iconSlot->property("width").toReal(), 0.0);
    QCOMPARE(text->property("width").toReal(),
             row->property("width").toReal() - text->property("x").toReal() - 12.0);
    QVERIFY(!item->property("enabled").toBool());
    delete item;
}

void BarQmlSmokeTest::bluetoothPopupOrganizesPairedAndAvailableDevices()
{
    QQmlEngine engine;
    FakeBluetoothService bluetooth;
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/popups/BluetoothPopup.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("BluetoothPopup is not ready")
                 : component.errors().constFirst().toString()));
    QObject *popup = component.createWithInitialProperties({
        {QStringLiteral("bluetoothService"), QVariant::fromValue(&bluetooth)},
    });
    QVERIFY(popup != nullptr);
    QObject *pairedSection = popup->findChild<QObject *>(QStringLiteral("pairedSection"));
    QObject *availableSection = popup->findChild<QObject *>(QStringLiteral("availableSection"));
    QObject *separator = popup->findChild<QObject *>(QStringLiteral("deviceScanSeparator"));
    QObject *scanAction = popup->findChild<QObject *>(QStringLiteral("scanAction"));
    QVERIFY(pairedSection != nullptr);
    QVERIFY(availableSection != nullptr);
    QVERIFY(separator != nullptr);
    QVERIFY(scanAction != nullptr);

    using Device = FakeBluetoothDeviceModel::Device;
    bluetooth.setDevices({});
    QCoreApplication::processEvents();
    QVERIFY(!pairedSection->property("visible").toBool());
    QVERIFY(!availableSection->property("visible").toBool());

    bluetooth.setDevices({Device{QStringLiteral("headphones"), QStringLiteral("/paired"),
                                 QStringLiteral("Headphones"), true, false, -42, 80}});
    QTRY_VERIFY_WITH_TIMEOUT(pairedSection->property("visible").toBool(), 500);
    QVERIFY(!availableSection->property("visible").toBool());
    QVERIFY(separator->property("visible").toBool());

    bluetooth.setDevices({Device{QStringLiteral("keyboard"), QStringLiteral("/available"),
                                 QStringLiteral("Keyboard"), false, false, -60, -1}});
    QTRY_VERIFY_WITH_TIMEOUT(availableSection->property("visible").toBool(), 500);
    QVERIFY(!pairedSection->property("visible").toBool());
    auto *availableRows = qobject_cast<QQuickItem *>(popup->findChild<QObject *>(
        QStringLiteral("availableRows")));
    QVERIFY(availableRows != nullptr);
    QQuickItem *availableRow = nullptr;
    for (QQuickItem *child : availableRows->childItems()) {
        if (child->objectName() == QStringLiteral("availableDeviceRow")) {
            availableRow = child;
            break;
        }
    }
    QVERIFY(availableRow != nullptr);
    QObject *availableMouse = availableRow->findChild<QObject *>(QStringLiteral("deviceMouse"));
    QVERIFY(availableMouse != nullptr);
    QVERIFY(!availableMouse->property("enabled").toBool());
    QVERIFY(popup->findChild<QObject *>(QStringLiteral("pairButton")) == nullptr);

    bluetooth.setDevices({
        Device{QStringLiteral("headphones"), QStringLiteral("/paired"),
               QStringLiteral("Headphones"), true, true, -42, 80},
        Device{QStringLiteral("keyboard"), QStringLiteral("/available"),
               QStringLiteral("Keyboard"), false, false, -60, -1},
    });
    QTRY_VERIFY_WITH_TIMEOUT(pairedSection->property("visible").toBool(), 500);
    QTRY_VERIFY_WITH_TIMEOUT(availableSection->property("visible").toBool(), 500);

    bluetooth.setState(true, true, true, 1, false);
    QCoreApplication::processEvents();
    QCOMPARE(QQmlProperty(scanAction, QStringLiteral("border.width")).read().toInt(), 0);
    bluetooth.setState(true, true, true, 1, true);
    QTRY_VERIFY_WITH_TIMEOUT(popup->property("scanning").toBool(), 500);
    QTRY_COMPARE_WITH_TIMEOUT(scanAction->property("color").value<QColor>(),
                              QColor::fromRgbF(0.20, 0.60, 1.0, 0.10), 500);
    QTRY_COMPARE_WITH_TIMEOUT(
        QQmlProperty(scanAction, QStringLiteral("border.width")).read().toInt(), 1, 500);
    QVERIFY(separator->property("visible").toBool());

    delete popup;
}

void BarQmlSmokeTest::bluetoothPopupUsesSemanticDeviceIdentity()
{
    using Astrea::System::BluetoothDeviceKind;
    using Device = FakeBluetoothDeviceModel::Device;

    struct ExpectedDevice {
        QString id;
        QString objectPath;
        QString name;
        BluetoothDeviceKind kind;
        QString displayName;
    };

    const QVector<ExpectedDevice> expectedDevices{
        {QStringLiteral("unknown"), QStringLiteral("/org/bluez/hci0/dev_TEST_00"),
         QString(), BluetoothDeviceKind::Unknown, QStringLiteral("Bluetooth device")},
        {QStringLiteral("audio"), QStringLiteral("/org/bluez/hci0/dev_TEST_01"),
         QString(), BluetoothDeviceKind::Audio, QStringLiteral("Bluetooth audio device")},
        {QStringLiteral("headset"), QStringLiteral("/org/bluez/hci0/dev_TEST_02"),
         QString(), BluetoothDeviceKind::Headset, QStringLiteral("Bluetooth headset")},
        {QStringLiteral("headphones"), QStringLiteral("/org/bluez/hci0/dev_TEST_03"),
         QString(), BluetoothDeviceKind::Headphones, QStringLiteral("Bluetooth headphones")},
        {QStringLiteral("speaker"), QStringLiteral("/org/bluez/hci0/dev_TEST_04"),
         QString(), BluetoothDeviceKind::Speaker, QStringLiteral("Bluetooth speaker")},
        {QStringLiteral("keyboard"), QStringLiteral("/org/bluez/hci0/dev_TEST_05"),
         QString(), BluetoothDeviceKind::Keyboard, QStringLiteral("Bluetooth keyboard")},
        {QStringLiteral("mouse"), QStringLiteral("/org/bluez/hci0/dev_TEST_06"),
         QString(), BluetoothDeviceKind::Mouse, QStringLiteral("Bluetooth mouse")},
        {QStringLiteral("gamepad"), QStringLiteral("/org/bluez/hci0/dev_TEST_07"),
         QString(), BluetoothDeviceKind::Gamepad, QStringLiteral("Bluetooth controller")},
        {QStringLiteral("phone"), QStringLiteral("/org/bluez/hci0/dev_TEST_08"),
         QString(), BluetoothDeviceKind::Phone, QStringLiteral("Phone")},
        {QStringLiteral("computer"), QStringLiteral("/org/bluez/hci0/dev_TEST_09"),
         QString(), BluetoothDeviceKind::Computer, QStringLiteral("Computer")},
        {QStringLiteral("tablet"), QStringLiteral("/org/bluez/hci0/dev_TEST_10"),
         QString(), BluetoothDeviceKind::Tablet, QStringLiteral("Tablet")},
        {QStringLiteral("printer"), QStringLiteral("/org/bluez/hci0/dev_TEST_11"),
         QString(), BluetoothDeviceKind::Printer, QStringLiteral("Bluetooth printer")},
        {QStringLiteral("camera"), QStringLiteral("/org/bluez/hci0/dev_TEST_12"),
         QString(), BluetoothDeviceKind::Camera, QStringLiteral("Bluetooth camera")},
        {QStringLiteral("network"), QStringLiteral("/org/bluez/hci0/dev_TEST_13"),
         QString(), BluetoothDeviceKind::Network, QStringLiteral("Bluetooth network device")},
        {QStringLiteral("headset-duplicate"), QStringLiteral("/org/bluez/hci0/dev_TEST_14"),
         QString(), BluetoothDeviceKind::Headset, QStringLiteral("Bluetooth headset")},
        {QStringLiteral("named-headphones"), QStringLiteral("/org/bluez/hci0/dev_TEST_15"),
         QStringLiteral("WH-1000XM5"), BluetoothDeviceKind::Headphones,
         QStringLiteral("WH-1000XM5")},
        {QStringLiteral("whitespace-headset"), QStringLiteral("/org/bluez/hci0/dev_TEST_16"),
         QStringLiteral(" \t "), BluetoothDeviceKind::Headset,
         QStringLiteral("Bluetooth headset")},
        {QStringLiteral("markup-headphones"), QStringLiteral("/org/bluez/hci0/dev_TEST_17"),
         QStringLiteral("<b>Headphones</b>"), BluetoothDeviceKind::Headphones,
         QStringLiteral("<b>Headphones</b>")},
    };

    QQmlEngine engine;
    FakeBluetoothService bluetooth;
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/popups/BluetoothPopup.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("BluetoothPopup is not ready")
                 : component.errors().constFirst().toString()));
    QObject *popup = component.createWithInitialProperties({
        {QStringLiteral("bluetoothService"), QVariant::fromValue(&bluetooth)},
    });
    QVERIFY(popup != nullptr);

    QVector<Device> devices;
    devices.reserve(expectedDevices.size());
    for (const ExpectedDevice &expected : expectedDevices) {
        Device device{expected.id, expected.objectPath, expected.name, true, false, -1, -1};
        device.deviceKind = expected.kind;
        devices.append(std::move(device));
    }
    bluetooth.setDevices(std::move(devices));

    auto *pairedRows = qobject_cast<QQuickItem *>(
        popup->findChild<QObject *>(QStringLiteral("pairedRows")));
    QVERIFY(pairedRows != nullptr);
    QQuickItem *headsetRow = nullptr;
    QQuickItem *duplicateHeadsetRow = nullptr;
    for (const ExpectedDevice &expected : expectedDevices) {
        auto findRow = [&]() -> QQuickItem * {
            for (QQuickItem *child : pairedRows->childItems()) {
                if (child->objectName() == QStringLiteral("pairedDeviceRow")
                    && child->property("objectPath").toString() == expected.objectPath) {
                    return child;
                }
            }
            return nullptr;
        };
        QTRY_VERIFY_WITH_TIMEOUT(findRow() != nullptr, 500);
        QQuickItem *row = findRow();
        QCOMPARE(row->property("objectPath").toString(), expected.objectPath);
        QCOMPARE(row->property("displayName").toString(), expected.displayName);

        QObject *nameText = row->findChild<QObject *>(QStringLiteral("deviceNameText"));
        QVERIFY(nameText != nullptr);
        QCOMPARE(nameText->property("text").toString(), expected.displayName);
        const int textFormatIndex = nameText->metaObject()->indexOfProperty("textFormat");
        QVERIFY(textFormatIndex >= 0);
        const QMetaProperty textFormatProperty = nameText->metaObject()->property(textFormatIndex);
        const QMetaEnum textFormatEnum = textFormatProperty.enumerator();
        QVERIFY(textFormatEnum.isValid());
        QCOMPARE(QString::fromLatin1(textFormatEnum.valueToKey(
                     nameText->property("textFormat").toInt())),
                 QStringLiteral("PlainText"));

        if (expected.id == QStringLiteral("headset"))
            headsetRow = row;
        else if (expected.id == QStringLiteral("headset-duplicate"))
            duplicateHeadsetRow = row;
    }

    QVERIFY(headsetRow != nullptr);
    QVERIFY(duplicateHeadsetRow != nullptr);
    QCOMPARE(headsetRow->property("displayName").toString(),
             duplicateHeadsetRow->property("displayName").toString());
    QVERIFY(headsetRow->property("objectPath").toString()
            != duplicateHeadsetRow->property("objectPath").toString());

    delete popup;
}

void BarQmlSmokeTest::popupOverlayRejectsUnsupportedKinds()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    QQmlComponent component(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errors().isEmpty()
                 ? QStringLiteral("PopupOverlaySurface is not ready")
                 : component.errors().constFirst().toString()));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("floating")},
    });
    QVERIFY(overlay != nullptr);
    QObject *shield = overlay->findChild<QObject *>(QStringLiteral("popupClickShield"));
    QVERIFY(shield != nullptr);

    const auto unsupported = static_cast<BarPopupController::PopupKind>(2);
    popup.open(unsupported, 400);
    QCoreApplication::processEvents();
    QVERIFY(!popup.isOpen());
    QVERIFY(!popup.surfaceRequired());
    QVERIFY(!overlay->findChild<QObject *>(QStringLiteral("astreaMenu")));
    QVERIFY(!shield->property("enabled").toBool());

    popup.open(BarPopupController::PopupKind::AstreaMenu, 400);
    QCoreApplication::processEvents();
    QVERIFY(popup.isOpen());
    QVERIFY(overlay->findChild<QObject *>(QStringLiteral("astreaMenu"))
                ->property("visible").toBool());
    QVERIFY(shield->property("enabled").toBool());
    delete overlay;
}

void BarQmlSmokeTest::workspaceDelegatesExposeReferenceHitboxes()
{
    QQmlEngine engine;
    WorkspaceModel model;
    model.replaceWorkspaces({
        {QStringLiteral("1"), true, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
        {QStringLiteral("3"), false, true, true, {}},
    });
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/WorkspaceStrip.qml")));
    QObject *object = component.createWithInitialProperties({
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&model)},
        {QStringLiteral("activationAvailable"), false},
    });
    QVERIFY(object != nullptr);
    QCoreApplication::processEvents();
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(object->property("workspaceModel").value<QObject *>(),
             static_cast<QObject *>(&model));
    QVERIFY(object->property("clip").toBool());
    QObject *repeater = object->findChild<QObject *>(QStringLiteral("workspaceRepeater"));
    QVERIFY(repeater != nullptr);
    const int delegateCount = repeater->property("count").toInt();
    QCOMPARE(delegateCount, 3);
    QObject *row = object->findChild<QObject *>(QStringLiteral("workspaceRow"));
    QVERIFY(row != nullptr);
    QCOMPARE(row->property("spacing").toReal(), 6.0);
    QList<QObject *> hitboxes;
    for (int i = 0; i < delegateCount; ++i) {
        QQuickItem *delegate = nullptr;
        QVERIFY(QMetaObject::invokeMethod(repeater, "itemAt", Qt::DirectConnection,
                                          Q_RETURN_ARG(QQuickItem *, delegate),
                                          Q_ARG(int, i)));
        QVERIFY(delegate != nullptr);
        hitboxes.append(delegate->findChildren<QObject *>(
            QStringLiteral("workspaceHitTarget")));
    }
    QCOMPARE(hitboxes.size(), 3);
    for (QObject *hitbox : hitboxes) {
        QVERIFY(!hitbox->property("hoverEnabled").toBool());
        QCOMPARE(hitbox->property("cursorShape").toInt(),
                 static_cast<int>(Qt::ArrowCursor));
    }
    QQuickItem *activeDelegate = nullptr;
    QQuickItem *inactiveDelegate = nullptr;
    QVERIFY(QMetaObject::invokeMethod(repeater, "itemAt", Qt::DirectConnection,
                                      Q_RETURN_ARG(QQuickItem *, activeDelegate), Q_ARG(int, 0)));
    QVERIFY(QMetaObject::invokeMethod(repeater, "itemAt", Qt::DirectConnection,
                                      Q_RETURN_ARG(QQuickItem *, inactiveDelegate), Q_ARG(int, 1)));
    QCOMPARE(activeDelegate->property("width").toInt(), 32);
    QCOMPARE(inactiveDelegate->property("width").toInt(), 10);
    QCOMPARE(activeDelegate->findChild<QObject *>(QStringLiteral("workspaceDot"))
                 ->property("color").value<QColor>(), QColor(QStringLiteral("#ffffffff")));
    QCOMPARE(inactiveDelegate->findChild<QObject *>(QStringLiteral("workspaceDot"))
                 ->property("color").value<QColor>(), QColor::fromRgbF(1, 1, 1, 0.22));
    QCOMPARE(activeDelegate->property("workspaceWidthAnimationDuration").toInt(), 200);
    QCOMPARE(activeDelegate->property("workspaceColorAnimationDuration").toInt(), 180);
    QCOMPARE(activeDelegate->property("workspaceWidthAnimationEasing").toInt(), 22);
    delete object;
}

void BarQmlSmokeTest::workspaceAndLauncherReserveStableWidth()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    WorkspaceModel model;
    model.replaceWorkspaces({
        {QStringLiteral("1"), true, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
        {QStringLiteral("3"), false, false, false, {}},
        {QStringLiteral("4"), false, false, false, {}},
    });

    QQmlComponent stripComponent(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/WorkspaceStrip.qml")));
    QObject *strip = stripComponent.createWithInitialProperties({
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&model)},
    });
    QVERIFY(strip != nullptr);
    QCoreApplication::processEvents();
    QCOMPARE(strip->property("stableWidth").toInt(), 80);
    QCOMPARE(strip->property("width").toInt(), 80);
    const int firstWidth = strip->property("width").toInt();

    model.replaceWorkspaces({
        {QStringLiteral("1"), false, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
        {QStringLiteral("3"), false, false, false, {}},
        {QStringLiteral("4"), true, false, false, {}},
    });
    QTRY_COMPARE_WITH_TIMEOUT(strip->property("width").toInt(), firstWidth, 500);
    model.replaceWorkspaces({
        {QStringLiteral("1"), false, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
        {QStringLiteral("3"), false, false, false, {}},
        {QStringLiteral("4"), false, false, false, {}},
    });
    QTRY_COMPARE_WITH_TIMEOUT(strip->property("width").toInt(), firstWidth, 500);
    model.replaceWorkspaces({});
    QTRY_COMPARE_WITH_TIMEOUT(strip->property("width").toInt(), 0, 500);
    QVERIFY(strip->property("width").toInt() >= 0);
    delete strip;

    model.replaceWorkspaces({
        {QStringLiteral("1"), true, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
        {QStringLiteral("3"), false, false, false, {}},
        {QStringLiteral("4"), false, false, false, {}},
    });
    QQmlComponent launcherComponent(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/LauncherSurface.qml")));
    auto *launcher = qobject_cast<QQuickWindow *>(launcherComponent.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&model)},
    }));
    QVERIFY(launcher != nullptr);
    launcher->show();
    QTest::qWait(20);
    QCOMPARE(launcher->width(), launcher->property("launcherSurfaceWidth").toInt());
    QVERIFY(launcher->width() >= 176);
    const int reservedLauncherWidth = launcher->width();
    model.replaceWorkspaces({
        {QStringLiteral("1"), false, true, false, {}},
        {QStringLiteral("2"), false, false, false, {}},
        {QStringLiteral("3"), false, false, false, {}},
        {QStringLiteral("4"), true, false, false, {}},
    });
    QTRY_COMPARE_WITH_TIMEOUT(launcher->width(), reservedLauncherWidth, 500);
    delete launcher;
}

void BarQmlSmokeTest::workspaceStripIsVerticallyCenteredInLauncherPill()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    WorkspaceModel model;
    model.replaceWorkspaces({
        {QStringLiteral("1"), true, true, false, {}},
        {QStringLiteral("3"), false, true, false, {}},
        {QStringLiteral("7"), false, true, false, {}},
    });

    QQmlComponent component(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/LauncherSurface.qml")));
    auto *launcher = qobject_cast<QQuickWindow *>(component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&model)},
    }));
    QVERIFY2(launcher != nullptr, qPrintable(component.errors().isEmpty()
        ? QStringLiteral("Launcher surface did not instantiate")
        : component.errors().constFirst().toString()));

    auto *launcherPill = qobject_cast<QQuickItem *>(launcher->findChild<QObject *>(
        QStringLiteral("launcherPill")));
    auto *workspaceStrip = qobject_cast<QQuickItem *>(launcher->findChild<QObject *>(
        QStringLiteral("workspaceStrip")));
    QVERIFY(launcherPill != nullptr);
    QVERIFY(workspaceStrip != nullptr);

    launcher->show();
    QTest::qWait(20);
    const QPointF workspaceCenter = workspaceStrip->mapToItem(
        launcherPill,
        QPointF(workspaceStrip->width() / 2.0, workspaceStrip->height() / 2.0));
    QCOMPARE(qRound(workspaceCenter.y()), qRound(launcherPill->height() / 2.0));

    delete launcher;
}

void BarQmlSmokeTest::workspaceActivationIsTruthfullyUnavailable()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    WorkspaceModel model;
    model.replaceWorkspaces({
        {QStringLiteral("1"), true, true, false, {}, QStringLiteral("typhon.workspace.1")},
        {QStringLiteral("2"), false, false, false, {}, QStringLiteral("typhon.workspace.2")},
    });

    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/LauncherSurface.qml")));
    auto *window = qobject_cast<QQuickWindow *>(component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("workspaceModel"), QVariant::fromValue(&model)},
    }));
    QVERIFY(window != nullptr);
    window->resize(240, 40);
    window->show();
    QTest::qWait(20);

    QObject *workspaceStrip = window->findChild<QObject *>(QStringLiteral("workspaceStrip"));
    QVERIFY(workspaceStrip != nullptr);
    QSignalSpy activationSpy(workspaceStrip, SIGNAL(workspaceActivated(QString)));
    QObject *repeater = window->findChild<QObject *>(QStringLiteral("workspaceRepeater"));
    QVERIFY(repeater != nullptr);
    QQuickItem *delegate = nullptr;
    QVERIFY(QMetaObject::invokeMethod(repeater, "itemAt", Qt::DirectConnection,
                                      Q_RETURN_ARG(QQuickItem *, delegate), Q_ARG(int, 1)));
    QVERIFY(delegate != nullptr);
    auto hitboxes = delegate->findChildren<QObject *>(QStringLiteral("workspaceHitTarget"));
    QCOMPARE(hitboxes.size(), 1);
    auto *hitbox = qobject_cast<QQuickItem *>(hitboxes.front());
    QVERIFY(hitbox != nullptr);
    const QPointF localPoint = hitbox->mapToItem(window->contentItem(),
                                                  QPointF(hitbox->width() / 2.0,
                                                          hitbox->height() / 2.0));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, localPoint.toPoint());
    QTest::qWait(50);
    QCOMPARE(activationSpy.count(), 0);
    delete window;
}

void BarQmlSmokeTest::popupVisualsUseNativeServiceInputs()
{
    QQmlEngine engine;
    BarLayoutMetrics metrics;
    BarPopupController popup;
    FakeAudioService audio;
    FakeNetworkService network;
    FakeBluetoothService bluetooth;
    QQmlComponent component(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QObject *overlay = component.createWithInitialProperties({
        {QStringLiteral("barGeometry"), QVariant::fromValue(&metrics)},
        {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
        {QStringLiteral("popupStyle"), QStringLiteral("floating")},
        {QStringLiteral("audioService"), QVariant::fromValue(&audio)},
        {QStringLiteral("networkService"), QVariant::fromValue(&network)},
        {QStringLiteral("bluetoothService"), QVariant::fromValue(&bluetooth)},
        {QStringLiteral("outputWidth"), 800},
        {QStringLiteral("outputHeight"), 600},
    });
    QVERIFY2(overlay != nullptr, qPrintable(component.errors().isEmpty()
        ? QStringLiteral("Popup overlay did not instantiate")
        : component.errors().constFirst().toString()));

    popup.open(BarPopupController::PopupKind::AstreaMenu, 400);
    QObject *menu = overlay->findChild<QObject *>(QStringLiteral("astreaMenu"));
    QVERIFY(menu != nullptr);
    QVERIFY(menu->findChild<QObject *>(QStringLiteral("menuItem")) != nullptr);
    QVERIFY(menu->findChild<QObject *>(QStringLiteral("menuSeparator")) != nullptr);

    popup.open(BarPopupController::PopupKind::Network, 400);
    QCoreApplication::processEvents();
    QObject *networkPopup = overlay->findChild<QObject *>(QStringLiteral("networkPopup"));
    QVERIFY(networkPopup != nullptr);
    QVERIFY(networkPopup->property("visible").toBool());
    QCOMPARE(networkPopup->property("width").toInt(), metrics.popupWidth(800, 280));

    popup.open(BarPopupController::PopupKind::Bluetooth, 400);
    QCoreApplication::processEvents();
    QObject *bluetoothPopup = overlay->findChild<QObject *>(QStringLiteral("bluetoothPopup"));
    QVERIFY(bluetoothPopup != nullptr);
    QVERIFY(bluetoothPopup->property("visible").toBool());

    popup.open(BarPopupController::PopupKind::Volume, 400);
    QCoreApplication::processEvents();
    QObject *volumePopup = overlay->findChild<QObject *>(QStringLiteral("volumePopup"));
    QVERIFY(volumePopup != nullptr);
    QVERIFY(volumePopup->property("visible").toBool());
    QVERIFY(volumePopup->findChild<QObject *>(QStringLiteral("volumeSlider")) != nullptr);
    auto *outputList = volumePopup->findChild<QQuickItem *>(QStringLiteral("volumeOutputs"));
    QVERIFY(outputList);
    QVERIFY(!outputList->isVisible());
    audio.outputs.setDevices({{21, QStringLiteral("Speakers"), true},
                              {22, QStringLiteral("Headphones"), false}});
    QTRY_VERIFY(outputList->isVisible());
    for (QQuickItem *row : outputList->childItems()) {
        if (row->property("text").toString() == QStringLiteral("Headphones"))
            QVERIFY(QMetaObject::invokeMethod(row, "clicked"));
    }
    QCOMPARE(audio.defaultOutput, 22);

    popup.toggleMicrophone(400);
    auto *microphone = overlay->findChild<QObject *>(QStringLiteral("microphonePopup"));
    QVERIFY(microphone);
    QVERIFY(audio.inputMeterActive);
    auto *meter = microphone->findChild<QObject *>(QStringLiteral("microphoneLevelMeter"));
    auto *button = microphone->findChild<QObject *>(QStringLiteral("microphoneMuteButton"));
    QVERIFY(meter && button);
    QVERIFY(audio.setProperty("inputPeak", 0.2));
    QVERIFY(meter->property("litSegments").toInt() > 0);
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
    QVERIFY(audio.inputMuted);
    QCOMPARE(meter->property("litSegments").toInt(), 0);
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
    QVERIFY(!audio.inputMuted);

    // The input volume slider follows the service and sets it.
    auto *inputSlider = microphone->findChild<QQuickItem *>(QStringLiteral("microphoneVolumeSlider"));
    QVERIFY(inputSlider);
    QCOMPARE(inputSlider->property("value").toReal(), 40.0);
    QVERIFY(QMetaObject::invokeMethod(inputSlider, "moved", Q_ARG(double, 70.0)));
    QCOMPARE(audio.inputVolume, 70.0);
    QCOMPARE(inputSlider->property("value").toReal(), 70.0);

    // One input is no choice; two list both and a click picks the default.
    auto *inputList = microphone->findChild<QQuickItem *>(QStringLiteral("microphoneInputs"));
    QVERIFY(inputList);
    audio.inputs.setDevices({{11, QStringLiteral("Built-in"), true}});
    QTRY_VERIFY(!inputList->isVisible());
    audio.inputs.setDevices({{11, QStringLiteral("Built-in"), true},
                             {12, QStringLiteral("USB Microphone"), false}});
    QTRY_VERIFY(inputList->isVisible());
    QQuickItem *usbRow = nullptr;
    for (QQuickItem *row : inputList->childItems()) {
        if (row->property("text").toString() == QStringLiteral("USB Microphone"))
            usbRow = row;
    }
    QVERIFY(usbRow);
    QVERIFY(QMetaObject::invokeMethod(usbRow, "clicked"));
    QCOMPARE(audio.defaultInput, 12);
    popup.close();
    QVERIFY(!audio.inputMeterActive);

    delete overlay;
}

void BarQmlSmokeTest::volumeUiDisablesWhenDefaultStateUnavailable()
{
    QQmlEngine engine;
    FakeAudioService audio;
    QQmlComponent indicatorComponent(
        &engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Bar/qml/indicators/VolumeIndicator.qml")));
    QObject *indicator = indicatorComponent.createWithInitialProperties({
        {QStringLiteral("audioService"), QVariant::fromValue(&audio)},
    });
    QVERIFY(indicator != nullptr);
    auto *indicatorItem = qobject_cast<QQuickItem *>(indicator);
    QVERIFY(indicatorItem != nullptr);
    QObject *wheel = indicator->findChild<QObject *>(QStringLiteral("volumeWheelArea"));
    QVERIFY(wheel != nullptr);
    QQuickWindow window;
    window.resize(100, 40);
    indicatorItem->setParentItem(window.contentItem());
    indicatorItem->setWidth(100);
    indicatorItem->setHeight(40);
    window.show();
    QTest::qWait(20);

    audio.setDefaultStateAvailableForTest(false);
    QCoreApplication::processEvents();
    QTest::wheelEvent(&window, QPointF(50, 20), QPoint(0, 120));
    QCoreApplication::processEvents();
    QCOMPARE(audio.m_lastDelta, 0.0);

    QQmlComponent popupComponent(
        &engine, QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/popups/VolumePopup.qml")));
    QObject *popup = popupComponent.createWithInitialProperties({
        {QStringLiteral("audioService"), QVariant::fromValue(&audio)},
    });
    QVERIFY(popup != nullptr);
    QObject *muteMouse = popup->findChild<QObject *>(QStringLiteral("volumeMuteMouse"));
    QObject *sliderMouse = popup->findChild<QObject *>(QStringLiteral("volumeSliderMouse"));
    QVERIFY(muteMouse != nullptr);
    QVERIFY(sliderMouse != nullptr);
    QVERIFY(!muteMouse->property("enabled").toBool());
    QVERIFY(!sliderMouse->property("enabled").toBool());

    audio.setDefaultStateAvailableForTest(true);
    QCoreApplication::processEvents();
    QVERIFY(muteMouse->property("enabled").toBool());
    QVERIFY(sliderMouse->property("enabled").toBool());
    delete popup;
    delete indicator;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication application(argc, argv);
    BarQmlSmokeTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "BarQmlSmokeTest.moc"
