#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class AltTabConfigWatcher;
class AltTabController;
class AppIdentityResolver;
class ApplicationLauncher;
class BarClockService;
class BarController;
class CompositorBackend;
namespace Astrea::Shell {
class ContextMenuController;
class DesktopContextMenuProvider;
class DockContextMenuProvider;
class StartContextMenuProvider;
class TrayContextMenuAdapter;
}
class DesktopEntryCatalog;
class DockConfigWatcher;
class DockConfigPersistence;
class DockController;
class DockSurfaceGeometry;
class UnityLauncherEntryService;
class GameModeMonitor;
class SpotlightConfigWatcher;
class SpotlightApplicationLauncherAdapter;
class SpotlightDesktopCatalogAdapter;
class RustSpotlightBackend;
class SpatialAudioConfigWatcher;
class SpotlightController;
class SpotlightWeatherProcessService;
class ShellIpcServer;
class ShellShortcutDispatcher;
class ScreenshotController;
class DockWindowPreviewService;
class TyphonShortcutClient;
class TyphonScreenCaptureClient;
class TyphonSharedConnection;
class TyphonToplevelConnection;
namespace Astrea::Dock {
class TyphonDockRuntimeBackend;
}
class TyphonWorkspaceClient;
class TyphonOverviewClient;
class OverviewController;
class StartMenuController;
class TyphonWorkspaceController;
class ThemeController;
class WorkspaceModel;
namespace Astrea::StatusNotifier {
class StatusNotifierService;
}

namespace Astrea::System {
class AudioService;
class BluetoothService;
class NetworkService;
class SpatialAudioEngine;
}

namespace Paper {
class WallpaperControlServer;
class WallpaperService;
}

class ShellRuntime final : public QObject {
    Q_OBJECT

public:
    explicit ShellRuntime(QObject *parent = nullptr);
    ~ShellRuntime() override;

    bool initialize(const QString &backendName = QStringLiteral("auto"),
                    QString *errorOut = nullptr);
    void start();
    void stop();
    bool isInitialized() const { return m_initialized; }

    DesktopEntryCatalog *catalog() const { return m_catalog.get(); }
    AppIdentityResolver *identityResolver() const { return m_identityResolver.get(); }
    ApplicationLauncher *launcher() const { return m_launcher.get(); }
    TyphonSharedConnection *typhonSession() const { return m_typhonSession.get(); }
    TyphonToplevelConnection *typhonToplevelConnection() const { return m_typhonToplevel.get(); }
    TyphonShortcutClient *shortcutClient() const { return m_shortcutClient.get(); }
    TyphonScreenCaptureClient *screenCaptureClient() const { return m_screenCaptureClient.get(); }
    ScreenshotController *screenshotController() const { return m_screenshotController.get(); }
    DockWindowPreviewService *dockWindowPreviewService() const
    { return m_dockWindowPreviewService.get(); }
    TyphonWorkspaceClient *workspaceClient() const { return m_workspaceClient.get(); }
    TyphonWorkspaceController *workspaceController() const { return m_workspaceController.get(); }
    OverviewController *overviewController() const { return m_overviewController.get(); }
    StartMenuController *startMenuController() const { return m_startMenuController.get(); }
    CompositorBackend *windowBackend() const { return m_windowBackend.get(); }
    DockController *dockController() const { return m_dockController.get(); }
    DockSurfaceGeometry *dockSurfaceGeometry() const { return m_dockSurfaceGeometry.get(); }
    AltTabController *altTabController() const { return m_altTabController.get(); }
    SpotlightController *spotlightController() const { return m_spotlightController.get(); }
    BarController *barController() const { return m_barController.get(); }
    BarClockService *barClock() const { return m_barClock.get(); }
    ThemeController *themeController() const { return m_themeController.get(); }
    WorkspaceModel *workspaceModel() const { return m_workspaceModel.get(); }
    ShellShortcutDispatcher *shortcutDispatcher() const { return m_shortcutDispatcher.get(); }
    GameModeMonitor *gameModeMonitor() const { return m_gameMode.get(); }
    ShellIpcServer *ipcServer() const { return m_ipcServer.get(); }
    Paper::WallpaperService *wallpaperService() const { return m_wallpaperService.get(); }
    Paper::WallpaperControlServer *wallpaperControlServer() const
    { return m_wallpaperControlServer.get(); }
    DockConfigWatcher *dockConfig() const { return m_dockConfig.get(); }
    AltTabConfigWatcher *altTabConfig() const { return m_altTabConfig.get(); }
    SpotlightConfigWatcher *spotlightConfig() const { return m_spotlightConfig.get(); }
    SpatialAudioConfigWatcher *spatialAudioConfig() const { return m_spatialAudioConfig.get(); }
    Astrea::System::AudioService *audioService() const { return m_audioService.get(); }
    Astrea::System::SpatialAudioEngine *spatialAudioEngine() const
    { return m_spatialAudioEngine.get(); }
    Astrea::System::NetworkService *networkService() const { return m_networkService.get(); }
    Astrea::System::BluetoothService *bluetoothService() const
    { return m_bluetoothService.get(); }
    Astrea::StatusNotifier::StatusNotifierService *statusNotifier() const
    { return m_statusNotifier.get(); }
    Astrea::Shell::ContextMenuController *contextMenuController() const
    { return m_contextMenuController.get(); }
    // Labels for Dock context menus are resolved through the shell catalog.
    void setDockContextMenuTranslator(
        std::function<QString(const QString &key, const QString &fallback)> translator);

