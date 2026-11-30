#include "runtime/ShellRuntime.hpp"

#include "system/session/SessionActions.hpp"

#include "AltTab/core/AltTabController.hpp"
#include "AltTab/platform/compositor/CompositorBackend.hpp"
#include "AltTab/platform/hyprland/HyprlandWindowSource.hpp"
#include "AltTab/platform/runtime/AltTabRuntimePaths.hpp"
#include "AltTab/services/AltTabConfigWatcher.hpp"
#include "Topbar/services/BarClockService.hpp"
#include "Topbar/core/BarController.hpp"
#include "Topbar/core/WorkspaceModel.hpp"
#include "Dock/core/DockController.hpp"
#include "Dock/core/DockSurfaceGeometry.hpp"
#include "Dock/platform/typhon/TyphonDockRuntimeBackend.hpp"
#include "Dock/platform/unity/UnityLauncherEntryService.hpp"
#include "Dock/platform/runtime/DockRuntimePaths.hpp"
#include "Dock/services/DockConfigWatcher.hpp"
#include "Dock/services/DockConfigPersistence.hpp"
#include "windowpreview/DockWindowPreviewService.hpp"
#include "core/ContextMenuController.hpp"
#include "core/ContextMenuProviders.hpp"
#include "Spotlight/core/SpotlightController.hpp"
#include "Spotlight/platform/runtime/SpotlightRuntimePaths.hpp"
#include "Spotlight/platform/rust/RustSpotlightBackend.hpp"
#include "Spotlight/services/SpotlightApplicationLauncherAdapter.hpp"
#include "Spotlight/services/SpotlightDesktopCatalogAdapter.hpp"
#include "Spotlight/services/SpotlightWeatherProcessService.hpp"
#include "Spotlight/services/GameModeMonitor.hpp"
#include "Spotlight/services/SpotlightConfigWatcher.hpp"
#include "services/SpatialAudioConfigWatcher.hpp"
#include "apps/DesktopEntryCatalog.hpp"
#include "launch/ApplicationLauncher.hpp"
#include "platform/ipc/ShellIpcServer.hpp"
#include "platform/shortcut/ShellShortcutDispatcher.hpp"
#include "platform/typhon/TyphonScreenCaptureClient.hpp"
#include "platform/typhon/TyphonSharedConnection.hpp"
#include "platform/typhon/TyphonShortcutClient.hpp"
#include "platform/typhon/TyphonToplevelConnection.hpp"
#include "platform/typhon/TyphonWorkspaceClient.hpp"
#include "screenshot/ScreenshotController.hpp"
#include "Paper/core/WallpaperPersistence.hpp"
#include "Paper/core/WallpaperCatalog.hpp"
#include "Paper/core/WallpaperResolver.hpp"
#include "Paper/core/WallpaperService.hpp"
#include "Paper/platform/ipc/WallpaperControlServer.hpp"
#include "apps/appidentity/AppIdentityResolver.hpp"
#include "theme/ThemeController.hpp"
#include "system/audio/AudioService.hpp"
#include "system/audio/spatial/SpatialAudioEngine.hpp"
#include "system/network/NetworkService.hpp"
#include "system/bluetooth/BluetoothService.hpp"
#include "statusnotifier/StatusNotifierService.hpp"

#if ASTREA_HAVE_TYPHON_PROTOCOL
#include "AltTab/platform/typhon/TyphonWindowSource.hpp"
#endif

#include "overview/OverviewController.hpp"
#include "startmenu/StartMenuController.hpp"
#include "platform/typhon/TyphonOverviewClient.hpp"

#include <QDebug>
#include <QScopeGuard>
#include <QPointer>
#include <QTimer>

namespace {

constexpr auto kStartMenuDesktopFileName = "astrea-start-menu.desktop";

DesktopEntryRecord startMenuEntry()
{
    DesktopEntryRecord entry;
    entry.id = QStringLiteral("astrea-start-menu");
    entry.desktopFileName = QString::fromLatin1(kStartMenuDesktopFileName);
    entry.name = QStringLiteral("Start Menu");
    entry.localizedNames.insert(QStringLiteral("pt"), QStringLiteral("Menu Iniciar"));
    entry.keywords = {QStringLiteral("Astrea"), QStringLiteral("Launcher"),
                      QStringLiteral("Launchpad"), QStringLiteral("Menu Iniciar")};
    entry.categories = {QStringLiteral("Utility")};
    entry.icon = QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/assets/astrea.png");
    return entry;
}

class ShellApplicationLauncher final : public ApplicationLauncher {
public:
    using ApplicationLauncher::ApplicationLauncher;
    QPointer<StartMenuController> startMenu;

