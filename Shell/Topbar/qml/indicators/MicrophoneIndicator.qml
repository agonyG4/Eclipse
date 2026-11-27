import QtQuick
import Astrea.System
import Astrea.Shared as MotionShared
import "../components"

TopbarIndicator {
    id: root

    property var audioService: null
    readonly property bool inUse: Boolean(audioService && audioService.microphoneInUse)
    readonly property bool muted: Boolean(audioService && audioService.inputStateAvailable
                                         && audioService.inputMuted)

    objectName: "microphoneIndicator"
    orderKey: "builtin:microphone"
    editTitle: qsTr("Microphone")
    editGlyph: "󰍬"
    reorderable: true
    popupKind: 8
    // In use, the item is the macOS privacy capsule, a little wider than an
    // icon.
    fixedWidth: inUse ? 36 : 28
    visible: inUse || muted || preferences.microphoneAlwaysVisible || popupActive || editing
    Accessible.role: Accessible.Button
    Accessible.name: muted && inUse ? qsTr("Microphone in use, default input muted")
                    : muted ? qsTr("Microphone muted")
                            : inUse ? qsTr("Microphone in use") : editTitle
    Accessible.onPressAction: root.togglePopup(root.resolvedAnchorX())

    onVisibleChanged: {
        if (statusLayout && !statusLayout.isHidden(orderKey))
            statusLayout.rebuild()
    }

    ShellBarTheme { id: theme }
    TopbarPreferences { id: preferences }

    // macOS-style privacy indicator: a filled capsule in the indicator color
    // with the microphone glyph cut out in white (or black on a light color).
    Rectangle {
        id: pill
        objectName: "microphoneActivityPill"
        readonly property color fill: preferences.microphoneColor
        readonly property bool lightFill: 0.2126 * fill.r + 0.7152 * fill.g + 0.0722 * fill.b > 0.72
        visible: root.inUse
        width: 26
        height: 16
        radius: height / 2
        color: fill
        scale: root.inUse ? 1 : 0.6
        Behavior on scale {
            enabled: MotionShared.Motion.enabled
            SpringAnimation { spring: 5; damping: 0.42; epsilon: 0.005 }
        }

        Text {
            anchors.centerIn: parent
            text: root.muted ? "󰍭" : "󰍬"
            color: pill.lightFill ? "#1d1d1f" : "#ffffff"
            font { family: theme.iconFontFamily; pixelSize: 12 }
        }
    }

    Text {
        visible: !root.inUse
        text: root.muted ? "󰍭" : root.editGlyph
        color: root.muted ? theme.shellIconWarning : theme.shellIconMuted
        font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
    }
}
