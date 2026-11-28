import QtQuick
import QtQuick.Controls

// A themed drop-down: a capsule with the current choice that opens a list.
Item {
    id: root

    property var theme
    property var options: [] // strings
    property int currentIndex: 0
    signal activated(int index)

    implicitWidth: 150
    implicitHeight: 32
    activeFocusOnTab: true
    Accessible.role: Accessible.ComboBox
    Accessible.name: label.text
    Keys.onSpacePressed: list.open()

    Rectangle {
        anchors.fill: parent
        radius: root.theme.controlRadius
        color: area.containsMouse || list.visible ? root.theme.controlHoverFill : root.theme.controlSubtleFill
        border.width: 1
        border.color: root.theme.cardBorder
        Behavior on color { ColorAnimation { duration: root.theme.animationFast } }
    }
    Text {
        id: label
        anchors { left: parent.left; right: chevron.left; leftMargin: 12; rightMargin: 6; verticalCenter: parent.verticalCenter }
        text: root.options[root.currentIndex] ?? ""
        elide: Text.ElideRight
        color: root.theme.textPrimary
        font.pixelSize: root.theme.fontSizeNormal
    }
    Text {
        id: chevron
        anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
        text: ""
        font.family: root.theme.iconFontFamily
        font.pixelSize: 10
        color: root.theme.textSecondary
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: list.visible ? list.close() : list.open()
    }

    Popup {
        id: list
        y: root.height + 4
        width: Math.max(root.width, 160)
        padding: 4
        background: Rectangle {
            radius: root.theme.radiusMedium
            color: root.theme.popupBg
            border.width: 1
            border.color: root.theme.cardBorder
        }
        contentItem: ListView {
            implicitHeight: Math.min(contentHeight, 32 * 8)
            clip: true
            model: root.options
            boundsBehavior: Flickable.StopAtBounds
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 32
                radius: root.theme.radiusSmall
                color: index === root.currentIndex ? root.theme.selectedFill
                    : rowArea.containsMouse ? root.theme.rowHoverFill : "transparent"
                Text {
                    anchors { left: parent.left; right: parent.right; leftMargin: 10; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    text: modelData
                    elide: Text.ElideRight
                    color: root.theme.textPrimary
                    font.pixelSize: root.theme.fontSizeNormal
                }
                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        list.close()
                        root.activated(index)
                    }
                }
            }
        }
    }
}
