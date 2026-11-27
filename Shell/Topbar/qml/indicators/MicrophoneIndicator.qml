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

    // macOS-style privacy indicator: a capsule in the indicator color with a
    // white glyph (near-black on a light color), lit from the top with a thin
    // glass edge like the bar's own pills. It is its own highlight: hover,
    // press and the open popover darken it, and no grey box is drawn around it.
    readonly property color pillColor: preferences.microphoneColor
    readonly property bool lightPill:
        0.2126 * pillColor.r + 0.7152 * pillColor.g + 0.0722 * pillColor.b > 0.72
    readonly property color pillTone: !inUse ? pillColor
        : pressed ? Qt.darker(pillColor, 1.22)
        : active ? Qt.darker(pillColor, 1.14)
        : hovered ? Qt.darker(pillColor, 1.07) : pillColor
    idleColor: "transparent"
    hoverColor: inUse ? "transparent" : theme.shellHover
    pressedColor: inUse ? "transparent" : theme.shellPressed
    activeColor: inUse ? "transparent" : theme.shellActive

    Rectangle {
        id: pill
        objectName: "microphoneActivityPill"
        visible: root.inUse
        width: 30
        height: 20
        radius: height / 2
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, root.lightPill ? 0.35 : 0.22)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.lighter(root.pillTone, 1.12) }
            GradientStop { position: 1.0; color: root.pillTone }
        }
        scale: root.inUse ? 1 : 0.6
        Behavior on scale {
            enabled: MotionShared.Motion.enabled
            SpringAnimation { spring: 5; damping: 0.42; epsilon: 0.005 }
        }

        Text {
            anchors.centerIn: parent
            text: root.muted ? "󰍭" : root.editGlyph
            color: root.lightPill ? "#1d1d1f" : "#ffffff"
            font { family: theme.iconFontFamily; pixelSize: 13 }
        }
    }

    Text {
        objectName: "microphoneGlyph"
        visible: !root.inUse
        text: root.muted ? "󰍭" : root.editGlyph
        color: root.muted ? theme.shellIconWarning : theme.shellIconMuted
        font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
    }
}