    void launchDesktop(const ApplicationLaunchRequest &request) override
    {
        if (request.desktopFileName != QLatin1String(kStartMenuDesktopFileName)) {
            ApplicationLauncher::launchDesktop(request);
            return;
        }
        const auto id = request.desktopFileName;
        if (!startMenu) {
            emit launchFailed(id, QStringLiteral("Start Menu is unavailable"));
            emit launchCompleted(id, false);
            return;
        }

        // Choose the action before Start processes its own dismissal.
        const auto action = startMenu->isOpen() ? &StartMenuController::close
                                                : &StartMenuController::show;
        emit launchAccepted(id);
        QTimer::singleShot(0, startMenu, action);
        emit launchSucceeded(id);
        emit launchCompleted(id, true);
    }
};

} // namespace

ShellRuntime::ShellRuntime(QObject *parent)
    : QObject(parent)
{
}

ShellRuntime::~ShellRuntime()
{
    stop();
}

void ShellRuntime::resetInitializationState()
{
    Q_ASSERT(!m_started);

    // Tear down borrowers before the services they reference. This also makes
    // initialize() retry-safe after any partial construction failure.
    m_contextMenuController.reset();
    m_trayContextMenuAdapter.reset();
    m_dockContextMenuProvider.reset();
    m_desktopContextMenuProvider.reset();

    m_spotlightConfig.reset();
    m_altTabConfig.reset();
    m_dockConfig.reset();
    m_spatialAudioConfig.reset();
    m_gameMode.reset();

    m_shortcutDispatcher.reset();
    m_barController.reset();
    m_screenshotController.reset();
    m_dockWindowPreviewService.reset();
    m_spotlightController.reset();
    m_spotlightWeather.reset();
    m_altTabController.reset();
    m_unityLauncherEntry.reset();
    m_dockController.reset();

    m_spotlightLauncherAdapter.reset();
    m_spotlightCatalogAdapter.reset();
    m_spotlightBackend.reset();
    m_typhonDockBackend.reset();
    m_dockSurfaceGeometry.reset();
    m_dockPersistence.reset();

    m_wallpaperControlServer.reset();
    m_wallpaperService.reset();
    m_ipcServer.reset();

    m_statusNotifier.reset();
    m_bluetoothService.reset();
    m_networkService.reset();
    m_spatialAudioEngine.reset();
    m_audioService.reset();

    m_barClock.reset();
    m_themeController.reset();

    m_startMenuController.reset();
    m_overviewController.reset();
    m_overviewClient.reset();
    m_workspaceController.reset();
    m_workspaceClient.reset();
    m_workspaceModel.reset();
    m_screenCaptureClient.reset();
    m_dockPreviewCaptureClient.reset();
    m_shortcutClient.reset();

    m_windowBackend.reset();
    m_typhonToplevel.reset();
    m_typhonSession.reset();

    m_identityResolver.reset();
    m_launcher.reset();
    m_catalog.reset();

    m_initialized = false;
    m_started = false;
}

