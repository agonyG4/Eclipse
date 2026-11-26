import QtQuick
import Astrea.Shared as MotionShared
import QtQuick.Layouts
import ".." as Components

Rectangle {
    property color lineColor: Components.Theme.cardBorder

    Layout.fillWidth: true
    height: 1
    color: lineColor

    Behavior on color {
        ColorAnimation { duration: Components.Theme.animationFast; easing: MotionShared.Motion.curve("curves.standard") }
    }
}
