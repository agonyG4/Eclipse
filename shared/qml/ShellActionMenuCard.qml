import QtQuick

// The rows of an Eclipse context menu: `entries` is a list of
// {text, glyph, action}; an entry without text is a separator. Used by
// ShellActionPopup (inside a shell surface) and AppActionMenu (own surface).
Rectangle {
    id: root

    property var entries: []
    property string fontFamily: ""
    property real menuRadius: 8
    property color strokeColor: "transparent"
    property color hoverColor: "transparent"
    property color glyphColor: "white"
    property color textColor: "white"
    signal activated(string action)

    implicitHeight: column.implicitHeight + 10
    radius: root.menuRadius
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
                    onClicked: root.activated(entry.modelData.action)
                }
            }
        }
    }
}
