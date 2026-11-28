import QtQuick
import QtQuick.Controls

// The Astrea text field: a rounded, themed single-line input.
TextField {
    id: root

    property var theme: AppThemeDefault

    implicitHeight: 34
    leftPadding: 12
    rightPadding: 12
    color: root.theme.textPrimary
    placeholderTextColor: root.theme.textTertiary
    selectionColor: Qt.rgba(root.theme.accent.r, root.theme.accent.g, root.theme.accent.b, 0.35)
    selectedTextColor: root.theme.textPrimary
    font: root.theme.typography.font("body")
    opacity: enabled ? 1 : root.theme.opacityMuted

    background: Rectangle {
        radius: root.theme.controlRadius
        color: root.theme.controlSubtleFill
        border.width: 1
        border.color: root.activeFocus ? root.theme.accent : root.theme.cardBorder
        Behavior on border.color { ColorAnimation { duration: root.theme.animationFast } }
    }
}
