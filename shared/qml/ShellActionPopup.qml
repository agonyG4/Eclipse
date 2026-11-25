import QtQuick

// A small context menu inside a shell surface. `entries` is a list of
// {text, glyph, action}; an entry without text is a separator. A click
// anywhere outside closes it.
Item {
    id: root

    property var entries: []
    property bool dark: true
    property string fontFamily: ""
    property real menuRadius: 8
    property real menuWidth: 232
    property color menuColor: dark ? Qt.rgba(0.17, 0.17, 0.18, 0.98) : Qt.rgba(0.98, 0.98, 0.98, 0.98)
    property color strokeColor: dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.10)
    property color hoverColor: dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.06)
    property color glyphColor: dark ? "#e6e6e6" : "#1f1f1f"
    property color textColor: dark ? "#f2f2f2" : "#1b1b1b"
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
