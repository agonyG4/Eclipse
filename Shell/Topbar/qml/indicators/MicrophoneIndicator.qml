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
    fixedWidth: 28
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

    Rectangle {
        objectName: "microphoneActivityDot"
        visible: root.inUse
        width: 8
        height: width
        radius: width / 2
        color: preferences.microphoneColor
    }

    Text {
        visible: !root.inUse || root.muted
        text: root.muted ? "󰍭" : root.editGlyph
        color: root.muted ? theme.shellIconWarning : theme.shellIconMuted
        font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
    }
}
