import QtQuick

// One-pixel hairline in the shell separator colour. Horizontal by default;
// set `vertical` for a column divider. Fill the cross axis with anchors or
// leave the width/height to the parent layout.
Rectangle {
    id: root

    ShellMaterialTheme { id: ownMaterial }

    property ShellMaterialTheme material: ownMaterial
    property bool vertical: false

    implicitWidth: vertical ? 1 : 0
    implicitHeight: vertical ? 0 : 1
    color: material.separator
}
