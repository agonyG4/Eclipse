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

    Rectangle {
        id: card
        width: root.menuWidth
        height: column.implicitHeight + 10
        radius: root.menuRadius
        color: root.menuColor
        border.color: root.strokeColor
        border.width: 1

        Column {
            id: column
            x: 5
            y: 5
            width: parent.width - 10

            Repeater {
                model: root.entries
                delegate: Item {
                    id: entry
                    required property var modelData
                    readonly property bool separator: !modelData.text
                    width: column.width
                    height: separator ? 9 : 32

                    Rectangle {
                        visible: entry.separator
                        anchors.verticalCenter: parent.verticalCenter
                        x: 8
                        width: parent.width - 16
                        height: 1
                        color: root.strokeColor
                    }

                    Rectangle {
                        visible: !entry.separator
                        anchors.fill: parent
                        radius: Math.max(3, root.menuRadius - 3)
                        color: entryArea.containsMouse ? root.hoverColor : "transparent"
                    }

                    ShellActionGlyph {
                        visible: !entry.separator && !!entry.modelData.glyph
                        name: entry.modelData.glyph || ""
                        size: 16
                        color: root.glyphColor
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Text {
                        visible: !entry.separator
                        text: entry.modelData.text || ""
                        x: 36
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 44
                        elide: Text.ElideRight
                        color: root.textColor
                        font.family: root.fontFamily
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: entryArea
                        anchors.fill: parent
                        enabled: !entry.separator
                        hoverEnabled: true
                        onClicked: {
                            root.dismiss()
                            root.triggered(entry.modelData.action)
                        }
                    }
                }
            }
        }
    }
}
