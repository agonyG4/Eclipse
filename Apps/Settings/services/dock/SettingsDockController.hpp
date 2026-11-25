#pragma once

#include "dock/DockConfig.hpp"

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class SettingsDockController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(int taskbarHeight READ taskbarHeight WRITE setTaskbarHeight NOTIFY taskbarChanged)
    Q_PROPERTY(int taskbarIconSize READ taskbarIconSize WRITE setTaskbarIconSize NOTIFY taskbarChanged)
    Q_PROPERTY(QString taskbarAlignment READ taskbarAlignment WRITE setTaskbarAlignment NOTIFY taskbarChanged)
    Q_PROPERTY(QString taskbarClickAnimation READ taskbarClickAnimation WRITE setTaskbarClickAnimation NOTIFY taskbarChanged)
    Q_PROPERTY(QString taskbarLaunchAnimation READ taskbarLaunchAnimation WRITE setTaskbarLaunchAnimation NOTIFY taskbarChanged)
    Q_PROPERTY(QString startMenuStyle READ startMenuStyle WRITE setStartMenuStyle NOTIFY taskbarChanged)
    Q_PROPERTY(bool startMenuExitToScreenEdge READ startMenuExitToScreenEdge WRITE setStartMenuExitToScreenEdge NOTIFY taskbarChanged)
    Q_PROPERTY(bool startMenuShowRecommended READ startMenuShowRecommended WRITE setStartMenuShowRecommended NOTIFY taskbarChanged)
    Q_PROPERTY(int launchpadBlurPasses READ launchpadBlurPasses WRITE setLaunchpadBlurPasses NOTIFY taskbarChanged)
    Q_PROPERTY(bool taskbarShowClock READ taskbarShowClock WRITE setTaskbarShowClock NOTIFY taskbarChanged)
    Q_PROPERTY(bool taskbarShowDate READ taskbarShowDate WRITE setTaskbarShowDate NOTIFY taskbarChanged)
    Q_PROPERTY(bool taskbarShowWorkspaces READ taskbarShowWorkspaces WRITE setTaskbarShowWorkspaces NOTIFY taskbarChanged)
    Q_PROPERTY(bool taskbarShowStatus READ taskbarShowStatus WRITE setTaskbarShowStatus NOTIFY taskbarChanged)
    Q_PROPERTY(QStringList taskbarHiddenStatus READ taskbarHiddenStatus NOTIFY taskbarChanged)
    Q_PROPERTY(int defaultTaskbarHeight READ defaultTaskbarHeight CONSTANT)
    Q_PROPERTY(int defaultTaskbarIconSize READ defaultTaskbarIconSize CONSTANT)
    // The top bar's status icons, as {key, label}, in their persisted order.
    Q_PROPERTY(QVariantList statusItems READ statusItems NOTIFY statusItemsChanged)
    Q_PROPERTY(int iconSize READ iconSize WRITE setIconSize NOTIFY iconSizeChanged)
    Q_PROPERTY(int panelPadding READ panelPadding WRITE setPanelPadding NOTIFY panelPaddingChanged)
    Q_PROPERTY(int itemSpacing READ itemSpacing WRITE setItemSpacing NOTIFY itemSpacingChanged)
    Q_PROPERTY(QString hoverEffect READ hoverEffect WRITE setHoverEffect NOTIFY hoverEffectChanged)
    Q_PROPERTY(double magnificationScale READ magnificationScale WRITE setMagnificationScale NOTIFY magnificationScaleChanged)
    Q_PROPERTY(double magnificationRadius READ magnificationRadius WRITE setMagnificationRadius NOTIFY magnificationRadiusChanged)
    Q_PROPERTY(int edgeMargin READ edgeMargin WRITE setEdgeMargin NOTIFY edgeMarginChanged)
    Q_PROPERTY(QString position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(bool floating READ floating WRITE setFloating NOTIFY floatingChanged)
    Q_PROPERTY(int cornerRadius READ cornerRadius WRITE setCornerRadius NOTIFY cornerRadiusChanged)
    Q_PROPERTY(QString autoHide READ autoHide WRITE setAutoHide NOTIFY autoHideChanged)
    Q_PROPERTY(QString indicatorStyle READ indicatorStyle WRITE setIndicatorStyle NOTIFY indicatorStyleChanged)
    Q_PROPERTY(int indicatorSize READ indicatorSize WRITE setIndicatorSize NOTIFY indicatorSizeChanged)
    Q_PROPERTY(QString hoverIndicator READ hoverIndicator WRITE setHoverIndicator NOTIFY hoverIndicatorChanged)
    Q_PROPERTY(int hoverIndicatorStrength READ hoverIndicatorStrength WRITE setHoverIndicatorStrength NOTIFY hoverIndicatorStrengthChanged)
    Q_PROPERTY(QString pressEffect READ pressEffect WRITE setPressEffect NOTIFY pressEffectChanged)
    Q_PROPERTY(int pressEffectStrength READ pressEffectStrength WRITE setPressEffectStrength NOTIFY pressEffectStrengthChanged)
    Q_PROPERTY(bool minimizedThumbnailsEnabled READ minimizedThumbnailsEnabled WRITE setMinimizedThumbnailsEnabled NOTIFY minimizedThumbnailsEnabledChanged)
    Q_PROPERTY(bool windowPreviewsEnabled READ windowPreviewsEnabled WRITE setWindowPreviewsEnabled NOTIFY windowPreviewsEnabledChanged)
    Q_PROPERTY(bool minimizeToApplication READ minimizeToApplication WRITE setMinimizeToApplication NOTIFY minimizeToApplicationChanged)
    Q_PROPERTY(bool separateUnpinnedApps READ separateUnpinnedApps WRITE setSeparateUnpinnedApps NOTIFY separateUnpinnedAppsChanged)
    Q_PROPERTY(bool showTrash READ showTrash WRITE setShowTrash NOTIFY showTrashChanged)
    Q_PROPERTY(bool animationsEnabled READ animationsEnabled WRITE setAnimationsEnabled NOTIFY animationsEnabledChanged)
    Q_PROPERTY(double animationSpeed READ animationSpeed WRITE setAnimationSpeed NOTIFY animationSpeedChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(bool pendingWrite READ pendingWrite NOTIFY pendingWriteChanged)
    Q_PROPERTY(bool isDefault READ isDefault NOTIFY isDefaultChanged)
    Q_PROPERTY(int defaultIconSize READ defaultIconSize CONSTANT)
    Q_PROPERTY(int defaultPanelPadding READ defaultPanelPadding CONSTANT)
    Q_PROPERTY(int defaultItemSpacing READ defaultItemSpacing CONSTANT)
    Q_PROPERTY(double defaultMagnificationScale READ defaultMagnificationScale CONSTANT)
    Q_PROPERTY(double defaultMagnificationRadius READ defaultMagnificationRadius CONSTANT)
    Q_PROPERTY(int defaultEdgeMargin READ defaultEdgeMargin CONSTANT)
    Q_PROPERTY(int defaultCornerRadius READ defaultCornerRadius CONSTANT)
    Q_PROPERTY(int defaultIndicatorSize READ defaultIndicatorSize CONSTANT)
    Q_PROPERTY(int defaultHoverIndicatorStrength READ defaultHoverIndicatorStrength CONSTANT)
    Q_PROPERTY(int defaultPressEffectStrength READ defaultPressEffectStrength CONSTANT)
    Q_PROPERTY(double defaultAnimationSpeed READ defaultAnimationSpeed CONSTANT)
    Q_PROPERTY(bool canUndoRestore READ canUndoRestore NOTIFY canUndoRestoreChanged)

public:
    explicit SettingsDockController(const QString &configPath = {}, QObject *parent = nullptr);
    ~SettingsDockController() override;

    QString configPath() const { return m_configPath; }
    QByteArray livePreviewPayload() const;
    int iconSize() const { return m_config.iconSize; }
    int panelPadding() const { return m_config.panelPadding; }
    int itemSpacing() const { return m_config.itemSpacing; }
    QString hoverEffect() const { return m_config.hoverEffect; }
    double magnificationScale() const { return m_config.magnificationScale; }
    double magnificationRadius() const { return m_config.magnificationRadius; }
    int edgeMargin() const { return m_config.edgeMargin; }
    QString position() const { return m_config.position; }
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
    bool minimizeToApplication() const { return m_config.minimizeToApplication; }
    bool separateUnpinnedApps() const { return m_config.separateUnpinnedApps; }
    bool showTrash() const { return m_config.showTrash; }
    QString style() const { return m_config.style; }
    int taskbarHeight() const { return m_config.taskbarHeight; }
    int taskbarIconSize() const { return m_config.taskbarIconSize; }
    QString taskbarAlignment() const { return m_config.taskbarAlignment; }
    QString taskbarClickAnimation() const { return m_config.taskbarClickAnimation; }
    QString taskbarLaunchAnimation() const { return m_config.taskbarLaunchAnimation; }
    QString startMenuStyle() const { return m_config.startMenuStyle; }
    bool startMenuExitToScreenEdge() const { return m_config.startMenuExitToScreenEdge; }
    bool startMenuShowRecommended() const { return m_config.startMenuShowRecommended; }
    int launchpadBlurPasses() const { return m_config.launchpadBlurPasses; }
    bool taskbarShowClock() const { return m_config.taskbarShowClock; }
    bool taskbarShowDate() const { return m_config.taskbarShowDate; }
    bool taskbarShowStatus() const { return m_config.taskbarShowStatus; }
    bool taskbarShowWorkspaces() const { return m_config.taskbarShowWorkspaces; }
    QStringList taskbarHiddenStatus() const { return m_config.taskbarHiddenStatus; }
    int defaultTaskbarHeight() const { return DockConfig::defaults().taskbarHeight; }
    int defaultTaskbarIconSize() const { return DockConfig::defaults().taskbarIconSize; }
    QVariantList statusItems() const;
    bool animationsEnabled() const { return m_config.animationsEnabled; }
    double animationSpeed() const { return m_config.animationSpeed; }
    QString lastError() const { return m_lastError; }
    bool pendingWrite() const { return m_pendingWrite; }
    bool isDefault() const { return m_isDefault; }
    int defaultIconSize() const { return DockConfig::defaults().iconSize; }
    int defaultPanelPadding() const { return DockConfig::defaults().panelPadding; }
    int defaultItemSpacing() const { return DockConfig::defaults().itemSpacing; }
    double defaultMagnificationScale() const { return DockConfig::defaults().magnificationScale; }
    double defaultMagnificationRadius() const { return DockConfig::defaults().magnificationRadius; }
    int defaultEdgeMargin() const { return DockConfig::defaults().edgeMargin; }
    int defaultCornerRadius() const { return DockConfig::defaults().cornerRadius; }
    int defaultIndicatorSize() const { return DockConfig::defaults().indicatorSize; }
    int defaultHoverIndicatorStrength() const { return DockConfig::defaults().hoverIndicatorStrength; }
    int defaultPressEffectStrength() const { return DockConfig::defaults().pressEffectStrength; }
    double defaultAnimationSpeed() const { return DockConfig::defaults().animationSpeed; }
    bool canUndoRestore() const { return m_canUndoRestore; }

public slots:
    void setIconSize(int value);
    void setPanelPadding(int value);
    void setItemSpacing(int value);
    void setHoverEffect(const QString &value);
    void setMagnificationScale(double value);
    void setMagnificationRadius(double value);
    void setEdgeMargin(int value);
    void setPosition(const QString &value);
    void setFloating(bool value);
    void setCornerRadius(int value);
    void setAutoHide(const QString &value);
    void setIndicatorStyle(const QString &value);
    void setIndicatorSize(int value);
    void setHoverIndicator(const QString &value);
    void setHoverIndicatorStrength(int value);
    void setPressEffect(const QString &value);
    void setPressEffectStrength(int value);
    void setMinimizedThumbnailsEnabled(bool value);
    void setWindowPreviewsEnabled(bool value);
    void setMinimizeToApplication(bool value);
    void setSeparateUnpinnedApps(bool value);
    void setShowTrash(bool value);
    void setStyle(const QString &value);
    void setTaskbarHeight(int value);
    void setTaskbarIconSize(int value);
    void setTaskbarAlignment(const QString &value);
    void setTaskbarClickAnimation(const QString &value);
    void setTaskbarLaunchAnimation(const QString &value);
    void setStartMenuStyle(const QString &value);
    void setStartMenuExitToScreenEdge(bool value);
    void setStartMenuShowRecommended(bool value);
    void setLaunchpadBlurPasses(int value);
    void setTaskbarShowClock(bool value);
    void setTaskbarShowDate(bool value);
    void setTaskbarShowStatus(bool value);
    void setTaskbarShowWorkspaces(bool value);
    Q_INVOKABLE void setStatusItemHidden(const QString &key, bool hidden);
    Q_INVOKABLE void refreshStatusItems();
    void setAnimationsEnabled(bool value);
    void setAnimationSpeed(double value);
    void refresh();
    Q_INVOKABLE void flush();
    Q_INVOKABLE void restoreDefaults();
    Q_INVOKABLE void undoRestore();

signals:
    void iconSizeChanged();
    void panelPaddingChanged();
    void itemSpacingChanged();
    void hoverEffectChanged();
    void magnificationScaleChanged();
    void magnificationRadiusChanged();
    void edgeMarginChanged();
    void positionChanged();
    void floatingChanged();
    void cornerRadiusChanged();
    void autoHideChanged();
    void indicatorStyleChanged();
    void indicatorSizeChanged();
    void hoverIndicatorChanged();
    void hoverIndicatorStrengthChanged();
    void pressEffectChanged();
    void pressEffectStrengthChanged();
    void minimizedThumbnailsEnabledChanged();
    void windowPreviewsEnabledChanged();
    void minimizeToApplicationChanged();
    void separateUnpinnedAppsChanged();
    void showTrashChanged();
    void styleChanged();
    void taskbarChanged();
    void statusItemsChanged();
    void animationsEnabledChanged();
    void animationSpeedChanged();
    void configChanged();
    void lastErrorChanged();
    void pendingWriteChanged();
    void isDefaultChanged();
    void canUndoRestoreChanged();

private:
    static bool samePersonalization(const DockConfig &left, const DockConfig &right);
    static bool sameConfig(const DockConfig &left, const DockConfig &right);
    void applyLocalConfig(const DockConfig &config);
    void scheduleWrite();
    void setLastError(const QString &error);
    void addPathWithParents(const QString &path);
    void setFieldConfig(const DockConfig &config);
    bool refreshFromDisk();
    bool flushPendingWrite();
    void clearUndoRestore();

    QString m_configPath;
    QStringList m_statusOrder;
    DockConfig m_config;
    DockConfig m_lastPersisted;
    QString m_lastError;
    bool m_pendingWrite = false;
    bool m_isDefault = true;
    bool m_canUndoRestore = false;
    DockConfig m_restoreSnapshot;
    QFileSystemWatcher m_watcher;
    QTimer m_refreshDebounce;
    QTimer m_writeDebounce;
    QTimer m_restoreUndoTimer;
};
