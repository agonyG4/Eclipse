import QtQuick
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import Astrea.Shared as Shared
import "."

Item {
    id: root
    objectName: "altTabWindowDelegate"
    Shared.ShellMaterialTheme { id: shellMaterial }
    readonly property Shared.ThemeTokens themeTokens: shellMaterial.tokens
    readonly property color accent: themeTokens.value("accent", shellMaterial.iconAccent)

    property int windowIndex: 0
    property bool windowSelected: false
    property bool windowActive: false
    property bool windowHovered: false
    property string windowIconUrl: ""
    property string windowIconName: ""
    property string windowIconPath: ""
    property bool windowIconPending: false
    property bool windowShowFallbackText: true
    property string windowDisplayName: ""

    width: 92
    height: 92

    Rectangle {
        id: tileBg
        anchors.fill: parent
        radius: themeTokens.value("altTabRadius", 22)
        color: "transparent"

        Rectangle {
            id: selectionHighlight
            objectName: "altTabSelectionHighlight"
            anchors.fill: parent
            radius: parent.radius
            color: windowSelected
                ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.25)
                : "transparent"
            border.color: windowSelected
                ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.40)
                : "transparent"
            border.width: 1
            scale: windowSelected ? Shared.Motion.number("altTab.altTabWindowDelegate.scale", "selectedScale") : 1.0

            Behavior on color { ColorAnimation { duration: Shared.Motion.duration("altTab.altTabWindowDelegate.color", 1, themeTokens.value("animationInstant", 90)); easing: Shared.Motion.curve("altTab.altTabWindowDelegate.color") } }
            Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("altTab.altTabWindowDelegate.scale", 1, themeTokens.value("animationInstant", 90)); easing: Shared.Motion.curve("altTab.altTabWindowDelegate.scale") } }
        }

        AstreaAppIcon {
            anchors.centerIn: parent
            width: windowSelected ? 84 : 72
            height: width
            iconSource: windowIconUrl
            iconName: windowIconName
            iconPath: windowIconPath
            iconPending: windowIconPending
            showFallbackText: windowShowFallbackText
            appName: windowDisplayName
            iconSize: width
            maximumPresentationLogicalSize: 84
            iconRadius: windowSelected ? 18 : 15
            fallbackRadius: iconRadius
            fallbackColor: shellMaterial.surface
            fallbackFontSize: themeTokens.value("fontSizeIconLarge", 27)

            Behavior on width { NumberAnimation { duration: Shared.Motion.duration("altTab.altTabWindowDelegate.ms110OutCubic"); easing: Shared.Motion.curve("altTab.altTabWindowDelegate.ms110OutCubic") } }
            Behavior on height { NumberAnimation { duration: Shared.Motion.duration("altTab.altTabWindowDelegate.ms110OutCubic"); easing: Shared.Motion.curve("altTab.altTabWindowDelegate.ms110OutCubic") } }
            Behavior on iconRadius { NumberAnimation { duration: Shared.Motion.duration("altTab.altTabWindowDelegate.ms110OutCubic"); easing: Shared.Motion.curve("altTab.altTabWindowDelegate.ms110OutCubic") } }
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onEntered: {
                root.windowHovered = true
                AltTabController.preview(windowIndex)
            }
            onExited: root.windowHovered = false
            onClicked: AltTabController.commitIndex(windowIndex)
        }
    }
}
