#pragma once

#include "core/navigation/SettingsNavigationModel.hpp"
#include "services/desktop/DesktopControllers.hpp"
#include "services/assets/SettingsIconResolver.hpp"
#include "services/audio/SettingsSpatialAudioController.hpp"
#include "services/network/SettingsFirewallStatus.hpp"
#include "services/network/SettingsFirewallManager.hpp"
#include "services/dock/SettingsDockController.hpp"
#include "services/profile/SettingsUserProfile.hpp"
#include "services/wallpaper/SettingsWallpaperController.hpp"
#include "screenshot/ScreenshotConfiguration.hpp"
#include "system/audio/AudioService.hpp"
#include "system/bluetooth/BluetoothService.hpp"
#include "system/network/NetworkService.hpp"

#include <astrea_settings_backend/src/animation/qobject.cxxqt.h>
#include <astrea_settings_backend/src/appearance/qobject.cxxqt.h>
#include <astrea_settings_backend/src/display/qobject.cxxqt.h>
#include <astrea_settings_backend/src/icons/qobject.cxxqt.h>
#include <astrea_settings_backend/src/gaming/qobject.cxxqt.h>
#include <astrea_settings_backend/src/night_shift/qobject.cxxqt.h>
#include <astrea_settings_backend/src/performance/qobject.cxxqt.h>
#include <astrea_settings_backend/src/visual_effects/qobject.cxxqt.h>

#include <QObject>
#include <QCache>
#include <QJsonObject>
#include <QTimer>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <memory>

class SettingsController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(SettingsNavigationModel *navigationModel READ navigationModel CONSTANT)
    Q_PROPERTY(QString currentDestinationId READ currentDestinationId NOTIFY navigationChanged)
    Q_PROPERTY(QString selectedSidebarId READ selectedSidebarId NOTIFY navigationChanged)
    Q_PROPERTY(QString navigationIconTheme READ navigationIconTheme NOTIFY navigationIconThemeChanged)
    Q_PROPERTY(QString navigationIconWeight READ navigationIconWeight NOTIFY navigationIconWeightChanged)
    Q_PROPERTY(QString visualTheme READ visualTheme NOTIFY visualThemeChanged)
    Q_PROPERTY(QVariantMap currentDestination READ currentDestination NOTIFY navigationChanged)
    Q_PROPERTY(QVariantList currentDestinationChildren READ currentDestinationChildren NOTIFY navigationChanged)
    Q_PROPERTY(QUrl selectedPageSource READ selectedPageSource NOTIFY navigationChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY historyChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY historyChanged)
    Q_PROPERTY(QString userName READ userName NOTIFY userProfileChanged)
    Q_PROPERTY(QUrl avatarUrl READ avatarUrl NOTIFY userProfileChanged)
    Q_PROPERTY(bool isSudo READ isSudo CONSTANT)
    Q_PROPERTY(SettingsWallpaperController *wallpaper READ wallpaper CONSTANT)
    Q_PROPERTY(SettingsDockController *dock READ dock CONSTANT)
    Q_PROPERTY(SettingsAnimationController *animations READ animations CONSTANT)
    Q_PROPERTY(SettingsAppearanceController *appearance READ appearance CONSTANT)
    Q_PROPERTY(SettingsIconsController *icons READ icons CONSTANT)
    Q_PROPERTY(SettingsVisualEffectsController *visualEffects READ visualEffects CONSTANT)
    Q_PROPERTY(SettingsDisplayController *display READ display CONSTANT)
    Q_PROPERTY(SettingsRegionController *region READ region CONSTANT)
    Q_PROPERTY(SettingsApplicationsController *applications READ applications CONSTANT)
    Q_PROPERTY(SettingsProfileController *profile READ profile CONSTANT)
    Q_PROPERTY(SettingsGamingController *gaming READ gaming CONSTANT)
    Q_PROPERTY(SettingsPerformanceController *performance READ performance CONSTANT)
    Q_PROPERTY(SettingsNightShiftController *nightShift READ nightShift CONSTANT)
    Q_PROPERTY(ScreenshotConfiguration *screenshots READ screenshots CONSTANT)
    Q_PROPERTY(Astrea::System::BluetoothService *bluetooth READ bluetooth CONSTANT)
    Q_PROPERTY(Astrea::System::AudioService *audio READ audio CONSTANT)
    Q_PROPERTY(Astrea::System::NetworkService *network READ network CONSTANT)
    Q_PROPERTY(SettingsFirewallStatus *firewall READ firewall CONSTANT)
    Q_PROPERTY(SettingsFirewallManager *firewallManager READ firewallManager CONSTANT)
    Q_PROPERTY(SettingsSpatialAudioController *spatialAudio READ spatialAudio CONSTANT)

