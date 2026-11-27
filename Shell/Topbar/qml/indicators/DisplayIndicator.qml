import QtQuick
import "../components"

// Sun icon that opens the Display popover. The wheel steps the monitor
// brightness, like the volume item does for sound.
TopbarIndicator {
    id: root

    ShellBarTheme { id: theme }

    property var displayControls: null
    readonly property bool brightnessReady: Boolean(displayControls
        && displayControls.brightnessAvailable && displayControls.brightnessReady)

    objectName: "displayIndicator"
    orderKey: "builtin:display"
    editTitle: qsTr("Display")
    editGlyph: "󰃠"
    reorderable: true
    popupKind: 9
    fixedWidth: 28
    height: 34
    Accessible.role: Accessible.Button
    Accessible.name: brightnessReady
        ? qsTr("Display, brightness %1%").arg(displayControls.brightness) : editTitle
    Accessible.onPressAction: root.togglePopup(root.resolvedAnchorX())

    onWheel: event => {
        if (!root.displayControls)
            return
        if (!root.brightnessReady) {
            root.displayControls.refreshBrightness()
            return
        }
        root.displayControls.adjustBrightness(event.angleDelta.y > 0 ? 5 : -5)
        event.accepted = true
    }

    Text {
        objectName: "displayIcon"
        text: root.brightnessReady && root.displayControls.brightness < 50 ? "󰃞" : "󰃠"
        color: theme.shellIconMain
        font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
    }
}
