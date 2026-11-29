import QtQuick

QtObject {
    id: root

    property string typographySurface: ""
    // Theme state object (ThemeController or a proxy of it, such as the
    // Settings State singleton).
    property var state: typeof ThemeController === "undefined" ? null : ThemeController
    readonly property ThemeTokens tokens: ThemeTokens { state: root.state; typographySurface: root.typographySurface }
    readonly property var typography: tokens.typography
    readonly property bool isLight: !!state && state.themeMode === 1
    readonly property bool isTransparent: !state || state.shellStyle === 0
    readonly property bool isDefault: !!state && state.shellStyle === 1
    readonly property bool isFrosted: !!state && state.shellStyle === 2
    readonly property var backdropMaterial: state && state.backdropMaterial ? state.backdropMaterial : ({})
    readonly property bool backdropBlurEnabled: isFrosted && (backdropMaterial.enabled ?? true)
    readonly property int blurPasses: backdropMaterial.blurPasses ?? 3
    readonly property real blurSigma: backdropBlurEnabled ? (backdropMaterial.blurSigma ?? 0) : 0
    readonly property real blurSaturation: backdropMaterial.saturation ?? 1
    readonly property real blurNoise: backdropMaterial.noise ?? 0
    readonly property real borderWidth: tokens.value("contextMenuBorderWidth", 1)

    // Single owner of the shell color palette. Bar and context-menu theme
    // objects delegate here; keep these fallbacks identical to the Borealis
    // policy they were derived from.
    readonly property color background: tokens.value("shellBackground", isLight
        ? (isDefault ? Qt.rgba(0.985, 0.987, 0.994, 0.92)
            : isFrosted ? Qt.rgba(0.96, 0.985, 1, 0.30)
            : Qt.rgba(1, 1, 1, 0.16))
        : (isDefault ? Qt.rgba(0.10, 0.10, 0.11, 0.96)
            : Qt.rgba(0, 0, 0, 0.06)))
    readonly property color surface: tokens.value("shellSurface", isLight
        ? (isDefault ? Qt.rgba(1, 1, 1, 0.86)
            : isFrosted ? Qt.rgba(0.98, 0.99, 1, 0.38)
            : Qt.rgba(1, 1, 1, 0.22))
        : (isDefault ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.06)))
    readonly property color surfaceElevated: tokens.value("shellSurfaceElevated", isLight
        ? (isDefault ? Qt.rgba(0.98, 0.98, 0.99, 1)
            : Qt.rgba(0.98, 0.98, 0.99, 0.92))
        : (isDefault ? Qt.rgba(0.11, 0.11, 0.12, 1)
            : Qt.rgba(0.11, 0.11, 0.12, 0.92)))
    // Tooltip materials are intentionally separate from the existing Shell
    // surfaces: Frosted keeps a visible backdrop contribution, while
    // Transparent follows the lighter existing Shell surface tint.
    readonly property color tooltipSurface: tokens.value("tooltipSurface", isDefault ? surfaceElevated
        : isFrosted
            ? (isLight ? Qt.rgba(0.985, 0.99, 1, 0.44)
                       : Qt.rgba(0.055, 0.065, 0.08, 0.46))
            : surface)
    readonly property color border: tokens.value("shellBorder", isLight
        ? (isDefault ? Qt.rgba(0, 0, 0, 0.12)
            : isFrosted ? Qt.rgba(0, 0, 0, 0.10)
            : Qt.rgba(0, 0, 0, 0.08))
        : (isDefault ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(1, 1, 1, 0.14)))
    readonly property color tooltipBorder: tokens.value("tooltipBorder", isDefault ? border
        : Qt.rgba(border.r, border.g, border.b, border.a * 0.72))
    readonly property color borderHover: tokens.value("shellBorderHover", isLight
        ? Qt.rgba(0, 0, 0, 0.20) : Qt.rgba(1, 1, 1, 0.28))
    readonly property color textActive: tokens.value("shellTextActive", isLight
        ? Qt.rgba(0.04, 0.05, 0.06, 0.96) : "#ffffff")
    readonly property color shadow: tokens.value("shellShadow", isLight
        ? Qt.rgba(0, 0, 0, 0.22) : Qt.rgba(0, 0, 0, 0.48))
    readonly property color tooltipShadow: tokens.value("tooltipShadow",
        Qt.rgba(shadow.r, shadow.g, shadow.b, shadow.a * 0.55))
    readonly property color hover: tokens.value("shellHover", isLight
        ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.08))
    readonly property color pressed: tokens.value("shellPressed", isLight
        ? Qt.rgba(0, 0, 0, 0.085) : Qt.rgba(1, 1, 1, 0.12))
    readonly property color active: tokens.value("shellActive", isLight
        ? Qt.rgba(0, 122, 255, 0.14) : Qt.rgba(1, 1, 1, 0.15))
    readonly property color separator: tokens.value("shellSeparator", isLight
        ? (isDefault ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(0, 0, 0, 0.065))
        : Qt.rgba(1, 1, 1, 0.08))
    readonly property color textMain: tokens.value("shellTextMain", isLight
        ? Qt.rgba(0.05, 0.06, 0.07, 0.94) : "#f5f5f7")
    readonly property color textSecondary: tokens.value("shellTextSecondary", isLight
        ? Qt.rgba(0.13, 0.15, 0.18, 0.68) : Qt.rgba(1, 1, 1, 0.60))
    readonly property color textLight: tokens.value("shellTextLight", isLight
        ? Qt.rgba(0.08, 0.09, 0.11, 0.86) : "#e0e0e5")
    readonly property color textDim: tokens.value("shellTextDim", isLight
        ? Qt.rgba(0.13, 0.15, 0.18, 0.54) : Qt.rgba(1, 1, 1, 0.65))
    readonly property color iconMain: tokens.value("shellIconMain", isLight
        ? Qt.rgba(0.10, 0.11, 0.13, 0.68) : Qt.rgba(1, 1, 1, 0.65))
    readonly property color iconActive: tokens.value("shellIconActive", isLight
        ? Qt.rgba(0.03, 0.04, 0.05, 0.96) : "#ffffff")
    readonly property color iconMuted: tokens.value("shellIconMuted", isLight
        ? Qt.rgba(0.13, 0.15, 0.18, 0.32) : Qt.rgba(1, 1, 1, 0.25))
    readonly property color iconWarning: tokens.value("shellIconWarning", "#ff375f")
    readonly property color iconAccent: tokens.value("shellIconAccent",
        state && state.accentHex ? state.accentHex : "#60aaff")
    readonly property color workspaceActive: tokens.value("workspaceActive", isLight
        ? Qt.rgba(0.05, 0.06, 0.07, 0.88) : "#ffffff")
    readonly property color workspaceInactive: tokens.value("workspaceInactive", isLight
        ? Qt.rgba(0.05, 0.06, 0.07, 0.22) : Qt.rgba(1, 1, 1, 0.22))

    readonly property real radiusLarge: tokens.value("shellRadiusLarge", 14)
    readonly property real radiusMedium: tokens.value("shellRadiusMedium", 8)
    readonly property real radiusSmall: tokens.value("shellRadiusSmall", 6)
    readonly property real controlRadius: tokens.value("shellControlRadius", 10)
    readonly property real tileRadius: tokens.value("shellTileRadius", 12)
    readonly property real pillRadius: tokens.value("shellPillRadius", 999)
    readonly property int workspaceDotSize: 10
    readonly property int workspaceActiveWidth: 32
    readonly property string fontFamily: typography.role("label").family
    readonly property int fontSizeCaption: typography.role("caption").pixelSize
    readonly property int tooltipFontSize: typography.role("label").pixelSize
}