bool ShellRuntime::initialize(const QString &backendName, QString *errorOut)
{
    if (m_initialized)
        return true;

    resetInitializationState();
    auto rollback = qScopeGuard([this] { resetInitializationState(); });

    m_catalog = std::make_unique<DesktopEntryCatalog>(QVector{startMenuEntry()});
    m_catalog->initialize();

    const SpotlightRuntimePaths spotlightPaths = SpotlightRuntimePaths::fromEnvironment();
    auto launcher = std::make_unique<ShellApplicationLauncher>(spotlightPaths.astreaLaunch());
    auto *shellLauncher = launcher.get();
    m_launcher = std::move(launcher);
    m_identityResolver = std::make_unique<AppIdentityResolver>();
    m_identityResolver->initialize(m_catalog.get());

    m_typhonSession = std::make_unique<TyphonSharedConnection>();
    m_shortcutClient = std::make_unique<TyphonShortcutClient>(m_typhonSession.get());
    m_screenCaptureClient = std::make_unique<TyphonScreenCaptureClient>(m_typhonSession.get());
    m_dockPreviewCaptureClient = std::make_unique<TyphonScreenCaptureClient>(m_typhonSession.get());
    m_dockWindowPreviewService = std::make_unique<DockWindowPreviewService>(
        m_dockPreviewCaptureClient.get());
    m_workspaceClient = std::make_unique<TyphonWorkspaceClient>(m_typhonSession.get());
    m_workspaceController = std::make_unique<TyphonWorkspaceController>(m_workspaceClient.get());
    m_overviewClient = std::make_unique<TyphonOverviewClient>(m_typhonSession.get());

    if (!createBackend(backendName, errorOut))
        return false;

    const DockRuntimePaths dockPaths = DockRuntimePaths::fromEnvironment();
    m_dockPersistence = std::make_unique<DockConfigPersistence>(dockPaths.dockConfigPath());
    m_dockController = std::make_unique<DockController>(m_launcher.get(), m_catalog.get(),
                                                         m_dockPersistence.get());
    m_unityLauncherEntry = std::make_unique<UnityLauncherEntryService>(
        m_dockController->appModel());
    m_dockSurfaceGeometry = std::make_unique<DockSurfaceGeometry>();
    m_altTabController = std::make_unique<AltTabController>(m_windowBackend.get(),
                                                              m_identityResolver.get());
    m_spotlightBackend = std::make_unique<RustSpotlightBackend>();
    m_spotlightCatalogAdapter =
        std::make_unique<SpotlightDesktopCatalogAdapter>(*m_catalog);
    m_spotlightLauncherAdapter =
        std::make_unique<SpotlightApplicationLauncherAdapter>(*m_launcher);
    m_spotlightWeather = std::make_unique<SpotlightWeatherProcessService>(
        spotlightPaths.weatherCli());
    m_spotlightController = std::make_unique<SpotlightController>(
        spotlightPaths.controllerPaths(), *m_spotlightBackend,
        *m_spotlightLauncherAdapter, *m_spotlightWeather,
        m_spotlightCatalogAdapter.get());
    m_screenshotController = std::make_unique<ScreenshotController>(
        m_screenCaptureClient.get());
    m_workspaceModel = std::make_unique<WorkspaceModel>();
    connect(m_workspaceClient.get(), &TyphonWorkspaceClient::snapshotChanged, this,
            [this](QVector<TyphonWorkspaceRecord> workspaces) {
        QVector<WorkspaceItem> items;
        items.reserve(workspaces.size());
        for (const TyphonWorkspaceRecord &workspace : workspaces) {
            items.append({workspace.name, workspace.active, false, workspace.urgent, {},
                          workspace.id});
        }
        m_workspaceModel->replaceWorkspaces(std::move(items));
    });
    m_barClock = std::make_unique<BarClockService>();
    m_themeController = std::make_unique<ThemeController>();
    m_barController = std::make_unique<BarController>(m_catalog.get(), m_launcher.get(),
                                                       m_workspaceModel.get());
    m_barController->setSearchAvailable(m_spotlightController->componentEnabled());
    connect(m_spotlightController.get(), &SpotlightController::componentEnabledChanged,
            m_barController.get(), [this] {
        m_barController->setSearchAvailable(m_spotlightController->componentEnabled());
    }, Qt::DirectConnection);
    connect(m_barController.get(), &BarController::searchRequested,
            m_spotlightController.get(), &SpotlightController::show, Qt::DirectConnection);
    m_barController->setWorkspaceController(m_workspaceController.get());
    m_startMenuController = std::make_unique<StartMenuController>(m_catalog.get(),
                                                                   m_launcher.get());
    shellLauncher->startMenu = m_startMenuController.get();
    Astrea::System::SessionActions::instance()->setSettingsLauncher(
        [this] { return m_barController->launchSettings(); });
    m_shortcutDispatcher = std::make_unique<ShellShortcutDispatcher>(
        m_altTabController.get(), m_spotlightController.get(), m_screenshotController.get());
    m_shortcutDispatcher->setStartMenuController(m_startMenuController.get());
    m_ipcServer = std::make_unique<ShellIpcServer>();
    const auto wallpaperResolver = Paper::WallpaperResolver();
    auto wallpaperCatalog = std::make_shared<Paper::WallpaperCatalog>(wallpaperResolver);
    m_wallpaperService = std::make_unique<Paper::WallpaperService>(
        wallpaperResolver,
        std::make_unique<Paper::XdgWallpaperPersistence>(),
        std::move(wallpaperCatalog));
    m_wallpaperService->initialize();
    const auto syncDockPreviewBackdrop = [this] {
        m_dockWindowPreviewService->setBackdropSource(m_wallpaperService->effectiveSource());
    };
    connect(m_wallpaperService.get(), &Paper::WallpaperService::effectiveWallpaperChanged, this,
            syncDockPreviewBackdrop);
    syncDockPreviewBackdrop();
    m_overviewController = std::make_unique<OverviewController>(m_overviewClient.get(),
                                                                m_identityResolver.get());
    m_overviewController->setPreviewService(m_dockWindowPreviewService.get());
    const auto syncOverviewWallpaper = [this] {
        m_overviewController->setWallpaperSource(m_wallpaperService->effectiveSource());
    };
    connect(m_wallpaperService.get(), &Paper::WallpaperService::effectiveWallpaperChanged, this,
            syncOverviewWallpaper);
    syncOverviewWallpaper();
    m_wallpaperControlServer = std::make_unique<Paper::WallpaperControlServer>(
        m_wallpaperService.get());
    QString wallpaperControlError;
    if (!m_wallpaperControlServer->listen(&wallpaperControlError)) {
        if (errorOut)
            *errorOut = wallpaperControlError;
        return false;
    }
    m_gameMode = std::make_unique<GameModeMonitor>();
    m_audioService = std::make_unique<Astrea::System::AudioService>();
    m_spatialAudioEngine = std::make_unique<Astrea::System::SpatialAudioEngine>();
    m_spatialAudioConfig = std::make_unique<SpatialAudioConfigWatcher>(
        SpatialAudioConfigWatcher::defaultConfigPath());
    m_spatialAudioEngine->setConfigurationError(m_spatialAudioConfig->errorString());
    m_spatialAudioEngine->setEnabled(m_spatialAudioConfig->enabled());
    connect(m_spatialAudioConfig.get(), &SpatialAudioConfigWatcher::enabledChanged, this,
            [this](bool enabled) {
        if (m_spatialAudioEngine)
            m_spatialAudioEngine->setEnabled(enabled);
    });
    connect(m_spatialAudioConfig.get(), &SpatialAudioConfigWatcher::errorChanged, this,
            [this](const QString &error) {
        if (m_spatialAudioEngine)
            m_spatialAudioEngine->setConfigurationError(error);
    });
    m_networkService = std::make_unique<Astrea::System::NetworkService>();
    m_bluetoothService = std::make_unique<Astrea::System::BluetoothService>();
    m_statusNotifier = std::make_unique<Astrea::StatusNotifier::StatusNotifierService>();
    m_statusNotifier->initialize();
    connect(m_unityLauncherEntry.get(), &UnityLauncherEntryService::senderUnreadChanged,
            m_statusNotifier.get(), &Astrea::StatusNotifier::StatusNotifierService::applyUnreadCount);
    m_contextMenuController = std::make_unique<Astrea::Shell::ContextMenuController>();
    m_desktopContextMenuProvider = std::make_unique<Astrea::Shell::DesktopContextMenuProvider>(
        m_launcher.get(), m_catalog.get());
    m_dockContextMenuProvider = std::make_unique<Astrea::Shell::DockContextMenuProvider>(
        m_dockController.get(), m_catalog.get(), m_launcher.get());
    m_startContextMenuProvider = std::make_unique<Astrea::Shell::StartContextMenuProvider>(
        m_startMenuController.get(), m_dockController.get(), m_launcher.get());
    m_trayContextMenuAdapter = std::make_unique<Astrea::Shell::TrayContextMenuAdapter>(
        m_statusNotifier.get());
    m_contextMenuController->setDesktopProvider(m_desktopContextMenuProvider.get());
    m_contextMenuController->setDockProvider(m_dockContextMenuProvider.get());
    m_contextMenuController->setTrayProvider(m_trayContextMenuAdapter.get());
    m_contextMenuController->setStartProvider(m_startContextMenuProvider.get());

    const AltTabRuntimePaths altTabPaths = AltTabRuntimePaths::fromEnvironment();
    m_dockConfig = std::make_unique<DockConfigWatcher>(dockPaths.dockConfigPath(),
                                                        dockPaths.componentsConfigPath());
    m_altTabConfig = std::make_unique<AltTabConfigWatcher>(altTabPaths.alttabConfigPath(),
                                                            altTabPaths.componentsConfigPath());
    m_spotlightConfig = std::make_unique<SpotlightConfigWatcher>(
        spotlightPaths.configPath(), spotlightPaths.componentsConfigPath());

    if (m_typhonToplevel) {
        connect(m_typhonToplevel.get(), &TyphonToplevelConnection::snapshotChanged,
                m_overviewController.get(), &OverviewController::setToplevels);
        m_typhonDockBackend = std::make_unique<Astrea::Dock::TyphonDockRuntimeBackend>(
            m_typhonToplevel.get());
        m_dockController->attachRuntimeBackend(m_typhonDockBackend.get());
    } else {
        m_dockController->attachRuntimeBackend(nullptr);
    }

    m_dockController->applyConfig(m_dockConfig->config());
    m_dockController->setComponentEnabled(m_dockConfig->componentEnabled());
    m_dockController->setCatalogSnapshot(m_catalog->snapshot());
    m_startMenuController->setDefaultPins(m_dockConfig->config().pins);
    m_shortcutDispatcher->setAltTabEnabled(m_altTabConfig->componentEnabled());
    m_shortcutDispatcher->setSpotlightEnabled(m_spotlightConfig->componentEnabled());
    m_spotlightController->setComponentEnabled(m_spotlightConfig->componentEnabled());
    m_spotlightController->applyConfig(m_spotlightConfig->spotlightConfig());

    QString spotlightError;
    if (!m_spotlightController->init(QStringLiteral("en_US"), &spotlightError)) {
        if (errorOut)
            *errorOut = spotlightError;
        return false;
    }

    connectServices();
    m_initialized = true;
    rollback.dismiss();
    return true;
}

