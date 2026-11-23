import QtQuick
import "../components"

PopupCard {
    id: root
    objectName: "microphonePopup"
    implicitWidth: 264

    required property var audioService
    required property color accentColor
    property bool meterRequested: false
    readonly property bool inputReady: Boolean(audioService && audioService.inputStateAvailable)
    readonly property bool muted: inputReady && audioService.inputMuted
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
        icon: "󰍬"
    }

    Column {
        width: parent.width
        spacing: theme.spacingSmall

        Text {
            text: !root.inputReady ? qsTr("Input unavailable") : qsTr("Input level")
            color: theme.shellTextSecondary
            font: theme.typography.font("label")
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
                    height: 7
                    radius: height / 2
                    color: index < meter.litSegments ? root.accentColor : theme.shellSeparator
                }
            }
        }
    }

    MenuItem {
        id: muteButton
        objectName: "microphoneMuteButton"
        text: root.muted ? qsTr("Unmute microphone") : qsTr("Mute microphone")
        icon: root.muted ? "󰍬" : "󰍭"
        enabled: root.inputReady
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: if (enabled) clicked()
        Keys.onSpacePressed: clicked()
        Keys.onReturnPressed: clicked()
        onClicked: if (enabled) root.audioService.setInputMuted(!root.muted)
    }
}
