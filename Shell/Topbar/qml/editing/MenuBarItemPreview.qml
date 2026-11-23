import QtQuick
import Astrea.Shared as Shared
import "../components"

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
    // Optional overrides so a preview can be drawn at exactly the size the bar
    // draws the item (the edit gallery's drag ghost). Unset (-1 / 0 / null)
    // they follow `iconSize` and the text role.
    property real rowSpacing: -1
    property real textPixelSize: 0
    property Shared.Typography textTypography: null
    property real dotHeight: iconSize * 0.34
    property real activeDotWidth: iconSize * 1.1
    property real dotGap: Math.round(iconSize * 0.22)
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

    spacing: rowSpacing >= 0 ? rowSpacing : Math.round(iconSize * 0.36)
    Shared.Typography { id: defaultTypography }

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
        spacing: root.dotGap
        Repeater {
            model: 4
            delegate: Rectangle {
                required property int index
                anchors.verticalCenter: parent.verticalCenter
                width: index === 0 ? root.activeDotWidth : root.dotHeight
                height: root.dotHeight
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
        id: sampleText
        typography: root.textTypography ? root.textTypography : defaultTypography
        visible: root.sample !== ""
        anchors.verticalCenter: parent.verticalCenter
        typographyRole: root.textRole
        text: root.sample
        color: root.tint.a > 0 ? root.tint : theme.shellTextActive
        font.weight: root.textTypography ? resolvedStyle.weight : Font.Medium
        font.pixelSize: root.textPixelSize > 0 ? root.textPixelSize : resolvedStyle.pixelSize
        font.features: { "tnum": 1 }
    }
}
