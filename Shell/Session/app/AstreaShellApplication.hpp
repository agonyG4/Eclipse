#pragma once

#include <chrono>

class QTimer;

#include "platform/ipc/ShellIpcServer.hpp"

#include <QObject>
#include <QPointer>
#include <QUrl>

#include <memory>

class AstreaI18n;
class QGuiApplication;
class QJsonObject;
class QQmlApplicationEngine;
class NotificationService;
class QQuickWindow;
class QScreen;
class ShellRuntime;
class BarSurfaceManager;
class ContextMenuSurfaceManager;
class DockInputRegionBridge;
class ScreenshotInputRegionBridge;
class ScreenshotWaylandUiBarrier;
class TransientQmlWindowSlot;

namespace Paper {
class WallpaperSurfaceManager;
}

namespace Astrea {
class FontconfigDpiSync;
namespace System { class DisplayControlService; }
}

class AstreaShellApplication final : public QObject {
    Q_OBJECT

public:
    explicit AstreaShellApplication(QGuiApplication &application);
    ~AstreaShellApplication() override;

    int run();

private slots:
    // Follows the QML surfaceOrigin of the bubble-sized Dock tooltip.
    void syncDockTooltipOrigin();

private slots:
    // A slot so the banner window's presentingChanged signal can reach it.
    void syncNotificationSurfaces();

private:
    bool initializeRuntime();
    void scheduleHeapTrim(std::chrono::milliseconds delay);
    bool listenForCommands();
    bool initializeQml();
    bool loadSurface(const QUrl &url, QQuickWindow **windowOut);
    bool configureSurfaces();
    bool configureDockSurface();
    void syncAltTabSurface();
    void syncSpotlightSurface();
    void syncStartMenuSurface();
    QQuickWindow *prepareStartMenuSurface();
    void prewarmStartMenu();
    void initializeNotifications();
    void syncNotificationSurface(TransientQmlWindowSlot &slot, bool history, QScreen *screen);
    void syncOverviewSurfaces();
    void syncOverviewMenu();
    void syncScreenshotOverlaySurface();
    void syncScreenshotThumbnailSurface();
    void syncScreenshotPreviewSurface();
    void refreshScreenshotBarrierWindows(QQuickWindow *excluded = nullptr);
    QJsonObject surfaceResidencyJson() const;
    void updateDockExclusiveZone();
    void updateDockOutputGeometry();
    void syncDockVisibility();
    void handleCommand(const ShellIpcServer::Command &command);
    QString statusJson() const;

    QGuiApplication &m_application;
    std::unique_ptr<ShellRuntime> m_runtime;
    std::unique_ptr<AstreaI18n> m_i18n;
    std::unique_ptr<Astrea::System::DisplayControlService> m_displayControls;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    std::unique_ptr<DockInputRegionBridge> m_dockInputRegion;
    std::unique_ptr<ScreenshotInputRegionBridge> m_screenshotInputRegion;
    std::unique_ptr<ScreenshotInputRegionBridge> m_dockWindowPreviewInputRegion;
    std::unique_ptr<ScreenshotWaylandUiBarrier> m_screenshotUiBarrier;
    std::unique_ptr<NotificationService> m_notifications;
    QPointer<QScreen> m_notificationHistoryScreen;
    std::unique_ptr<TransientQmlWindowSlot> m_notificationBannerSlot;
    std::unique_ptr<TransientQmlWindowSlot> m_notificationHistorySlot;
    std::unique_ptr<TransientQmlWindowSlot> m_altTabSlot;
    std::unique_ptr<TransientQmlWindowSlot> m_spotlightSlot;
    std::unique_ptr<TransientQmlWindowSlot> m_startMenuSlot;
    QPointer<QScreen> m_startMenuScreen;
    std::unique_ptr<TransientQmlWindowSlot> m_screenshotOverlaySlot;
    std::unique_ptr<TransientQmlWindowSlot> m_screenshotThumbnailSlot;
    std::unique_ptr<TransientQmlWindowSlot> m_screenshotPreviewSlot;
    std::unique_ptr<TransientQmlWindowSlot> m_overviewBackdropSlot;
    std::unique_ptr<TransientQmlWindowSlot> m_overviewChromeSlot;
    std::unique_ptr<TransientQmlWindowSlot> m_overviewMenuSlot;
    QTimer *m_heapTrimTimer = nullptr;
    QPointer<QQuickWindow> m_dockWindow;
    QPointer<QQuickWindow> m_dockTooltipWindow;
    QPointer<QQuickWindow> m_dockWindowPreviewWindow;
    QPointer<QScreen> m_dockScreen;
    QMetaObject::Connection m_dockGeometryConnection;
    std::unique_ptr<BarSurfaceManager> m_barSurfaceManager;
    std::unique_ptr<ContextMenuSurfaceManager> m_contextMenuSurfaceManager;
    std::unique_ptr<Paper::WallpaperSurfaceManager> m_wallpaperSurfaceManager;
    std::unique_ptr<Astrea::FontconfigDpiSync> m_fontconfigDpiSync;
    bool m_layerShellWaylandBackend = false;
    bool m_layerShellProtocolAdvertised = false;
    bool m_dockLayerConfigurationRequested = false;
};
