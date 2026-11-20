import QtQuick
import QtQuick.Window
import Astrea.Shared as Shared
import ".." as Components

// Shared DPI-aware monochrome SVG icon for Eclipse Settings, drawn by the same
// AstreaIcon presenter as the shell. These are vectors, so the texture is
// rasterized at exactly the shown physical size: oversampling and downscaling
// would only soften the edges.
// Application icons belong to AstreaAppIcon; they are not monochrome symbols.
Item {
    id: root
    property string iconKey: ""
    property url iconSource: ""
    // The app always provides SettingsController; standalone hosts (component
    // tests, other shells) may not, and then get the untinted source.
    readonly property var controller:
        typeof SettingsController !== "undefined" ? SettingsController : null
    property string iconTheme: controller ? controller.navigationIconTheme : ""
    property string iconWeight: controller ? controller.navigationIconWeight : ""
    property color tint: Components.Theme.textPrimary
    property bool showFallback: false
    property string fallbackGlyph: "\uf293"
    property string fallbackFontFamily: "JetBrainsMono Nerd Font"
    readonly property bool ready: symbolImage.status === Image.Ready
    readonly property url imageSource: root.controller
        ? (root.iconSource.toString() !== ""
            ? root.controller.tintedSymbolSource(root.iconSource, root.tint.toString())
            : root.controller.tintedSymbolUrl(
                root.iconKey, root.iconTheme, root.iconWeight, root.tint.toString()))
        : root.iconSource

    Shared.AstreaIcon {
        id: symbolImage
        objectName: "themedIconImage"
        anchors.fill: parent
        source: root.imageSource.toString()
        iconSize: Math.max(1, Math.ceil(Math.max(root.width, root.height)))
        maximumPresentationScale: 1
        // Exact-size raster drawn without bilinear filtering; mipmaps stay on.
        smooth: false
        mipmap: true
        // A plain tinted symbol: no Dock appearance, mask or initials.
        appearanceOverride: "default"
        iconRadius: 0
        showFallbackText: false
        // Keep translucent theme colors without an additional texture layer.
        opacity: root.tint.a
        visible: status === Image.Ready
        Accessible.ignored: true
    }

    Text {
        anchors.centerIn: parent
        visible: root.showFallback && !root.ready
        text: root.fallbackGlyph
        color: root.tint
        font.family: root.fallbackFontFamily
        font.pixelSize: Math.round(Math.min(root.width, root.height) * 0.85)
        Accessible.ignored: true
    }
}
