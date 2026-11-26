import QtQuick
import Astrea.Shared as MotionShared

Item {
    id: root

    property bool active: false
    property bool pulse: false

    implicitWidth: 8
    implicitHeight: 8

    Rectangle {
        id: dot
        anchors.centerIn: parent
        width: 8
        height: 8
        radius: 4
        color: root.active ? "#3ddc97" : "#ff5f57"
        opacity: 0.95
        scale: 1.0

        SequentialAnimation on scale {
            running: root.pulse && MotionShared.Motion.duration("settings.statusDot.ms700OutCubic") + MotionShared.Motion.duration("settings.statusDot.ms700InOutCubic") > 0
            loops: Animation.Infinite
            NumberAnimation { from: 1.0; to: 1.22; duration: MotionShared.Motion.duration("settings.statusDot.ms700OutCubic"); easing: MotionShared.Motion.curve("settings.statusDot.ms700OutCubic") }
            NumberAnimation { from: 1.22; to: 1.0; duration: MotionShared.Motion.duration("settings.statusDot.ms700InOutCubic"); easing: MotionShared.Motion.curve("settings.statusDot.ms700InOutCubic") }
        }

        SequentialAnimation on opacity {
            running: root.pulse && MotionShared.Motion.duration("settings.statusDot.ms700OutCubic") + MotionShared.Motion.duration("settings.statusDot.ms700InOutCubic") > 0
            loops: Animation.Infinite
            NumberAnimation { from: 0.95; to: 0.55; duration: MotionShared.Motion.duration("settings.statusDot.ms700OutCubic"); easing: MotionShared.Motion.curve("settings.statusDot.ms700OutCubic") }
            NumberAnimation { from: 0.55; to: 0.95; duration: MotionShared.Motion.duration("settings.statusDot.ms700InOutCubic"); easing: MotionShared.Motion.curve("settings.statusDot.ms700InOutCubic") }
        }
    }
}
