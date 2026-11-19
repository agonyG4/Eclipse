import QtQuick
import Qt5Compat.GraphicalEffects as Legacy

Item {
    id: root
    property string iconKey: ""
    property color foreground: "#ffffff"
    readonly property bool themeAvailable: typeof ThemeController !== "undefined"
        && ThemeController !== null
    readonly property string iconWeight: themeAvailable ? ThemeController.navigationIconWeight : "regular"
    readonly property url resolvedUrl: {
        const weight = root.iconWeight
        const overrideRevision = themeAvailable ? ThemeController.navigationIconOverridesRevision : 0
        const theme = themeAvailable ? ThemeController.navigationIconTheme : "lucide"
        return themeAvailable && theme.length > 0 && ThemeController.themedNavigationIcon
            ? ThemeController.themedNavigationIcon(iconKey) : ""
    }
    readonly property bool hasIcon: resolvedUrl.toString() !== ""
    readonly property bool artworkReady: artwork.status === Image.Ready
    visible: hasIcon
    width: 16
    height: 16

    BarIcon {
        id: artwork
        objectName: "barThemedIconArtwork"
        readonly property color resolvedTint: root.foreground
        anchors.fill: parent
        source: root.resolvedUrl
        // Vector art: rasterized at the shown size, oversampling would soften it.
        maximumPresentationScale: 1
        asynchronous: false
        visible: root.hasIcon
        layer.enabled: root.hasIcon
        layer.effect: Legacy.ColorOverlay {
            color: artwork.resolvedTint
        }
    }
}