    void reloadCatalog();
    void reloadDockConfig();
    void reloadAltTabConfig();
    void reloadSpotlightConfig();

signals:
    void started();
    void stopped();

private:
    bool createBackend(const QString &backendName, QString *errorOut);
    void connectServices();
    void resetInitializationState();

    std::unique_ptr<DesktopEntryCatalog> m_catalog;
    std::unique_ptr<ApplicationLauncher> m_launcher;
    std::unique_ptr<AppIdentityResolver> m_identityResolver;
    // Borrowed runtime clients and DockController are declared after these
    // owners so reverse member destruction releases them first.
    std::unique_ptr<TyphonSharedConnection> m_typhonSession;
    std::unique_ptr<TyphonToplevelConnection> m_typhonToplevel;
    std::unique_ptr<Astrea::Dock::TyphonDockRuntimeBackend> m_typhonDockBackend;
    std::unique_ptr<TyphonShortcutClient> m_shortcutClient;
    std::unique_ptr<TyphonScreenCaptureClient> m_screenCaptureClient;
    std::unique_ptr<TyphonScreenCaptureClient> m_dockPreviewCaptureClient;
    std::unique_ptr<DockWindowPreviewService> m_dockWindowPreviewService;
    std::unique_ptr<TyphonWorkspaceClient> m_workspaceClient;
    std::unique_ptr<TyphonWorkspaceController> m_workspaceController;
    std::unique_ptr<TyphonOverviewClient> m_overviewClient;
    std::unique_ptr<OverviewController> m_overviewController;
    std::unique_ptr<StartMenuController> m_startMenuController;
    std::unique_ptr<CompositorBackend> m_windowBackend;
    std::unique_ptr<DockConfigPersistence> m_dockPersistence;
    std::unique_ptr<DockController> m_dockController;
    std::unique_ptr<UnityLauncherEntryService> m_unityLauncherEntry;
    std::unique_ptr<DockSurfaceGeometry> m_dockSurfaceGeometry;
    std::unique_ptr<AltTabController> m_altTabController;
    std::unique_ptr<RustSpotlightBackend> m_spotlightBackend;
    std::unique_ptr<SpotlightWeatherProcessService> m_spotlightWeather;
    std::unique_ptr<SpotlightDesktopCatalogAdapter> m_spotlightCatalogAdapter;
    std::unique_ptr<SpotlightApplicationLauncherAdapter> m_spotlightLauncherAdapter;
    std::unique_ptr<SpotlightController> m_spotlightController;
    std::unique_ptr<BarController> m_barController;
    std::unique_ptr<BarClockService> m_barClock;
    std::unique_ptr<ThemeController> m_themeController;
    std::unique_ptr<WorkspaceModel> m_workspaceModel;
    std::unique_ptr<ShellShortcutDispatcher> m_shortcutDispatcher;
    std::unique_ptr<ScreenshotController> m_screenshotController;
    std::unique_ptr<ShellIpcServer> m_ipcServer;
    std::unique_ptr<Paper::WallpaperService> m_wallpaperService;
    std::unique_ptr<Paper::WallpaperControlServer> m_wallpaperControlServer;
    std::unique_ptr<DockConfigWatcher> m_dockConfig;
    std::unique_ptr<AltTabConfigWatcher> m_altTabConfig;
    std::unique_ptr<SpotlightConfigWatcher> m_spotlightConfig;
    std::unique_ptr<SpatialAudioConfigWatcher> m_spatialAudioConfig;
    std::unique_ptr<GameModeMonitor> m_gameMode;
    std::unique_ptr<Astrea::System::AudioService> m_audioService;
    std::unique_ptr<Astrea::System::SpatialAudioEngine> m_spatialAudioEngine;
    std::unique_ptr<Astrea::System::NetworkService> m_networkService;
    std::unique_ptr<Astrea::System::BluetoothService> m_bluetoothService;
    std::unique_ptr<Astrea::StatusNotifier::StatusNotifierService> m_statusNotifier;
    std::unique_ptr<Astrea::Shell::ContextMenuController> m_contextMenuController;
    std::unique_ptr<Astrea::Shell::DesktopContextMenuProvider> m_desktopContextMenuProvider;
    std::unique_ptr<Astrea::Shell::DockContextMenuProvider> m_dockContextMenuProvider;
    std::unique_ptr<Astrea::Shell::StartContextMenuProvider> m_startContextMenuProvider;
    std::unique_ptr<Astrea::Shell::TrayContextMenuAdapter> m_trayContextMenuAdapter;
    bool m_initialized = false;
    bool m_started = false;
};
