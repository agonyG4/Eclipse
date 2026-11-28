import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Playback controls of the animated wallpaper engine, plus the fit used
// for static pictures.
Rectangle {
    id: root

    property var theme
    property var engine: ({})
    readonly property bool installed: !!engine.engineInstalled
    readonly property bool available: !!engine.engineAvailable
    readonly property var displays: engine.displays || []
    readonly property var fits: ["cover", "contain", "stretch", "center", "tile"]
    readonly property var fitLabels: ["Fill", "Fit", "Stretch", "Center", "Tile"]

    implicitHeight: 52
    radius: root.theme.cardRadius
    color: root.theme.cardBg
    border.width: 1
    border.color: root.theme.cardBorder

    RowLayout {
        anchors { fill: parent; leftMargin: 14; rightMargin: 10 }
        spacing: 8

        Shared.ShellStatusChip {
            theme: root.theme
            active: root.available && !!root.engine.playing && !root.engine.paused
            text: !root.installed ? "Engine not installed"
                : !root.available ? "Engine offline"
                : root.engine.stopped ? "Engine stopped"
                : root.engine.paused ? "Paused"
                : root.engine.playing ? "Playing" : "Idle"
        }

        Text {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: root.theme.textTertiary
            font.pixelSize: root.theme.fontSizeSmall
            text: root.installed && !root.available ? (root.engine.engineError || "")
                : !root.installed ? "Install the Astrea Wallpaper Engine plugin for animated wallpapers." : ""
        }

        Text {
            visible: root.displays.length > 1
            text: "Display"
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
        }
        Select {
            id: displaySelect
            visible: root.displays.length > 1
            Layout.preferredWidth: 170
            theme: root.theme
            readonly property var choices: [{ name: "All displays", id: "" }].concat(root.displays.map(d => ({
                name: d.name + (d.width ? "  " + d.width + "×" + d.height : ""), id: d.id })))
            options: choices.map(d => d.name)
            currentIndex: Math.max(0, choices.findIndex(d => d.id === (root.engine.selectedDisplay || "")))
            onActivated: index => Wallpapers.setDisplay(choices[index].id)
        }

        Shared.AppButton {
            theme: root.theme
            flat: true
            visible: root.available
            enabled: !root.engine.stopped
            iconText: root.engine.paused ? "" : ""
            minWidth: 34
            onClicked: Wallpapers.engineAction(root.engine.paused ? "resume" : "pause")
        }
        Shared.AppButton {
            theme: root.theme
            flat: true
            visible: root.available
            iconText: root.engine.muted ? "" : ""
            minWidth: 34
            onClicked: Wallpapers.engineAction(root.engine.muted ? "unmute" : "mute")
        }
        Shared.AppButton {
            theme: root.theme
            flat: true
            visible: root.available
            iconText: root.engine.stopped ? "" : ""
            text: root.engine.stopped ? "Start" : "Stop"
            onClicked: Wallpapers.engineAction(root.engine.stopped ? "start" : "stop")
        }

        Rectangle { width: 1; height: 22; color: root.theme.hairline }

        Text {
            text: "Pictures"
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
        }
        Select {
            Layout.preferredWidth: 110
            theme: root.theme
            options: root.fitLabels
            currentIndex: Math.max(0, root.fits.indexOf(root.engine.fit || "cover"))
            onActivated: index => Wallpapers.setFit(root.fits[index])
        }
    }
}
