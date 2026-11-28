import QtQuick

// The Astrea toggle (as in Settings) with an optional leading label.
Item {
    id: root

    property var theme
    property bool checked: false
    property string text: ""
    signal toggled(bool checked)

    implicitWidth: row.implicitWidth
    implicitHeight: 32
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Keys.onSpacePressed: root.toggled(!root.checked)

    Row {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.text !== ""
            text: root.text
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeNormal
        }
        Item {
            width: 40
            height: 24
            Rectangle {
                id: track
                anchors.centerIn: parent
                width: 36
                height: 20
                radius: 10
                color: root.checked ? root.theme.accent
                    : (root.theme.isLight ? Qt.rgba(0, 0, 0, 0.18) : Qt.rgba(1, 1, 1, 0.18))
                Behavior on color { ColorAnimation { duration: root.theme.animationFast } }
            }
            Rectangle {
                width: area.pressed ? 18 : 14
                height: 14
                radius: 7
                color: "#ffffff"
                anchors.verticalCenter: track.verticalCenter
                x: track.x + (root.checked ? track.width - width - 3 : 3)
                Behavior on x { NumberAnimation { duration: root.theme.animationFast; easing.type: Easing.OutCubic } }
                Behavior on width { NumberAnimation { duration: root.theme.animationQuick } }
            }
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled(!root.checked)
    }
}
