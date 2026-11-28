import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

Rectangle {
    id: root

    property var theme
    property var group: null
    property real nextSwitchMs: 0
    signal rename()
    signal remove()

    readonly property bool rotating: !!group && group.rotating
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

    implicitHeight: 60
    radius: root.theme.cardRadius
    color: root.theme.cardBg
    border.width: 1
    border.color: root.theme.cardBorder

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
        anchors { fill: parent; leftMargin: 14; rightMargin: 10 }
        spacing: 10

        Shared.AppButton {
            theme: root.theme
            primary: !root.rotating
            iconText: root.rotating ? "" : ""
            text: root.rotating ? "Stop" : "Play Group"
            enabled: !!root.group && root.group.count > 0
            onClicked: root.rotating ? Wallpapers.stopRotation() : Wallpapers.startGroup(root.group.id)
        }
        Shared.AppButton {
            theme: root.theme
            flat: true
            visible: root.rotating
            iconText: ""
            minWidth: 34
            onClicked: Wallpapers.stepRotation(-1)
        }
        Shared.AppButton {
            theme: root.theme
            flat: true
            visible: root.rotating
            iconText: ""
            minWidth: 34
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

        Select {
            Layout.preferredWidth: 170
            theme: root.theme
            options: root.intervals.map(i => i.text)
            currentIndex: {
                const minutes = root.group ? root.group.intervalMinutes : 30
                const index = root.intervals.findIndex(i => i.minutes === minutes)
                return index < 0 ? 4 : index
            }
            onActivated: index => Wallpapers.setGroupInterval(root.group.id, root.intervals[index].minutes)
        }

        Toggle {
            theme: root.theme
            text: "Shuffle"
            checked: !!root.group && root.group.shuffle
            onToggled: value => Wallpapers.setGroupShuffle(root.group.id, value)
        }

        Shared.AppButton {
            theme: root.theme
            flat: true
            iconText: ""
            minWidth: 34
            onClicked: root.rename()
        }
        Shared.AppButton {
            theme: root.theme
            flat: true
            danger: true
            iconText: ""
            minWidth: 34
            onClicked: confirm.open()
        }
    }

    Popup {
        id: confirm
        x: root.width - width - 8
        y: root.height + 6
        padding: 14
        modal: true
        background: Rectangle {
            radius: 12
            color: root.theme.popupBg
            border.width: 1
            border.color: root.theme.cardBorder
        }
        contentItem: ColumnLayout {
            spacing: 10
            Text {
                text: "Delete “" + (root.group ? root.group.name : "") + "”?\nThe wallpapers stay in your library."
                color: root.theme.textPrimary
                font.pixelSize: root.theme.fontSizeNormal
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Shared.AppButton { theme: root.theme; flat: true; text: "Cancel"; onClicked: confirm.close() }
                Shared.AppButton {
                    theme: root.theme
                    danger: true
                    primary: true
                    text: "Delete"
                    onClicked: { confirm.close(); root.remove() }
                }
            }
        }
    }
}