bool ShellRuntime::createBackend(const QString &backendName, QString *errorOut)
{
    const QString requested = backendName.trimmed().toLower();
#if ASTREA_HAVE_TYPHON_PROTOCOL
    const bool useTyphon = requested.isEmpty() || requested == QStringLiteral("auto")
        || requested == QStringLiteral("typhon");
#else
    const bool useTyphon = false;
#endif

    if (useTyphon) {
#if ASTREA_HAVE_TYPHON_PROTOCOL
        m_typhonToplevel = std::make_unique<TyphonToplevelConnection>(m_typhonSession.get());
        m_typhonToplevel->setParent(this);
        m_windowBackend = std::make_unique<TyphonWindowSource>(m_typhonToplevel.get());
        return true;
#endif
    }

    if (requested == QStringLiteral("typhon")) {
        if (errorOut)
            *errorOut = QStringLiteral("Typhon backend is not compiled in this build");
        return false;
    }

    if (requested == QStringLiteral("auto") || requested == QStringLiteral("hyprland")) {
        m_windowBackend = std::make_unique<HyprlandWindowSource>();
        return true;
    }

    if (errorOut)
        *errorOut = QStringLiteral("Unsupported shell window backend: %1").arg(backendName);
    return false;
}

void ShellRuntime::setDockContextMenuTranslator(
    std::function<QString(const QString &key, const QString &fallback)> translator)
{
    if (m_startContextMenuProvider)
        m_startContextMenuProvider->setTranslator(translator);
    if (m_dockContextMenuProvider)
        m_dockContextMenuProvider->setTranslator(std::move(translator));
}

