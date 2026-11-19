import QtQuick
import Astrea.Shared as Shared

// A menu bar item drawn the way the bar shows it in one of its looks: its
// icon and, for looks that carry text, a sample (the time, the level, the
// network name). Used by the edit gallery's previews and drag ghosts.
Row {
    id: root
    objectName: "menuBarItemPreview"

    ShellBarTheme { id: theme }

    property string itemKey: ""
    property string icon: ""
    property string glyph: ""
    property string variant: ""
    property int iconSize: 18
    property color tint: "transparent"
    property string textRole: "label"
    // The bar's clock service, so the clock reads exactly as in the bar.
    property var clockService: null
    // Ticks so a clock preview keeps the right minute.
    property date now: new Date()

    readonly property string sample: {
        const unused = root.now
        if (itemKey === "builtin:clock") {
            const time = clockService && clockService.timeText
                ? clockService.timeText : Qt.formatDateTime(root.now, "HH:mm")
            const date = clockService && clockService.dateText
                ? clockService.dateText : Qt.formatDateTime(root.now, "ddd d MMM")
            return variant === "time" ? time : date + "  " + time
        }
        if (itemKey === "builtin:volume")
            return variant === "value" ? "60%" : ""
        if (itemKey === "builtin:network")
            return variant === "name" ? "Wi-Fi" : ""
        return ""
    }

    spacing: Math.round(iconSize * 0.36)

    Timer {
        running: root.visible && root.itemKey === "builtin:clock" && !root.clockService
        interval: 15000
        repeat: true
        onTriggered: root.now = new Date()
    }

    // The workspace dots: the active one long, the others round.
    Row {
        visible: root.itemKey === "builtin:workspaces"
        anchors.verticalCenter: parent.verticalCenter
        spacing: Math.round(root.iconSize * 0.22)
        Repeater {
            model: 4
            delegate: Rectangle {
                required property int index
                anchors.verticalCenter: parent.verticalCenter
                width: index === 0 ? root.iconSize * 1.1 : root.iconSize * 0.34
                height: root.iconSize * 0.34
                radius: height / 2
                color: root.tint.a > 0 ? root.tint : theme.shellTextActive
                opacity: index === 0 ? 1 : 0.35
            }
        }
    }

    EditItemIcon {
        visible: root.itemKey !== "builtin:workspaces"
        anchors.verticalCenter: parent.verticalCenter
        icon: root.icon
        glyph: root.glyph
        size: root.iconSize
        tint: root.tint
    }

    Shared.TypographyText {
        visible: root.sample !== ""
        anchors.verticalCenter: parent.verticalCenter
        typographyRole: root.textRole
        text: root.sample
        color: root.tint.a > 0 ? root.tint : theme.shellTextActive
        font.weight: Font.Medium
        font.features: { "tnum": 1 }
    }
}
