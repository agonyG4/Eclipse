import QtQuick
import QtQuick.Layouts
Rectangle {
    id: root

    property var theme: AppThemeDefault
    property color lineColor: root.theme.cardBorder

    Layout.fillWidth: true
    height: 1
    color: lineColor

    Behavior on color {
        ColorAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") }
    }
}
