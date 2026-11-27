import QtQuick
import Astrea.System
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

    // macOS-style privacy indicator: in use, the item's own background (the
    // same rounded shape hover draws) fills with the indicator color, and the
    // glyph turns white (near-black on a light color). Hover, press and the
    // open popover darken it instead of drawing the grey highlight.
    readonly property color pillColor: preferences.microphoneColor
    readonly property bool lightPill:
        0.2126 * pillColor.r + 0.7152 * pillColor.g + 0.0722 * pillColor.b > 0.72
    backgroundObjectName: "microphoneActivityPill"
    idleColor: inUse ? pillColor : "transparent"
    hoverColor: inUse ? Qt.darker(pillColor, 1.08) : theme.shellHover
    pressedColor: inUse ? Qt.darker(pillColor, 1.2) : theme.shellPressed
    activeColor: inUse ? Qt.darker(pillColor, 1.14) : theme.shellActive

    Text {
        objectName: "microphoneGlyph"
        text: root.muted ? "󰍭" : root.editGlyph
        color: root.inUse ? (root.lightPill ? "#1d1d1f" : "#ffffff")
             : root.muted ? theme.shellIconWarning : theme.shellIconMuted
        font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
    }
}