void ShellRuntime::connectServices()
{
    connect(m_spotlightController.get(), &SpotlightController::appDragStarted,
            m_dockController.get(), &DockController::beginExternalDrag);
    connect(m_spotlightController.get(), &SpotlightController::appDragMoved,
            m_dockController.get(), &DockController::moveExternalDrag);
    connect(m_spotlightController.get(), &SpotlightController::appDragCanceled,
            m_dockController.get(), &DockController::cancelExternalDrag);
    connect(m_spotlightController.get(), &SpotlightController::appDragFinished, this, [this] {
        // Queued: closing clears the results, and the drag's delegate with them.
        if (m_dockController->finishExternalDrag())
            QMetaObject::invokeMethod(m_spotlightController.get(), &SpotlightController::close,
                                      Qt::QueuedConnection);
    });
    connect(m_dockController.get(), &DockController::modelChanged, this, [this] {
        if (!m_contextMenuController || !m_contextMenuController->hasActivePresentation())
            return;
        const auto &target = m_contextMenuController->target();
        if (target.kind == Astrea::Shell::ContextMenuTarget::Kind::DockApplication
            && m_dockController->appModel()->rowForTaskKey(target.identity) < 0)
            m_contextMenuController->invalidateTarget();
        else if (target.kind == Astrea::Shell::ContextMenuTarget::Kind::DockWindow
                 && Astrea::Shell::dockMinimizedWindowEntry(m_dockController.get(),
                                                            target.identity).isEmpty())
            m_contextMenuController->invalidateTarget();
    });
    connect(m_statusNotifier.get(), &Astrea::StatusNotifier::StatusNotifierService::itemRemoved,
            this, [this](const QString &itemKey) {
        if (m_contextMenuController && m_contextMenuController->hasActivePresentation()
            && m_contextMenuController->target().kind
                   == Astrea::Shell::ContextMenuTarget::Kind::TrayItem
            && m_contextMenuController->target().identity == itemKey)
            m_contextMenuController->invalidateTarget();
    });
    connect(m_dockConfig.get(), &DockConfigWatcher::configChanged, this, [this] {
        m_dockController->applyConfig(m_dockConfig->config());
    });
    connect(m_dockConfig.get(), &DockConfigWatcher::componentToggled, this,
            [this](bool enabled) { m_dockController->setComponentEnabled(enabled); });

    connect(m_altTabConfig.get(), &AltTabConfigWatcher::componentToggled, this,
            [this](bool enabled) {
        m_shortcutDispatcher->setAltTabEnabled(enabled);
        if (!enabled)
            m_altTabController->cancel();
    });

    connect(m_spotlightConfig.get(), &SpotlightConfigWatcher::componentToggled, this,
            [this](bool enabled) {
        m_shortcutDispatcher->setSpotlightEnabled(enabled);
        m_spotlightController->setComponentEnabled(enabled);
    });
    connect(m_spotlightConfig.get(), &SpotlightConfigWatcher::configChanged, this,
            [this] { m_spotlightController->applyConfig(m_spotlightConfig->spotlightConfig()); });

    connect(m_gameMode.get(), &GameModeMonitor::gameModeChanged, this,
            [this] { m_spotlightController->setGameModeActive(m_gameMode->gameModeActive()); });

    connect(m_shortcutClient.get(), &TyphonShortcutClient::shortcutEvent, this,
            [this](const QString &namespaceName, const QString &name,
                   TyphonShortcutPhase phase, std::uint32_t, std::uint32_t) {
        m_shortcutDispatcher->dispatch(namespaceName, name, phase);
    });
}

