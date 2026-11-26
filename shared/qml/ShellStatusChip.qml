import QtQuick

// Small status pill: a dot and a caption. Active chips use an accent tint and
// accent text, inactive ones a subtle fill and secondary text; colour and
// width animate between the two. Colours come only from the AppTheme.
Rectangle {
    id: root

    property var theme: AppThemeDefault
    property bool active: false
    property string text: ""
    readonly property color accent: theme.accent

    implicitWidth: chipRow.implicitWidth + 22
    implicitHeight: 26
    width: implicitWidth
    height: implicitHeight
    radius: height / 2
    color: active ? Qt.rgba(accent.r, accent.g, accent.b, 0.16)
        : (theme.isLight ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.07))

    Behavior on color { ColorAnimation { duration: Motion.duration("shared.shellStatusChip.ms200Linear"); easing: Motion.curve("shared.shellStatusChip.ms200Linear") } }
    Behavior on width { NumberAnimation { duration: Motion.duration("shared.shellStatusChip.ms240OutCubic"); easing: Motion.curve("shared.shellStatusChip.ms240OutCubic") } }

    Row {
        id: chipRow
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: root.active ? root.accent : root.theme.textTertiary
        }
        TypographyText {
            anchors.verticalCenter: parent.verticalCenter
            typography: root.theme.typography
            typographyRole: "caption"
            text: root.text
            color: root.active ? root.accent : root.theme.textSecondary
            font.weight: Font.DemiBold
        }
    }
}
