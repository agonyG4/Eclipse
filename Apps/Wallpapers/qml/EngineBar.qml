import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Playback controls of the currently supported animated wallpaper provider.
Shared.AppFormCard {
    id: root

    property var theme
    property var engine: ({})
    readonly property bool installed: !!engine.engineInstalled
    readonly property bool available: !!engine.engineAvailable
    readonly property bool running: !!engine.engineRunning
    readonly property var displays: engine.displays || []
    property bool settingsShown: false
    signal settingsRequested()

    margins: 10

    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 32
        Layout.leftMargin: 4
        spacing: 8

        Shared.ShellStatusChip {
            theme: root.theme
            active: root.available && !!root.engine.playing && !root.engine.paused
            text: !root.installed ? "Engine not installed"
                : !root.available ? "Engine offline"
                : !root.running ? "Engine off"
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
                : root.installed && !root.running ? "Starts when you choose an animated wallpaper."
                : !root.installed ? "Install the Astrea Wallpaper Engine plugin for animated wallpapers." : ""
        }

        Text {
            visible: root.displays.length > 1
            text: "Display"
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
        }
        Shared.AppSelect {
            id: displaySelect
            visible: root.displays.length > 1
            Layout.preferredWidth: 170
            theme: root.theme
            readonly property var choices: [{ name: "All displays", id: "" }].concat(root.displays.map(d => ({
                name: d.name + (d.width ? "  " + d.width + "×" + d.height : ""), id: d.id })))
            options: choices.map(d => d.name)
            selectedIndex: Math.max(0, choices.findIndex(d => d.id === (root.engine.selectedDisplay || "")))
            label: options[selectedIndex] ?? ""
            onSelected: index => Wallpapers.setDisplay(choices[index].id)
        }

        IconButton {
            theme: root.theme
            visible: root.available && root.running
            enabled: !root.engine.stopped
            iconText: root.engine.paused ? "" : ""
            tip: root.engine.paused ? "Resume" : "Pause"
            onClicked: Wallpapers.engineAction(root.engine.paused ? "resume" : "pause")
        }
        IconButton {
            theme: root.theme
            visible: root.available && root.running
            iconText: root.engine.muted ? "" : ""
            tip: root.engine.muted ? "Unmute" : "Mute"
            onClicked: Wallpapers.engineAction(root.engine.muted ? "unmute" : "mute")
        }
        Shared.AppButton {
            theme: root.theme
            flat: true
            visible: root.installed && root.available
            enabled: !Wallpapers.busy
            iconText: !root.running || root.engine.stopped ? "" : ""
            text: !root.running || root.engine.stopped ? qsTr("Start") : qsTr("Stop")
            onClicked: Wallpapers.engineAction(!root.running || root.engine.stopped ? "start" : "stop")
        }

        IconButton {
            theme: root.theme
            visible: root.installed && !root.settingsShown
            iconText: ""
            tip: "Engine Settings"
            onClicked: root.settingsRequested()
        }

    }
}
