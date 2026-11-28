import QtQuick
import QtQuick.Controls

// The Astrea slider: a thin track with an accent fill and a capsule thumb,
// as in Settings. Use `moved` for live values and `committed(value)` for the
// value at release.
Slider {
    id: root

    property var theme: AppThemeDefault
    signal committed(real value)

    implicitHeight: 28
    opacity: enabled ? 1 : root.theme.opacityMuted
    onPressedChanged: if (!pressed) root.committed(value)

    background: Rectangle {
        x: root.leftPadding + 14
        y: root.topPadding + (root.availableHeight - height) / 2
        width: root.availableWidth - 28
        height: 4
        radius: 2
        color: root.theme.isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.14)
        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: root.theme.accent
        }
    }

    handle: Item {
        width: 28
        height: 18
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + (root.availableHeight - height) / 2
        scale: root.pressed ? 1.04 : root.hovered ? 1.02 : 1
        Behavior on scale { NumberAnimation { duration: root.theme.animationQuick } }
        Rectangle {
            y: 2
            width: parent.width
            height: parent.height
            radius: height / 2
            color: Qt.rgba(0, 0, 0, root.theme.isLight ? 0.12 : 0.35)
        }
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: root.theme.isLight ? "#ffffff" : "#f2f2f4"
            border.width: 1
            border.color: root.theme.isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.20)
        }
    }
}
