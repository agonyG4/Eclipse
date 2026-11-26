#pragma once

#include "core/DockAppModel.hpp"
#include "core/DockMetrics.hpp"
#include "core/DockPinStore.hpp"
#include "core/DockSurfaceGeometry.hpp"
#include "core/DockTrash.hpp"
#include "core/TyphonAnimationSpeeds.hpp"
#include "core/runtime/DockRuntimeBackend.hpp"
#include "core/runtime/DockRuntimeTaskIdentityTracker.hpp"
#include "apps/DesktopEntryCatalog.hpp"
#include "apps/ApplicationIdentity.hpp"
#include "launch/ApplicationLauncher.hpp"

#include <QHash>
#include <QElapsedTimer>
#include <QObject>
#include <QRect>
#include <QSet>
#include <QTimer>
#include <QVariantList>

#include <optional>

class AppIdentityResolver;

class DockController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(DockAppModel *appModel READ appModel CONSTANT)
    Q_PROPERTY(bool enabled READ enabled NOTIFY enabledChanged)
    Q_PROPERTY(bool visible READ visible NOTIFY visibleChanged)
    Q_PROPERTY(int pinCount READ pinCount NOTIFY modelChanged)
    Q_PROPERTY(bool externalDragActive READ externalDragActive NOTIFY externalDragChanged)
    Q_PROPERTY(bool externalDragAcceptable READ externalDragAcceptable NOTIFY externalDragChanged)
    Q_PROPERTY(int resolvedPinCount READ resolvedPinCount NOTIFY modelChanged)
    Q_PROPERTY(int launchingCount READ launchingCount NOTIFY modelChanged)
    Q_PROPERTY(QVariantList minimizedWindowEntries READ minimizedWindowEntries NOTIFY modelChanged)
    Q_PROPERTY(bool runtimeKnown READ runtimeKnown NOTIFY modelChanged)
    Q_PROPERTY(int iconSize READ iconSize NOTIFY configChanged)
    Q_PROPERTY(int edgeMargin READ edgeMargin NOTIFY configChanged)
    Q_PROPERTY(int effectiveEdgeMargin READ effectiveEdgeMargin NOTIFY configChanged)
    Q_PROPERTY(int bottomMargin READ bottomMargin NOTIFY configChanged)
    Q_PROPERTY(QString position READ position NOTIFY configChanged)
    Q_PROPERTY(bool vertical READ vertical NOTIFY configChanged)
    Q_PROPERTY(QString style READ style NOTIFY configChanged)
    Q_PROPERTY(bool taskbar READ taskbar NOTIFY configChanged)
    Q_PROPERTY(int taskbarHeight READ taskbarHeight NOTIFY configChanged)
    Q_PROPERTY(int taskbarIconSize READ taskbarIconSize NOTIFY configChanged)
    Q_PROPERTY(QString taskbarAlignment READ taskbarAlignment NOTIFY configChanged)
    Q_PROPERTY(QString taskbarClickAnimation READ taskbarClickAnimation NOTIFY configChanged)
    Q_PROPERTY(QString taskbarLaunchAnimation READ taskbarLaunchAnimation NOTIFY configChanged)
    Q_PROPERTY(QString startMenuStyle READ startMenuStyle NOTIFY configChanged)
    Q_PROPERTY(bool startMenuExitToScreenEdge READ startMenuExitToScreenEdge NOTIFY configChanged)
    Q_PROPERTY(bool startMenuShowRecommended READ startMenuShowRecommended NOTIFY configChanged)
    Q_PROPERTY(QString startMenuTheme READ startMenuTheme NOTIFY configChanged)
    Q_PROPERTY(int launchpadBlurPasses READ launchpadBlurPasses NOTIFY configChanged)
    Q_PROPERTY(bool taskbarShowClock READ taskbarShowClock NOTIFY configChanged)
    Q_PROPERTY(bool taskbarShowDate READ taskbarShowDate NOTIFY configChanged)
    Q_PROPERTY(bool taskbarShowWorkspaces READ taskbarShowWorkspaces NOTIFY configChanged)
    Q_PROPERTY(bool taskbarShowStatus READ taskbarShowStatus NOTIFY configChanged)
    Q_PROPERTY(QStringList taskbarHiddenStatus READ taskbarHiddenStatus NOTIFY configChanged)
    Q_PROPERTY(bool floating READ floating NOTIFY configChanged)
    Q_PROPERTY(int cornerRadius READ cornerRadius NOTIFY configChanged)
    Q_PROPERTY(QString autoHide READ autoHide NOTIFY configChanged)
    Q_PROPERTY(QString indicatorStyle READ indicatorStyle NOTIFY configChanged)
    Q_PROPERTY(int indicatorSize READ indicatorSize NOTIFY configChanged)
    Q_PROPERTY(QString hoverIndicator READ hoverIndicator NOTIFY configChanged)
    Q_PROPERTY(int hoverIndicatorStrength READ hoverIndicatorStrength NOTIFY configChanged)
    Q_PROPERTY(QString pressEffect READ pressEffect NOTIFY configChanged)
    Q_PROPERTY(int pressEffectStrength READ pressEffectStrength NOTIFY configChanged)
    Q_PROPERTY(bool minimizedThumbnailsEnabled READ minimizedThumbnailsEnabled NOTIFY configChanged)
    Q_PROPERTY(bool windowPreviewsEnabled READ windowPreviewsEnabled NOTIFY configChanged)
    Q_PROPERTY(bool minimizeToApplication READ minimizeToApplication NOTIFY configChanged)
    Q_PROPERTY(bool separateUnpinnedApps READ separateUnpinnedApps NOTIFY configChanged)
    Q_PROPERTY(bool showTrash READ showTrash NOTIFY configChanged)
    Q_PROPERTY(bool usesMinimizedTiles READ usesMinimizedTiles NOTIFY configChanged)
    Q_PROPERTY(bool trashEmpty READ trashEmpty NOTIFY trashChanged)
    Q_PROPERTY(bool animationsEnabled READ animationsEnabled NOTIFY configChanged)
    Q_PROPERTY(double animationSpeed READ animationSpeed NOTIFY configChanged)
    // Typhon's speeds for the Genie it plays into and out of minimized tiles.
    Q_PROPERTY(bool genieAnimationsEnabled READ genieAnimationsEnabled NOTIFY genieSpeedsChanged)
    Q_PROPERTY(double genieMinimizeSpeed READ genieMinimizeSpeed NOTIFY genieSpeedsChanged)
    Q_PROPERTY(double genieRestoreSpeed READ genieRestoreSpeed NOTIFY genieSpeedsChanged)
    Q_PROPERTY(int chromeBottomMargin READ chromeBottomMargin CONSTANT)
    Q_PROPERTY(int iconRestingTop READ iconRestingTop NOTIFY configChanged)
    Q_PROPERTY(int panelPadding READ panelPadding NOTIFY configChanged)
    Q_PROPERTY(int itemSpacing READ itemSpacing NOTIFY configChanged)
    Q_PROPERTY(int delegateWidth READ delegateWidth NOTIFY configChanged)
    Q_PROPERTY(int delegateHeight READ delegateHeight NOTIFY configChanged)
    Q_PROPERTY(QString hoverEffect READ hoverEffect NOTIFY configChanged)
    // Kept as a derived compatibility property for older QML consumers.
    Q_PROPERTY(bool magnificationEnabled READ magnificationEnabled NOTIFY configChanged)
    Q_PROPERTY(double magnificationScale READ magnificationScale NOTIFY configChanged)
    Q_PROPERTY(double magnificationRadius READ magnificationRadius NOTIFY configChanged)
    Q_PROPERTY(int restingHeight READ restingHeight NOTIFY configChanged)
    Q_PROPERTY(int restingCrossThickness READ restingCrossThickness NOTIFY configChanged)
    Q_PROPERTY(int exclusiveZone READ exclusiveZone NOTIFY reservationChanged)
    Q_PROPERTY(int layerShellEdgeMargin READ layerShellEdgeMargin NOTIFY surfacePlacementChanged)
    Q_PROPERTY(int chromeEdgeInset READ chromeEdgeInset NOTIFY surfacePlacementChanged)
    Q_PROPERTY(bool physicalEdgeReveal READ physicalEdgeReveal NOTIFY surfacePlacementChanged)
    Q_PROPERTY(bool revealed READ revealed NOTIFY revealedChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit DockController(ApplicationLauncher *launcher = nullptr,
                            DesktopEntryCatalog *catalog = nullptr,
                            DockPinStore *pinStore = nullptr,
                            QObject *parent = nullptr);

    DockAppModel *appModel() { return &m_model; }
    bool enabled() const { return m_enabled; }
    bool visible() const;
    int pinCount() const { return m_config.pins.size(); }
    bool externalDragActive() const { return !m_externalDragFile.isEmpty(); }
    bool externalDragAcceptable() const
    {
        return externalDragActive() && !m_config.pins.contains(m_externalDragFile);
    }
    // An app dragged in from another surface. The panel reports the slot under
    // the pointer; finishing pins the app there and says whether it landed.
    Q_INVOKABLE void beginExternalDrag(const QString &desktopFileName);
    Q_INVOKABLE void moveExternalDrag(qreal outputX, qreal outputY);
    Q_INVOKABLE bool finishExternalDrag();
    Q_INVOKABLE void cancelExternalDrag();
    Q_INVOKABLE void setExternalDropIndex(int index);
    int resolvedPinCount() const;
    int launchingCount() const;
    QVariantList minimizedWindowEntries() const;
    bool runtimeKnown() const { return m_runtimeKnown; }
    bool hasActiveFullscreenWindow() const;
    DesktopEntryCatalog *catalog() const { return m_catalog; }
    ApplicationLauncher *launcher() const { return m_launcher; }
    AppIdentityResolver *identityResolver() const { return m_identityResolver; }
    DockConfig configSnapshot() const { return m_config; }
    int iconSize() const { return m_config.iconSize; }
    int edgeMargin() const { return m_config.edgeMargin; }
    int effectiveEdgeMargin() const { return m_config.effectiveEdgeMargin(); }
    int bottomMargin() const { return edgeMargin(); }
    // The taskbar always spans the bottom edge.
    QString style() const { return m_config.style; }
    bool taskbar() const { return m_config.taskbar(); }
    int taskbarIconSize() const { return m_config.taskbarIconSize; }
    // The bar grows with its icons: 28 px icons give the 52 px bar.
    int taskbarHeight() const { return m_config.taskbarHeight; }
    QString taskbarAlignment() const { return m_config.taskbarAlignment; }
    QString taskbarClickAnimation() const { return m_config.taskbarClickAnimation; }
    QString taskbarLaunchAnimation() const { return m_config.taskbarLaunchAnimation; }
    QString startMenuStyle() const { return m_config.startMenuStyle; }
    bool startMenuExitToScreenEdge() const { return m_config.startMenuExitToScreenEdge; }
    bool startMenuShowRecommended() const { return m_config.startMenuShowRecommended; }
    QString startMenuTheme() const { return m_config.startMenuTheme; }
    int launchpadBlurPasses() const { return m_config.launchpadBlurPasses; }
    bool taskbarShowClock() const { return m_config.taskbarShowClock; }
    bool taskbarShowDate() const { return m_config.taskbarShowDate; }
    bool taskbarShowStatus() const { return m_config.taskbarShowStatus; }
    bool taskbarShowWorkspaces() const { return m_config.taskbarShowWorkspaces; }
    QStringList taskbarHiddenStatus() const { return m_config.taskbarHiddenStatus; }
    // The top bar hands its status icons to the taskbar.
    bool statusInTaskbar() const { return taskbar() && m_config.taskbarShowStatus; }
    QString position() const
    { return taskbar() ? QStringLiteral("bottom") : m_config.position; }
    bool vertical() const { return position() != QStringLiteral("bottom"); }
    bool floating() const { return m_config.floating; }
    int cornerRadius() const { return m_config.cornerRadius; }
    QString autoHide() const { return m_config.autoHide; }
    QString indicatorStyle() const { return m_config.indicatorStyle; }
    int indicatorSize() const { return m_config.indicatorSize; }
    QString hoverIndicator() const { return m_config.hoverIndicator; }
    int hoverIndicatorStrength() const { return m_config.hoverIndicatorStrength; }
    QString pressEffect() const { return m_config.pressEffect; }
    int pressEffectStrength() const { return m_config.pressEffectStrength; }
    bool minimizedThumbnailsEnabled() const { return m_config.minimizedThumbnailsEnabled; }
    bool windowPreviewsEnabled() const { return m_config.windowPreviewsEnabled; }
    // Minimized windows get their own tile (and exact Genie anchor) unless
    // they are configured to minimize into the application icon instead.
    bool usesMinimizedTiles() const
    { return m_config.minimizedThumbnailsEnabled && !m_config.minimizeToApplication; }
    bool minimizeToApplication() const { return m_config.minimizeToApplication; }
    bool separateUnpinnedApps() const { return m_config.separateUnpinnedApps; }
    bool showTrash() const { return m_config.showTrash; }
    bool animationsEnabled() const { return m_config.animationsEnabled; }
    bool trashEmpty() const { return m_trash.isEmpty(); }
    DockTrash *trash() { return &m_trash; }
    double animationSpeed() const { return m_config.animationSpeed; }
    bool genieAnimationsEnabled() const { return m_typhonSpeeds.values().enabled; }
    double genieMinimizeSpeed() const { return m_typhonSpeeds.values().minimize; }
    double genieRestoreSpeed() const { return m_typhonSpeeds.values().restore; }
    int chromeBottomMargin() const { return DockMetrics::chromeBottomMargin; }
    int iconRestingTop() const { return DockMetrics::iconRestingTop(m_config.iconSize); }
    int panelPadding() const { return m_config.panelPadding; }
    int itemSpacing() const { return m_config.itemSpacing; }
    int delegateWidth() const { return DockMetrics::delegateWidth(m_config.iconSize); }
    int delegateHeight() const { return DockMetrics::delegateHeight(m_config.iconSize); }
    QString hoverEffect() const { return m_config.hoverEffect; }
    bool magnificationEnabled() const
    { return m_config.hoverEffect == QStringLiteral("magnification"); }
    double magnificationScale() const { return m_config.magnificationScale; }
    double magnificationRadius() const { return m_config.magnificationRadius; }
    int restingHeight() const
    { return taskbar() ? taskbarHeight() : DockMetrics::restingHeight(m_config.iconSize); }
    int restingCrossThickness() const { return restingHeight(); }
    int exclusiveZone() const;
    DockSurfacePlacement surfacePlacement() const
    { return DockSurfaceGeometry::placementFor(m_config, autoHideActive()); }
    int layerShellEdgeMargin() const { return surfacePlacement().layerShellEdgeMargin; }
    int chromeEdgeInset() const { return surfacePlacement().chromeEdgeInset; }
    bool physicalEdgeReveal() const { return surfacePlacement().physicalEdgeReveal; }
    bool revealed() const { return m_revealed; }
    QString lastError() const { return m_lastError; }

    void applyConfig(const DockConfig &config);
    void setComponentEnabled(bool enabled);
    void setCatalogSnapshot(std::shared_ptr<const DesktopEntrySnapshot> snapshot);
    void attachRuntimeBackend(Astrea::Dock::DockRuntimeBackend *backend);
    Q_INVOKABLE void setPointerInside(bool inside);

    Q_INVOKABLE void launch(int row);
    Q_INVOKABLE void launchByDesktopFileName(const QString &desktopFileName);
    Q_INVOKABLE bool launchNewWindow(const QString &desktopFileName);
    QVector<Astrea::Dock::DockRuntimeWindow> windowsForTaskKey(const QString &taskKey) const;
    QVector<Astrea::Dock::DockRuntimeWindow> windowsForDesktopFileName(
        const QString &desktopFileName) const;
    Q_INVOKABLE QVariantList windowPreviewEntries(const QString &taskKey) const;
    Q_INVOKABLE bool activateWindow(const QString &taskKey, const QString &windowId);
    // Restores a minimized window dragged out of the Dock with its visible
    // frame's top left at the global logical point (x, y).
    Q_INVOKABLE bool restoreMinimizedWindowAt(const QString &taskKey, const QString &windowId,
                                              int x, int y);
    Q_INVOKABLE bool closeWindow(const QString &taskKey, const QString &windowId);
    Q_INVOKABLE void activateOrLaunchTask(const QString &taskKey);
    Q_INVOKABLE bool setPinned(const QString &desktopFileName, bool pinned);
    Q_INVOKABLE bool isPinned(const QString &desktopFileName) const
    { return m_config.pins.contains(desktopFileName); }
    Q_INVOKABLE bool movePinned(const QString &desktopFileName, int targetPinIndex);
    Q_INVOKABLE bool moveTask(const QString &taskKey, int targetIndex);
    // Pins an app at a position in one config write (drag from the unpinned group).
    Q_INVOKABLE bool pinAt(const QString &desktopFileName, int targetPinIndex);
    // Moves a minimized window tile to a new slot, clamped to the minimized
    // range. Returns true only when the order changed.
    Q_INVOKABLE bool moveMinimizedWindow(const QString &windowId, int toIndex);
    // True means the valid rectangle was accepted into the local task cache.
    // It does not mean the runtime transport queued or acknowledged it.
    Q_INVOKABLE bool setMinimizeAnchor(const QString &taskKey, const QRect &rect);
    Q_INVOKABLE bool setWindowMinimizeAnchor(const QString &taskKey,
                                              const QString &windowId,
                                              const QRect &rect);
    Q_INVOKABLE void clearMinimizeAnchor(const QString &taskKey);
    // The Trash tile: opens the trash in the file manager, empties it (the
    // caller confirms first), and takes files dropped on it as file URLs.
    Q_INVOKABLE bool openTrash();
    Q_INVOKABLE bool emptyTrash();
    Q_INVOKABLE int moveUrlsToTrash(const QStringList &urls);
    // The taskbar Start button: the Shell opens its app launcher.
    Q_INVOKABLE void requestLauncher() { emit launcherRequested(); }
    Q_INVOKABLE void show();
    Q_INVOKABLE void hide();

signals:
    void launcherRequested();
    void externalDragChanged();
    void externalDragMoved(qreal x, qreal y);
    void enabledChanged();
    void visibleChanged();
    void modelChanged();
    void configChanged();
    void genieSpeedsChanged();
    void trashChanged();
    void reservationChanged();
    void surfacePlacementChanged();
    void revealedChanged();
    void lastErrorChanged();

private slots:
    void onLaunchSucceeded(const QString &desktopId);
    void onLaunchFailed(const QString &desktopId, const QString &error);
    void onLaunchTimedOut(const QString &desktopId);
    void onRuntimeActionFinished(quint64 token, Astrea::Dock::DockRuntimeAction action,
                                 Astrea::Dock::DockRuntimeActionResult result);
    void onRuntimeActionFailed(quint64 token, Astrea::Dock::DockRuntimeAction action,
                               Astrea::Dock::DockRuntimeActionError error);
    void onIdentityResolved(const QString &address, const AppIdentity &identity);

private:
    QString keyForLaunchId(const QString &desktopId) const;
    void finishLaunch(const QString &desktopId, bool success, const QString &error = {});
    void setLastError(const QString &error);
    void updateVisibility();
    void updateAutoHidePolicy();
    bool autoHideActive() const;
    void setRevealed(bool revealed);
    void applyRuntimeSnapshot(const Astrea::Dock::DockRuntimeSnapshot &snapshot);
    void clearRuntimeState();
    void projectRuntime();
    void publishMinimizeAnchor(const QString &taskKey);
    void publishAllMinimizeAnchors();
    void clearPublishedMinimizeAnchors(const QSet<QString> &liveWindowIds);
    void replayMinimizeAnchors(Astrea::Dock::DockRuntimeBackend *backend);
    QSet<QString> liveRuntimeWindowIds() const;
    enum class MinimizeAnchorDiagnosticEvent {
        AnchorCached,
        PublishAttempted,
        SendQueued,
        DeferredNotAuthenticated,
        MissingHandle,
        SendFailed,
        AnchorRemoved,
    };
    enum class MinimizeAnchorDiagnosticReason {
        None,
        LocalAcceptanceOnly,
        TransportQueuedNoRemoteAck,
        LocalCacheRemoved,
        NotAuthenticated,
        UnsupportedProtocol,
        Disconnected,
        LocalCapacityExceeded,
        ToplevelNotLive,
        InvalidRequest,
    };
    void diagnoseMinimizeAnchor(MinimizeAnchorDiagnosticEvent event,
                                MinimizeAnchorDiagnosticReason reason,
                                const QString &taskKey,
                                const QString &windowId);
    QString activationTargetWindowId(const QVector<QString> &windowIds) const;
    void reconcileRuntimeActionFailure(Astrea::Dock::DockRuntimeActionError error);
    void resolveTaskIdentities();
    void launchItem(const DockAppInfo &item, bool activateRunning = true);
    bool requestExactWindowAction(const QString &taskKey, const QString &windowId,
                                  Astrea::Dock::DockRuntimeAction action);

    DockAppModel m_model;
    DockTrash m_trash;
    TyphonAnimationSpeeds m_typhonSpeeds;
    DockConfig m_config;
    ApplicationLauncher *m_launcher = nullptr;
    DockPinStore *m_pinStore = nullptr;
    QString m_externalDragFile;
    int m_externalDropIndex = -1;
    DesktopEntryCatalog *m_catalog = nullptr;
    AppIdentityResolver *m_identityResolver = nullptr;
    std::shared_ptr<const DesktopEntrySnapshot> m_catalogSnapshot;
    QHash<QString, QString> m_pendingLaunches;
    bool m_enabled = true;
    bool m_requestedVisible = true;
    bool m_visible = false;
    bool m_runtimeKnown = false;
    bool m_pointerInside = false;
    bool m_obstructed = false;
    bool m_revealed = true;
    std::optional<Astrea::Dock::DockRuntimeSnapshot> m_runtimeSnapshot;
    QHash<QString, Astrea::Dock::DockApplicationRuntimeState> m_runtimeStates;
    QHash<QString, QRect> m_minimizeAnchors;
    QHash<QString, QRect> m_windowMinimizeAnchors;
    // Minimized window ids in the order they were minimized; new ones append
    // at the trailing end of the dock like macOS.
    QStringList m_minimizedOrder;
    struct PublishedMinimizeAnchor {
        QString taskKey;
        QRect rect;
        quint64 generation = 0;
        quint64 handleToken = 0;
        quint64 capabilityEpoch = 0;
    };
    QHash<QString, PublishedMinimizeAnchor> m_publishedMinimizeAnchors;
    quint64 m_minimizeAnchorCapabilityEpoch = 0;
    QElapsedTimer m_minimizeAnchorDiagnosticWindow;
    int m_minimizeAnchorDiagnosticCount = 0;
    QHash<quint64, QString> m_pendingActivations;
    struct PendingWindowAction {
        QString taskKey;
        QString windowId;
        Astrea::Dock::DockRuntimeAction action = Astrea::Dock::DockRuntimeAction::Activate;
    };
    QHash<quint64, PendingWindowAction> m_pendingWindowActions;
    quint64 m_nextActivationToken = 0;
    Astrea::Dock::DockRuntimeBackend *m_runtimeBackend = nullptr;
    QVector<QMetaObject::Connection> m_runtimeConnections;
    Astrea::Dock::DockApplicationStateProjector m_runtimeProjector;
    Astrea::Dock::DockRuntimeTaskIdentityTracker m_runtimeTaskIdentityTracker;
    QString m_lastError;
    QTimer m_autoHideTimer;
};
