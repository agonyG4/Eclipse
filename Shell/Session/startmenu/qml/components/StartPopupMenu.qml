import QtQuick

// A small context menu inside the Start menu surface. `entries` is a list of
// {text, glyph, action}; an entry without text is a separator. A click
// anywhere outside closes it.
Item {
    id: root

    property var entries: []
    property bool dark: true
    property string fontFamily: ""
    property real menuRadius: 8
    property color accent: "#0a84ff"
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
        width: 232
        height: column.implicitHeight + 10
        radius: root.menuRadius
        color: root.dark ? Qt.rgba(0.17, 0.17, 0.18, 0.98) : Qt.rgba(0.98, 0.98, 0.98, 0.98)
        border.color: root.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.10)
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
                        color: root.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.10)
                    }

                    Rectangle {
                        visible: !entry.separator
                        anchors.fill: parent
                        radius: Math.max(3, root.menuRadius - 3)
                        color: entryArea.containsMouse
                            ? (root.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.06))
                            : "transparent"
                    }

                    StartGlyph {
                        visible: !entry.separator && !!entry.modelData.glyph
                        name: entry.modelData.glyph || ""
                        size: 16
                        color: root.dark ? "#e6e6e6" : "#1f1f1f"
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
                        color: root.dark ? "#f2f2f2" : "#1b1b1b"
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