void ShellRuntime::reloadCatalog()
{
    if (m_catalog)
        m_catalog->initialize();
}

void ShellRuntime::reloadDockConfig()
{
    if (m_dockConfig)
        m_dockConfig->refresh();
}

void ShellRuntime::reloadAltTabConfig()
{
    if (m_altTabConfig)
        m_altTabConfig->refresh();
}

void ShellRuntime::reloadSpotlightConfig()
{
    if (m_spotlightConfig)
        m_spotlightConfig->refresh();
}

void ShellRuntime::start()
{
    if (!m_initialized || m_started)
        return;
    m_started = true;
#if ASTREA_HAVE_TYPHON_PROTOCOL
    m_typhonSession->start();
    m_workspaceClient->start();
    m_overviewClient->start();
#endif
    if (m_windowBackend)
        m_windowBackend->start();
    m_shortcutClient->start();
    m_screenCaptureClient->start();
    m_dockPreviewCaptureClient->start();
    m_gameMode->start();
    m_barClock->start();
    m_audioService->start();
    m_spatialAudioEngine->start();
    m_networkService->start();
    m_bluetoothService->start();
    m_statusNotifier->start();
    if (m_unityLauncherEntry && !m_unityLauncherEntry->start())
        qWarning() << "Could not start Unity LauncherEntry D-Bus listener";
    emit started();
}

void ShellRuntime::stop()
{
    if (!m_started && !m_initialized)
        return;
    m_started = false;
    if (m_contextMenuController)
        m_contextMenuController->shutdown();
    if (m_bluetoothService)
        m_bluetoothService->stop();
    if (m_statusNotifier)
        m_statusNotifier->stop();
    if (m_unityLauncherEntry)
        m_unityLauncherEntry->stop();
    if (m_networkService)
        m_networkService->stop();
    if (m_spatialAudioEngine)
        m_spatialAudioEngine->stop();
    if (m_audioService)
        m_audioService->stop();
    m_gameMode->stop();
    m_shortcutClient->stop();
    m_screenCaptureClient->stop();
    m_dockPreviewCaptureClient->stop();
    m_workspaceClient->stop();
    m_overviewClient->stop();
    if (m_barClock)
        m_barClock->stop();
    if (m_windowBackend)
        m_windowBackend->stop();
#if ASTREA_HAVE_TYPHON_PROTOCOL
    m_typhonSession->stop();
#endif
    if (m_altTabController)
        m_altTabController->cancel();
    if (m_spotlightController)
        m_spotlightController->close();
    emit stopped();
}
