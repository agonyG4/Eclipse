import QtQuick
import "../components"

TopbarIndicator {
    id: root

    property var audioService: null
    readonly property bool inUse: Boolean(audioService && audioService.microphoneInUse)

    objectName: "microphoneIndicator"
    orderKey: "builtin:microphone"
    editTitle: qsTr("Microphone")
    editGlyph: "󰍬"
    reorderable: true
    interactive: false
    fixedWidth: 28
    visible: inUse || editing
    Accessible.role: Accessible.Indicator
    Accessible.name: inUse ? qsTr("Microphone in use") : editTitle

    onVisibleChanged: {
        if (statusLayout && !statusLayout.isHidden(orderKey))
            statusLayout.rebuild()
    }

    ShellBarTheme { id: theme }

    Text {
        text: root.editGlyph
        color: root.inUse ? theme.shellIconWarning : theme.shellIconMuted
        font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
    }
}
