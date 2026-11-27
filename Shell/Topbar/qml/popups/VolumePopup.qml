import QtQuick
import Astrea.Shared as MotionShared
import "../components"

PopupCard {
    id: root

    ShellBarTheme { id: theme }

    property var audioService: null
    readonly property bool defaultStateAvailable: Boolean(root.audioService
        && root.audioService.defaultStateAvailable)
    readonly property real volume: root.defaultStateAvailable ? root.audioService.volume : 0
    readonly property bool muted: Boolean(root.defaultStateAvailable && root.audioService.muted)

    objectName: "volumePopupCard"
    implicitWidth: 300
    cardPadding: 18
    contentSpacing: 14

    function setVolumeFromPosition(position, width) {
        if (!root.audioService || !root.defaultStateAvailable || width <= 0)
            return
        const next = Math.round(Math.max(0, Math.min(width, position)) / width * 100)
        const delta = next - Math.round(root.volume)
        if (delta !== 0)
            root.audioService.adjustVolume(delta)
    }

    PopupHeader {
        title: "Volume"
        trailingWidth: 28
        trailingHeight: 28

        Rectangle {
            id: muteButton
            objectName: "volumeMuteButton"
            anchors.centerIn: parent
            width: 28
            height: 28
            radius: theme.shellRadiusLarge
            color: root.muted ? Qt.rgba(1, 0.23, 0.19, 0.25)
                             : muteMouse.containsMouse ? theme.shellSeparator : Qt.rgba(1, 1, 1, 0.07)
            border.width: 1
            border.color: root.muted ? Qt.rgba(1, 0.23, 0.19, 0.40)
                                     : Qt.rgba(1, 1, 1, 0.08)
            Behavior on color { ColorAnimation { duration: theme.animationFast } }
            Behavior on border.color { ColorAnimation { duration: theme.animationFast } }

            Text {
                anchors.centerIn: parent
                visible: !appleMute.hasIcon
                text: root.muted || Math.round(Math.max(0, root.volume)) === 0 ? "󰝟"
                    : root.volume < 34 ? "󰕿"
                    : root.volume < 67 ? "󰖀" : "󰕾"
                color: root.muted ? theme.shellIconWarning : theme.shellIconMain
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
            }
            VolumeStateIcon {
                id: appleMute
                anchors.centerIn: parent
                width: 16
                height: 16
                volume: root.volume
                muted: root.muted
                stateAvailable: root.defaultStateAvailable
                foreground: theme.isLight ? theme.shellTextActive : "#ffffff"
                mutedForeground: root.muted ? theme.shellIconWarning
                    : theme.isLight ? theme.shellTextActive : "#ffffff"
            }

            MouseArea {
                id: muteMouse
                objectName: "volumeMuteMouse"
                anchors.fill: parent
                enabled: Boolean(root.audioService && root.defaultStateAvailable)
                hoverEnabled: enabled
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: root.audioService.setMuted(!root.muted)
            }
        }
    }

    Row {
        width: parent.width
        spacing: theme.spacingMedium

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "󰕿"
            visible: !appleVolumeLow.hasIcon
            color: Qt.rgba(1, 1, 1, 0.30)
            font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
        }

        AppleIcon {
            id: appleVolumeLow
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            iconKey: "volume-min"
            foreground: theme.isLight ? theme.shellTextSecondary : "#ffffff"
            opacity: 0.45
        }

        Item {
            id: sliderArea
            objectName: "volumeSlider"
            width: parent.width - 16 - 16 - 20
            height: 30
            anchors.verticalCenter: parent.verticalCenter

            Rectangle {
                id: track
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                height: 5
                radius: 3
                color: Qt.rgba(1, 1, 1, 0.10)

                Rectangle {
                    width: Math.max(radius * 2, track.width * Math.min(1, root.volume / 100))
                    height: parent.height
                    radius: parent.radius
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop {
                            position: 0.0
                            color: root.muted ? Qt.rgba(1, 1, 1, 0.15)
                                               : Qt.rgba(1, 1, 1, 0.45)
                        }
                        GradientStop {
                            position: 1.0
                            color: root.muted ? Qt.rgba(1, 1, 1, 0.20)
                                               : Qt.rgba(1, 1, 1, 0.90)
                        }
                    }
                    Behavior on width {
                        NumberAnimation { duration: theme.animationSlider; easing: MotionShared.Motion.curve("curves.outCubic") }
                    }
                }
            }

            Rectangle {
                id: volumeThumb
                objectName: "volumeThumb"
                anchors.verticalCenter: track.verticalCenter
                x: Math.max(0, Math.min(track.width - width,
                    track.width * Math.min(1, root.volume / 100) - width / 2))
                width: sliderMouse.pressed ? 22 : sliderMouse.containsMouse ? 20 : 16
                height: width
                radius: width / 2
                color: "white"

                Behavior on width {
                    NumberAnimation { duration: theme.animationMicro; easing: MotionShared.Motion.curve("curves.outCubic") }
                }

                Behavior on x {
                    objectName: "volumeThumbXBehavior"
                    enabled: !sliderMouse.pressed
                    NumberAnimation {
                        objectName: "volumeThumbXAnimation"
                        duration: theme.animationSlider
                        easing: MotionShared.Motion.curve("curves.outCubic")
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    radius: parent.radius
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.rgba(0, 0, 0, 0.15)
                }
            }

            MouseArea {
                id: sliderMouse
                objectName: "volumeSliderMouse"
                anchors.fill: parent
                anchors.topMargin: -10
                anchors.bottomMargin: -10
                enabled: Boolean(root.audioService && root.defaultStateAvailable)
                hoverEnabled: enabled
                preventStealing: true
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onPressed: event => root.setVolumeFromPosition(event.x, track.width)
                onPositionChanged: event => {
                    if (pressed)
                        root.setVolumeFromPosition(event.x, track.width)
                }
                onWheel: event => {
                    if (!root.audioService || !root.defaultStateAvailable)
                        return
                    root.audioService.adjustVolume(event.angleDelta.y > 0 ? 2 : -2)
                    event.accepted = true
                }
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "󰕾"
            visible: !appleVolumeHigh.hasIcon
            color: Qt.rgba(1, 1, 1, 0.30)
            font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
        }
        AppleIcon {
            id: appleVolumeHigh
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            iconKey: "volume-max"
            foreground: theme.isLight ? theme.shellTextSecondary : "#ffffff"
            opacity: 0.45
        }
    }

    AudioDeviceList {
        objectName: "volumeOutputs"
        title: qsTr("Output")
        glyph: "󰓃"
        model: root.audioService ? root.audioService.outputsModel : null
        onChosen: nodeId => root.audioService.setDefaultOutput(nodeId)
    }
}