public:
    explicit SettingsController(QObject *parent = nullptr);
    ~SettingsController() override;
    explicit SettingsController(SettingsUserProfile userProfile, QObject *parent = nullptr);
    SettingsController(std::unique_ptr<SettingsNavigationModel> navigationModel,
                       SettingsUserProfile userProfile,
                       SettingsIconResolver iconResolver,
                       std::unique_ptr<Astrea::System::BluetoothService> bluetoothService = {},
                       std::unique_ptr<Astrea::System::AudioService> audioService = {},
                       std::unique_ptr<Astrea::System::NetworkService> networkService = {},
                       QObject *parent = nullptr);

    SettingsNavigationModel *navigationModel();
    QString currentDestinationId() const;
    QString selectedSidebarId() const;
    QString navigationIconTheme() const { return m_navigationIconTheme; }
    QString navigationIconWeight() const { return m_navigationIconWeight; }
    QString visualTheme() const { return m_visualTheme; }
    Q_INVOKABLE QVariantList availableVisualThemes() const;
    Q_INVOKABLE QVariantList availableNavigationIconPacks() const;
    QVariantMap currentDestination() const;
    QVariantList currentDestinationChildren() const;
    QUrl selectedPageSource() const;
    bool canGoBack() const;
    bool canGoForward() const;
    QString userName() const;
    QUrl avatarUrl() const;
    bool isSudo() const;
    SettingsWallpaperController *wallpaper() const { return m_wallpaperController.get(); }
    SettingsDockController *dock() const { return m_dockController.get(); }
    SettingsAnimationController *animations() const { return m_animationController.get(); }
    SettingsAppearanceController *appearance() const { return m_appearanceController.get(); }
    SettingsIconsController *icons() const { return m_iconsController.get(); }
    SettingsVisualEffectsController *visualEffects() const { return m_visualEffectsController.get(); }
    SettingsDisplayController *display() const { return m_displayController.get(); }
    SettingsRegionController *region() const { return m_region.get(); }
    SettingsApplicationsController *applications() const { return m_applications.get(); }
    SettingsProfileController *profile() const { return m_profile.get(); }
    SettingsGamingController *gaming() const { return m_gamingController.get(); }
    SettingsPerformanceController *performance() const { return m_performanceController.get(); }
    SettingsNightShiftController *nightShift() const { return m_nightShiftController.get(); }
    Q_INVOKABLE bool copyGamingLaunchCommand();
    ScreenshotConfiguration *screenshots() const { return m_screenshotConfiguration.get(); }
    Astrea::System::BluetoothService *bluetooth() const { return m_bluetoothService.get(); }
    Astrea::System::AudioService *audio() const { return m_audioService.get(); }
    Astrea::System::NetworkService *network() const { return m_networkService.get(); }
    SettingsFirewallStatus *firewall() const { return m_firewallStatus.get(); }
    SettingsFirewallManager *firewallManager() const { return m_firewallManager.get(); }
    SettingsSpatialAudioController *spatialAudio() const { return m_spatialAudioController.get(); }

    Q_INVOKABLE QVariantList connectedHardwareDevices() const;
    Q_INVOKABLE bool navigateTo(const QString &id);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE bool screenshotDemoCommand(const QString &action);
    Q_INVOKABLE QUrl iconUrl(const QString &iconKey, const QString &iconTheme) const;
    Q_INVOKABLE bool setNavigationIconTheme(const QString &theme);
    Q_INVOKABLE bool setNavigationIconWeight(const QString &weight);
    Q_INVOKABLE bool setVisualTheme(const QString &id);
    Q_INVOKABLE QUrl iconUrlForWeight(const QString &iconKey, const QString &iconTheme,
                                     const QString &weight) const;
    // Materialize a colorized vector at source without GPU layer re-rasterization.
    Q_INVOKABLE QUrl tintedSymbolUrl(const QString &iconKey, const QString &iconTheme,
                                     const QString &weight, const QString &hexColor) const;
    Q_INVOKABLE QUrl tintedSymbolSource(const QUrl &source, const QString &hexColor) const;

signals:
    void userProfileChanged();
    void navigationChanged();
    void historyChanged();
    void navigationIconThemeChanged();
    void navigationIconWeightChanged();
    void visualThemeChanged();

private:
    static constexpr int kMaximumHistoryEntries = 64;

    bool setCurrentDestination(const QString &id);
    void appendHistory(const QString &id);
    void publishScreenshotPreviewState();
    void publishDockPreviewState();
    void syncDockOnExit();

    // Bound vector URL cache: one SVG+color transformation per source revision.
    mutable QCache<QString, QUrl> m_tintedSymbolCache{256};
    std::unique_ptr<SettingsNavigationModel> m_navigationModel;
    const SettingsUserProfile m_userProfile;
    const SettingsIconResolver m_iconResolver;
    QString m_navigationIconTheme = QStringLiteral("lucide");
    QString m_navigationIconWeight = QStringLiteral("regular");
    QJsonObject m_navigationIconOverrides;
    QString m_visualTheme = QStringLiteral("astrea");
    std::unique_ptr<Astrea::System::BluetoothService> m_bluetoothService;
    std::unique_ptr<Astrea::System::AudioService> m_audioService;
    std::unique_ptr<Astrea::System::NetworkService> m_networkService;
    std::unique_ptr<SettingsFirewallStatus> m_firewallStatus;
    std::unique_ptr<SettingsFirewallManager> m_firewallManager;
    std::unique_ptr<SettingsSpatialAudioController> m_spatialAudioController;
    std::unique_ptr<SettingsWallpaperController> m_wallpaperController;
    std::unique_ptr<SettingsDockController> m_dockController;
    std::unique_ptr<SettingsAnimationController> m_animationController;
    std::unique_ptr<SettingsAppearanceController> m_appearanceController;
    std::unique_ptr<SettingsIconsController> m_iconsController;
    std::unique_ptr<SettingsVisualEffectsController> m_visualEffectsController;
    std::unique_ptr<SettingsDisplayController> m_displayController;
    std::unique_ptr<SettingsRegionController> m_region;
    std::unique_ptr<SettingsApplicationsController> m_applications;
    std::unique_ptr<SettingsProfileController> m_profile;
    std::unique_ptr<SettingsGamingController> m_gamingController;
    std::unique_ptr<SettingsPerformanceController> m_performanceController;
    std::unique_ptr<SettingsNightShiftController> m_nightShiftController;
    std::unique_ptr<ScreenshotConfiguration> m_screenshotConfiguration;
    QTimer m_screenshotPreviewUpdate;
    QTimer m_dockPreviewUpdate;
    bool m_screenshotDemoActive = false;
    QString m_currentDestinationId;
    QString m_selectedSidebarId;
    QVector<QString> m_history;
    int m_historyIndex = -1;
};
