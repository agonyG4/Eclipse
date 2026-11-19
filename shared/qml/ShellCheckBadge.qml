import QtQuick

// Round accent badge with a white check mark. Toggling `checked` fades and
// pops it in (OutBack). The ring is drawn in the panel colour so the badge
// reads on top of previews. Colours come only from ShellMaterialTheme.
Rectangle {
    id: root

    ShellMaterialTheme { id: ownMaterial }

    property ShellMaterialTheme material: ownMaterial
    property bool checked: false
    property int diameter: 18

    width: diameter
    height: diameter
    radius: diameter / 2
    visible: opacity > 0.01
    opacity: checked ? 1 : 0
    scale: checked ? 1 : 0.3
    color: material.iconAccent
    border.width: 2
    border.color: material.isLight ? "white" : "#1c1c1e"

    Behavior on opacity { NumberAnimation { duration: 160 } }
    Behavior on scale { NumberAnimation { duration: 320; easing.type: Easing.OutBack; easing.overshoot: 2.4 } }

    Text {
        anchors.centerIn: parent
        text: "✓"
        color: "white"
        font { pixelSize: Math.round(root.diameter * 0.55); bold: true }
    }
}
