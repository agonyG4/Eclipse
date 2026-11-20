import QtQuick
import QtQuick.Effects

// The chrome of an Astrea app window: a soft shadow, an opaque base with the
// app window border, the style wash and an inner highlight border. Children
// land on the base. Settings draws its window with this; the shell's panels
// reuse it so both look identical.
Item {
    id: root

    property var theme: AppThemeDefault
    default property alias content: base.data
    property real radius: 0
    property real topLeftRadius: radius
    property real topRightRadius: radius
    property real bottomLeftRadius: radius
    property real bottomRightRadius: radius
    property bool shadowEnabled: true
    // Leaves the base unfilled (wash and borders stay) for panels drawn on a
    // translucent shell material.
    property bool baseTransparent: false
    readonly property color defaultBaseColor: theme.themeMode === 1
        ? Qt.rgba(0.965, 0.968, 0.98, 1.0) : Qt.rgba(0.11, 0.11, 0.12, 1.0)
    readonly property color defaultHighlightColor: theme.themeMode === 1
        ? Qt.rgba(1, 1, 1, theme.shellStyle === 0 ? 0.22 : theme.shellStyle === 2 ? 0.30 : 0.14)
        : Qt.rgba(1, 1, 1, theme.shellStyle === 0 ? 0.04 : 0.02)
    property color baseColor: defaultBaseColor
    property color borderColor: theme.windowBorder
    property int borderWidth: 1
    property color washColor: theme.windowWash
    property int highlightWidth: 1
    property color highlightColor: defaultHighlightColor
    readonly property alias baseItem: base

    Rectangle {
        visible: root.shadowEnabled
        anchors.fill: parent
        anchors.margins: -1
        radius: 0
        color: "transparent"
        layer.enabled: root.shadowEnabled
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: root.theme.themeMode === 1 ? Qt.rgba(0, 0, 0, 0.24) : Qt.rgba(0, 0, 0, 0.6)
            shadowBlur: 1.0
            shadowVerticalOffset: 8
        }
    }

    Rectangle {
        id: base
        anchors.fill: parent
        radius: root.radius
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        bottomLeftRadius: root.bottomLeftRadius
        bottomRightRadius: root.bottomRightRadius
        color: root.baseTransparent ? "transparent" : root.baseColor
        border.width: root.borderWidth
        border.color: root.borderColor
        clip: false

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            topLeftRadius: parent.topLeftRadius
            topRightRadius: parent.topRightRadius
            bottomLeftRadius: parent.bottomLeftRadius
            bottomRightRadius: parent.bottomRightRadius
            color: root.washColor
        }

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            topLeftRadius: parent.topLeftRadius
            topRightRadius: parent.topRightRadius
            bottomLeftRadius: parent.bottomLeftRadius
            bottomRightRadius: parent.bottomRightRadius
            color: "transparent"
            border.width: root.highlightWidth
            border.color: root.highlightColor
        }
    }
}
