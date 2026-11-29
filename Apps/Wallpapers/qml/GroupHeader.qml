import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

Shared.AppFormCard {
    id: root

    property var theme
    property var group: null
    property real nextSwitchMs: 0
    signal rename()
    signal remove()

    readonly property bool rotating: !!group && !!group.rotating
    readonly property var intervals: [
        { text: "Manually", minutes: 0 },
        { text: "Every minute", minutes: 1 },
        { text: "Every 5 minutes", minutes: 5 },
        { text: "Every 15 minutes", minutes: 15 },
        { text: "Every 30 minutes", minutes: 30 },
        { text: "Every hour", minutes: 60 },
        { text: "Every 3 hours", minutes: 180 },
        { text: "Every day", minutes: 1440 }
    ]
    property real now: Date.now()

    margins: 10

    Timer {
        interval: 1000
        repeat: true
        running: root.visible && root.rotating && root.nextSwitchMs > 0
        onTriggered: root.now = Date.now()
    }

    function countdown() {
        const seconds = Math.max(0, Math.round((nextSwitchMs - now) / 1000))
        if (seconds >= 3600)
            return Math.floor(seconds / 3600) + " h " + Math.floor(seconds % 3600 / 60) + " min"
        if (seconds >= 60)
            return Math.floor(seconds / 60) + " min " + (seconds % 60) + " s"
        return seconds + " s"
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 40
        Layout.leftMargin: 4
        spacing: 10

        Shared.AppButton {
            theme: root.theme
            primary: !root.rotating
            iconText: root.rotating ? "" : ""
            text: root.rotating ? "Stop" : "Play Group"
            enabled: !!root.group && root.group.count > 0
            onClicked: root.rotating ? Wallpapers.stopRotation() : Wallpapers.startGroup(root.group.id)
        }
        IconButton {
            theme: root.theme
            visible: root.rotating
            iconText: ""
            tip: "Previous"
            onClicked: Wallpapers.stepRotation(-1)
        }
        IconButton {
            theme: root.theme
            visible: root.rotating
            iconText: ""
            tip: "Next"
            onClicked: Wallpapers.stepRotation(1)
        }

        Text {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeNormal
            text: !root.group ? ""
                : root.rotating && root.nextSwitchMs > 0 ? "Next in " + root.countdown()
                : root.rotating ? "Playing"
                : root.group.count + (root.group.count === 1 ? " wallpaper" : " wallpapers")
        }

        Shared.AppSelect {
            Layout.preferredWidth: 170
            theme: root.theme
            options: root.intervals.map(i => i.text)
            label: options[selectedIndex] ?? ""
            selectedIndex: {
                const minutes = root.group ? root.group.intervalMinutes : 30
                const index = root.intervals.findIndex(i => i.minutes === minutes)
                return index < 0 ? 4 : index
            }
            onSelected: index => Wallpapers.setGroupInterval(root.group.id, root.intervals[index].minutes)
        }

        Text {
            text: "Shuffle"
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
        }
        Shared.AppToggle {
            theme: root.theme
            accessibleName: "Shuffle"
            checked: !!root.group && !!root.group.shuffle
            onToggled: value => Wallpapers.setGroupShuffle(root.group.id, value)
        }

        IconButton {
            theme: root.theme
            iconText: ""
            tip: "Rename Group"
            onClicked: root.rename()
        }
        IconButton {
            theme: root.theme
            danger: true
            iconText: ""
            tip: "Delete Group"
            onClicked: confirm.open()
        }
    }

    Shared.AppDialog {
        id: confirm
        theme: root.theme
        title: "Delete “" + (root.group ? root.group.name : "") + "”?"
        message: "The wallpapers stay in your library."
        acceptText: "Delete"
        destructive: true
        onAccepted: root.remove()
    }
}
