import QtQuick
import "../components"

PopupCard {
    id: root
    objectName: "microphonePopup"
    implicitWidth: 300
    cardPadding: 18
    contentSpacing: 14

    required property var audioService
    required property color accentColor
    property bool meterRequested: false
    readonly property bool inputReady: Boolean(audioService && audioService.inputStateAvailable)
    readonly property bool muted: inputReady && audioService.inputMuted
    readonly property real inputVolume: inputReady ? Number(audioService.inputVolume) : 0
    readonly property bool meterActive: visible && meterRequested
    readonly property real level: {
        const peak = inputReady && !muted ? Number(audioService.inputPeak) : 0
        return peak > 0 ? Math.max(0, Math.min(1, 1 + 20 * Math.log10(peak) / 48)) : 0
    }

    function syncMeter() {
        if (audioService && audioService.setInputMeterActive)
            audioService.setInputMeterActive(root, meterActive)
    }
    onMeterActiveChanged: syncMeter()
    Component.onCompleted: syncMeter()

    ShellBarTheme { id: theme }

    PopupHeader {
        title: qsTr("Microphone")
        trailingWidth: 28
        trailingHeight: 28

        Rectangle {
            id: muteButton
            objectName: "microphoneMuteButton"
            anchors.centerIn: parent
            width: 28
            height: 28
            radius: theme.shellRadiusLarge
            color: root.muted ? Qt.rgba(1, 0.23, 0.19, 0.25)
                 : muteMouse.containsMouse ? theme.shellSeparator : Qt.rgba(1, 1, 1, 0.07)
            border.width: 1
            border.color: root.muted ? Qt.rgba(1, 0.23, 0.19, 0.40) : Qt.rgba(1, 1, 1, 0.08)
            Behavior on color { ColorAnimation { duration: theme.animationFast } }
            Behavior on border.color { ColorAnimation { duration: theme.animationFast } }
            Accessible.role: Accessible.Button
            Accessible.name: root.muted ? qsTr("Unmute microphone") : qsTr("Mute microphone")
            Accessible.onPressAction: clicked()
            signal clicked()
            onClicked: if (root.inputReady) root.audioService.setInputMuted(!root.muted)

            Text {
                anchors.centerIn: parent
                text: root.muted ? "󰍭" : "󰍬"
                color: root.muted ? theme.shellIconWarning : theme.shellIconMain
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
            }

            MouseArea {
                id: muteMouse
                objectName: "microphoneMuteMouse"
                anchors.fill: parent
                enabled: root.inputReady
                hoverEnabled: enabled
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: muteButton.clicked()
            }
        }
    }

    // Input volume, like the output slider.
    Row {
        width: parent.width
        spacing: theme.spacingMedium

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "󰍭"
            color: Qt.rgba(1, 1, 1, 0.30)
            font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
        }

        PopupLevelSlider {
            objectName: "microphoneVolumeSlider"
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 2 * (theme.fontSizeIcon + parent.spacing)
            height: 30
            enabled: root.inputReady
            value: Math.min(100, root.inputVolume)
            muted: root.muted
            Accessible.role: Accessible.Slider
            Accessible.name: qsTr("Microphone volume")
            onMoved: next => root.audioService.setInputVolume(next)
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "󰍬"
            color: Qt.rgba(1, 1, 1, 0.30)
            font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
        }
    }

    Column {
        width: parent.width
        spacing: theme.spacingSmall

        Text {
            text: !root.inputReady ? qsTr("Input unavailable") : qsTr("Input level")
            color: theme.shellTextSecondary
            font: theme.typography.font("caption")
        }

        Row {
            id: meter
            objectName: "microphoneLevelMeter"
            property int segments: 18
            readonly property int litSegments: Math.ceil(root.level * segments)
            width: parent.width
            spacing: 3
            Accessible.role: Accessible.ProgressBar
            Accessible.name: qsTr("Microphone input level")

            Repeater {
                model: meter.segments
                Rectangle {
                    required property int index
                    width: Math.max(0, (meter.width - (meter.segments - 1) * meter.spacing)
                                       / meter.segments)
                    height: 6
                    radius: height / 2
                    color: index < meter.litSegments ? root.accentColor : Qt.rgba(1, 1, 1, 0.10)
                }
            }
        }
    }

    AudioDeviceList {
        objectName: "microphoneInputs"
        title: qsTr("Input")
        glyph: "󰍬"
        model: root.audioService ? root.audioService.inputsModel : null
        onChosen: nodeId => root.audioService.setDefaultInput(nodeId)
    }
}
