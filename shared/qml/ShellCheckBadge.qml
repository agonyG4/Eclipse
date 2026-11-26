import QtQuick

// Round accent badge with a white check mark. Toggling `checked` fades and
// pops it in (OutBack). The ring is drawn in the panel colour so the badge
// reads on top of previews. Colours come only from the AppTheme.
Rectangle {
    id: root

    property var theme: AppThemeDefault
    property bool checked: false
    property int diameter: 18

    width: diameter
    height: diameter
    radius: diameter / 2
    visible: opacity > 0.01
    opacity: checked ? 1 : 0
    scale: checked ? 1 : 0.3
    color: theme.accent
    border.width: 2
    border.color: theme.isLight ? "white" : "#1c1c1e"

    Behavior on opacity { NumberAnimation { duration: Motion.duration("shared.shellCheckBadge.ms160Linear"); easing: Motion.curve("shared.shellCheckBadge.ms160Linear") } }
    Behavior on scale { NumberAnimation { duration: Motion.duration("shared.shellCheckBadge.ms320OutBackOvershoot2_4"); easing: Motion.curve("shared.shellCheckBadge.ms320OutBackOvershoot2_4") } }

    Text {
        anchors.centerIn: parent
        text: "✓"
        color: "white"
        font { pixelSize: Math.round(root.diameter * 0.55); bold: true }
    }
}
