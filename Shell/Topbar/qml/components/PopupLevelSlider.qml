import QtQuick
import Astrea.Shared as MotionShared

// The popovers' level slider (volume look): a thin track, a bright fill and a
// round thumb that grows under the pointer. `value` is 0..100; drags and the
// wheel report the new value through `moved`.
Item {
    id: root

    ShellBarTheme { id: theme }

    property real value: 0
    property bool muted: false
    property int wheelStep: 2
    readonly property bool pressed: sliderMouse.pressed

    signal moved(real value)

    implicitHeight: 30

    function valueAt(position) {
        if (track.width <= 0)
            return root.value
        return Math.round(Math.max(0, Math.min(track.width, position)) / track.width * 100)
    }

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 5
        radius: 3
        color: Qt.rgba(1, 1, 1, 0.10)

        Rectangle {
            width: Math.max(radius * 2, track.width * Math.max(0, Math.min(1, root.value / 100)))
            height: parent.height
            radius: parent.radius
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop {
                    position: 0.0
                    color: root.muted ? Qt.rgba(1, 1, 1, 0.15) : Qt.rgba(1, 1, 1, 0.45)
                }
                GradientStop {
                    position: 1.0
                    color: root.muted ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(1, 1, 1, 0.90)
                }
            }
            Behavior on width {
                enabled: !sliderMouse.pressed
                NumberAnimation { duration: theme.animationSlider; easing: MotionShared.Motion.curve("curves.outCubic") }
            }
        }
    }

    Rectangle {
        objectName: root.objectName + "Thumb"
        anchors.verticalCenter: track.verticalCenter
        x: Math.max(0, Math.min(track.width - width,
            track.width * Math.max(0, Math.min(1, root.value / 100)) - width / 2))
        width: sliderMouse.pressed ? 22 : sliderMouse.containsMouse ? 20 : 16
        height: width
        radius: width / 2
        color: "white"
        border.width: 1
        border.color: Qt.rgba(0, 0, 0, 0.15)

        Behavior on width {
            NumberAnimation { duration: theme.animationMicro; easing: MotionShared.Motion.curve("curves.outCubic") }
        }
        Behavior on x {
            enabled: !sliderMouse.pressed
            NumberAnimation { duration: theme.animationSlider; easing: MotionShared.Motion.curve("curves.outCubic") }
        }
    }

    MouseArea {
        id: sliderMouse
        objectName: root.objectName + "Mouse"
        anchors.fill: parent
        anchors.topMargin: -10
        anchors.bottomMargin: -10
        enabled: root.enabled
        hoverEnabled: enabled
        preventStealing: true
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onPressed: event => root.moved(root.valueAt(event.x))
        onPositionChanged: event => {
            if (pressed)
                root.moved(root.valueAt(event.x))
        }
        onWheel: event => {
            const step = event.angleDelta.y > 0 ? root.wheelStep : -root.wheelStep
            root.moved(Math.max(0, Math.min(100, Math.round(root.value) + step)))
            event.accepted = true
        }
    }
}
