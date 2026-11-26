#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

struct DockConfig {
    // "dock" (floating macOS-style Dock) or "taskbar" (full-width bar).
    QString style = QStringLiteral("dock");
    // Taskbar style only.
    int taskbarHeight = 48;
    int taskbarIconSize = 28;
    QString taskbarAlignment = QStringLiteral("center");
    // "shrink", "bounce" or "none".
    QString taskbarClickAnimation = QStringLiteral("shrink");
    // "bounce", "pulse" or "none".
    QString taskbarLaunchAnimation = QStringLiteral("bounce");
    bool taskbarShowClock = true;
    bool taskbarShowDate = true;
    // The top bar's status icons (network, Bluetooth, volume, tray) live in
    // the taskbar instead of the top bar.
    bool taskbarShowStatus = true;
    bool taskbarShowWorkspaces = true;
    QStringList taskbarHiddenStatus;
    // The Start menu the taskbar's Start button opens: "launcher" (macOS 27
    // Apps), "launchpad" (macOS Sequoia), "windows10" or "windows11".
    QString startMenuStyle = QStringLiteral("launcher");
    bool startMenuExitToScreenEdge = false;
    bool startMenuShowRecommended = true;
    // Look of the panel Start menus (windows10/windows11): "astrea" follows
    // the shell material; "windows" is the Windows-like acrylic look. Not in
    // Settings yet: set it in dock.json.
    QString startMenuTheme = QStringLiteral("astrea");
    int launchpadBlurPasses = 5;
    int iconSize = 56;
    // Deprecated source compatibility field. New code uses edgeMargin.
    int bottomMargin = 6;
    int panelPadding = 7;
    int itemSpacing = 0;
    QString hoverEffect = QStringLiteral("magnification");
    double magnificationScale = 1.6;
    double magnificationRadius = 2.5;
    int edgeMargin = 6;
    QString position = QStringLiteral("bottom");
    bool floating = true;
    int cornerRadius = 20;
    QString autoHide = QStringLiteral("never");
    QString indicatorStyle = QStringLiteral("dot");
    int indicatorSize = 4;
    QString hoverIndicator = QStringLiteral("none");
    int hoverIndicatorStrength = 12;
    QString pressEffect = QStringLiteral("darken");
    int pressEffectStrength = 30;
    bool minimizedThumbnailsEnabled = true;
    bool windowPreviewsEnabled = true;
    bool minimizeToApplication = false;
    bool separateUnpinnedApps = true;
    bool showTrash = true;
    bool animationsEnabled = true;
    double animationSpeed = 1.0;
    QStringList pins;

    static DockConfig defaults();

    bool taskbar() const { return style == QStringLiteral("taskbar"); }
    int effectiveEdgeMargin() const { return !taskbar() && floating ? edgeMargin : 0; }
};

namespace DockConfigCodec {

inline constexpr qint64 kMaximumConfigBytes = 1024LL * 1024LL;
inline constexpr int kMaximumPins = 256;
inline constexpr int kMaximumPinLength = 255;
inline constexpr int kMaximumHiddenStatus = 128;

struct JsonResult {
    QJsonObject object;
    bool exists = false;
    QString error;
};

JsonResult readJsonObject(const QString &path);
DockConfig parse(const QJsonObject &object, QStringList *errors = nullptr);
bool validDesktopFileName(const QString &fileName);
bool validatePinList(const QStringList &pins, QString *errorOut = nullptr);
bool validateConfig(const DockConfig &config, QString *errorOut = nullptr);
QJsonObject patchKnownFields(const QJsonObject &source, const DockConfig &config,
                             bool includePins);

} // namespace DockConfigCodec
