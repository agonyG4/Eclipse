import QtQuick

// The Eclipse context menu, for shell surfaces and apps alike. `entries` is a list of
// {text, glyph, action}; an entry without text is a separator. A click
// anywhere outside closes it.
Item {
    id: root

    property var entries: []
    // The Eclipse shell material, as the Launcher menu uses it. Surfaces with
    // their own palette (the Windows-style menus) override the colors.
    ShellMaterialTheme { id: ownMaterial }
    property ShellMaterialTheme material: ownMaterial
    property bool dark: !material.isLight
    property string fontFamily: ""
    property real menuRadius: material.radiusLarge
    property real menuWidth: 232
    property color menuColor: material.surfaceElevated
    property color strokeColor: material.border
    property color hoverColor: material.hover
    property color glyphColor: material.iconActive
    property color textColor: material.textMain
    signal triggered(string action)

    anchors.fill: parent
    visible: false
    z: 1000

    function popup(x, y, items) {
        root.entries = items
        root.visible = true
        const maxX = root.width - card.width - 8
        const maxY = root.height - card.height - 8
        card.x = Math.max(8, Math.min(x, maxX))
        card.y = Math.max(8, Math.min(y, maxY))
    }
    function dismiss() { root.visible = false }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: root.dismiss()
    }

    ShellActionMenuCard {
        id: card
        width: root.menuWidth
        height: implicitHeight
        entries: root.entries
        fontFamily: root.fontFamily
        menuRadius: root.menuRadius
        color: root.menuColor
        strokeColor: root.strokeColor
        hoverColor: root.hoverColor
        glyphColor: root.glyphColor
        textColor: root.textColor
        onActivated: action => {
            root.dismiss()
            root.triggered(action)
        }
    }
}
