import QtQuick
import Astrea.Shared as Shared

// Colours, radii and fills shared by the panel Start menus (W10, W11).
// "astrea" (default) takes everything from the shell material, so the menu
// matches Spotlight, the bars and the context menus: user accent, shell
// style (transparent/default/frosted), rounded cards. "windows" keeps the
// Windows-like acrylic look; it is selectable only through dock.json
// (startMenuTheme) until it is polished.
QtObject {
    id: palette

    required property Shared.ShellMaterialTheme material
    // "windows10" or "windows11": which Windows look the "windows" theme copies.
    required property string variant

    readonly property string theme: typeof DockController !== "undefined" && DockController
        && DockController.startMenuTheme ? DockController.startMenuTheme : "astrea"
    readonly property bool astrea: theme !== "windows"
    readonly property bool w10: variant === "windows10"
    readonly property bool dark: !material.isLight

    // Panel.
    readonly property real panelRadius: astrea ? material.tokens.value("spotlightRadius", 24) : w10 ? 0 : 8
    readonly property color panelColor: astrea ? material.background
        : w10 ? (dark ? Qt.rgba(0.12, 0.12, 0.12, 0.88) : Qt.rgba(0.9, 0.9, 0.9, 0.9))
        : (dark ? Qt.rgba(0.125, 0.125, 0.125, 0.86) : Qt.rgba(0.953, 0.953, 0.953, 0.88))
    readonly property color panelBorder: astrea ? material.border : w10 ? "transparent" : strokeColor
    readonly property real panelBorderWidth: astrea || !w10 ? 1 : 0
    // Opaque layers drawn over the panel content (letter index, open rail).
    readonly property color overlayColor: astrea ? material.surfaceElevated
        : w10 ? (dark ? Qt.rgba(0.12, 0.12, 0.12, 0.98) : Qt.rgba(0.9, 0.9, 0.9, 0.98))
        : (dark ? Qt.rgba(0.125, 0.125, 0.125, 0.97) : Qt.rgba(0.953, 0.953, 0.953, 0.97))
    readonly property color railColor: astrea ? material.surfaceElevated
        : dark ? Qt.rgba(0.16, 0.16, 0.16, 0.98) : Qt.rgba(0.95, 0.95, 0.95, 0.98)
    // Inset cards (search detail, footer band).
    readonly property color cardColor: astrea ? material.surface
        : w10 ? (dark ? Qt.rgba(1, 1, 1, 0.05) : Qt.rgba(1, 1, 1, 0.5))
        : (dark ? Qt.rgba(1, 1, 1, 0.035) : Qt.rgba(1, 1, 1, 0.6))
    readonly property color footerColor: astrea ? "transparent"
        : dark ? Qt.rgba(0, 0, 0, 0.16) : Qt.rgba(0, 0, 0, 0.03)

    // Controls.
    readonly property real controlRadius: astrea ? material.controlRadius : w10 ? 0 : 4
    readonly property real tileRadius: astrea ? material.tileRadius : w10 ? 0 : 4
    readonly property real cardRadius: astrea ? material.radiusLarge : w10 ? 0 : 8
    readonly property real menuRadius: astrea ? material.radiusLarge : w10 ? 0 : 8

    readonly property color accent: astrea ? material.iconAccent
        : w10 ? "#0078d7" : dark ? "#4cc2ff" : "#005fb8"
    readonly property color textMain: astrea ? material.textMain
        : dark ? "#ffffff" : w10 ? "#000000" : "#1b1b1b"
    readonly property color textSecondary: astrea ? material.textSecondary
        : dark ? Qt.rgba(1, 1, 1, w10 ? 0.6 : 0.66) : Qt.rgba(0, 0, 0, w10 ? 0.6 : 0.62)
    readonly property color glyphColor: astrea ? material.iconActive : textMain
    readonly property color hoverFill: astrea ? material.hover
        : w10 ? (dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.08))
        : (dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.04))
    readonly property color pressFill: astrea ? material.pressed
        : w10 ? (dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.14))
        : (dark ? Qt.rgba(1, 1, 1, 0.04) : Qt.rgba(0, 0, 0, 0.03))
    readonly property color selectionFill: astrea ? material.active
        : dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05)
    readonly property color strokeColor: astrea ? material.separator
        : w10 ? Qt.rgba(1, 1, 1, 0.12) : dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.08)
    readonly property color buttonFill: astrea ? material.surface
        : dark ? Qt.rgba(1, 1, 1, 0.045) : Qt.rgba(1, 1, 1, 0.7)
    readonly property color buttonBorder: astrea ? "transparent" : strokeColor

    // W10 tiles and list icon plates: Windows blue, or plain shell glass.
    readonly property color tileFill: astrea ? material.surface : Qt.rgba(0, 0.47, 0.84, 0.80)
    readonly property color tileHover: astrea ? Qt.rgba(material.surface.r, material.surface.g,
        material.surface.b, Math.min(1, material.surface.a + material.hover.a)) : tileFill
    readonly property color tilePress: astrea ? material.pressed : Qt.rgba(0, 0.47, 0.84, 0.65)
    readonly property color tileHoverBorder: astrea ? material.borderHover : Qt.rgba(1, 1, 1, 0.45)
    readonly property real tileBorderWidth: astrea ? 1 : 2
    readonly property color iconPlate: astrea ? "transparent" : Qt.rgba(0, 0.47, 0.84, 0.85)

    // Popup (account and power menus).
    readonly property color menuColor: astrea ? material.surfaceElevated
        : dark ? Qt.rgba(0.17, 0.17, 0.18, 0.98) : Qt.rgba(0.98, 0.98, 0.98, 0.98)
    readonly property color menuStroke: astrea ? material.border
        : dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.10)
    readonly property color menuHover: astrea ? material.hover
        : dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.06)
    readonly property color menuText: astrea ? material.textMain : dark ? "#f2f2f2" : "#1b1b1b"
    readonly property color menuGlyph: astrea ? material.iconActive : dark ? "#e6e6e6" : "#1f1f1f"

    // Astrea panels float with a margin and rounded corners; the Windows 10
    // look sits flush on the taskbar.
    readonly property bool floating: astrea || !w10
}
