import QtQuick
import Astrea.Shared as MotionShared
import "../components"

TopbarIndicator {
    id: root

    ShellBarTheme { id: theme }

    property var bluetoothService: null
    objectName: "bluetoothIndicator"
    fixedWidth: 28
    height: 34
    spacing: 5

    readonly property bool btAvailable: Boolean(root.bluetoothService
                                                 && root.bluetoothService.available
                                                 && root.bluetoothService.adapterAvailable)
    readonly property bool btOn: root.btAvailable
        && Boolean(root.bluetoothService && root.bluetoothService.powered)
    readonly property int connectedCount: root.btOn && root.bluetoothService
        ? root.bluetoothService.connectedCount : 0
    readonly property bool scanning: root.btAvailable
        && Boolean(root.bluetoothService && root.bluetoothService.scanning)
    readonly property int scanPulseAnimationDuration: theme.animationPulse
    readonly property int scanPulseScaleEasing: Easing.OutCubic

        Item {
            objectName: "bluetoothVisual"
            width: 16
            height: 16

        Rectangle {
            id: scanPulse
            objectName: "scanPulse"
            anchors.centerIn: parent
            width: 16
            height: 16
            radius: 8
            color: "transparent"
            border.width: 1.5
            border.color: Qt.rgba(0.35, 0.65, 1, 0.7)
            visible: root.scanning

            SequentialAnimation on opacity {
                objectName: "scanPulseOpacityAnimation"
                running: root.scanning && theme.animationPulse > 0
                loops: Animation.Infinite
                NumberAnimation { to: 0; duration: theme.animationPulse }
                NumberAnimation { to: 0.9; duration: 0 }
            }
            SequentialAnimation on scale {
                objectName: "scanPulseScaleAnimation"
                running: root.scanning && theme.animationPulse > 0
                loops: Animation.Infinite
                NumberAnimation { to: 1.8; duration: theme.animationPulse; easing: MotionShared.Motion.curve("curves.outCubic") }
                NumberAnimation { to: 1.0; duration: 0 }
            }
        }

        Text {
            id: icon
            objectName: "bluetoothIcon"
            anchors.centerIn: parent
            visible: !appleIcon.hasIcon
            text: root.btOn ? "󰂯" : "󰂲"
            color: !root.btAvailable || !root.btOn
            ? theme.shellIconMuted
            : root.connectedCount > 0
                ? theme.shellIconAccent : theme.shellIconMain
            font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
            Behavior on color { ColorAnimation { duration: theme.animationFast } }
        }

        AppleIcon {
            id: appleIcon
            objectName: "bluetoothAppleIcon"
            anchors.centerIn: parent
            iconKey: root.btOn ? "bluetooth" : "bluetooth-off"
            foreground: !root.btAvailable || !root.btOn
                ? theme.shellIconMuted
                : root.connectedCount > 0 ? theme.shellIconAccent
                : theme.isLight ? theme.shellTextActive : "#ffffff"
        }
    }
}
