import QtQuick

// Small status pill: a dot and a caption. Active chips use an accent tint and
// accent text, inactive ones a subtle fill and secondary text; colour and
// width animate between the two. Colours come only from ShellMaterialTheme.
Rectangle {
    id: root

    ShellMaterialTheme { id: ownMaterial }

    property ShellMaterialTheme material: ownMaterial
    property bool active: false
    property string text: ""
    readonly property color accent: material.iconAccent

    implicitWidth: chipRow.implicitWidth + 22
    implicitHeight: 26
    width: implicitWidth
    height: implicitHeight
    radius: height / 2
    color: active ? Qt.rgba(accent.r, accent.g, accent.b, 0.16)
        : (material.isLight ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.07))

    Behavior on color { ColorAnimation { duration: 200 } }
    Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

    Row {
        id: chipRow
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: root.active ? root.accent : root.material.textDim
        }
        TypographyText {
            anchors.verticalCenter: parent.verticalCenter
            typography: root.material.typography
            typographyRole: "caption"
            text: root.text
            color: root.active ? root.accent : root.material.textSecondary
            font.weight: Font.DemiBold
        }
    }
}
