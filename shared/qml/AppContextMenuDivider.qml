import QtQuick

Rectangle {
    id: root

    property var theme: AppThemeDefault
    width: parent ? parent.width - 8 : 184
    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    height: visible ? 5 : 0
    color: "transparent"

    property color lineColor: root.theme.cardBorder

    Rectangle {
        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
        }
        height: 1
        color: parent.lineColor
    }
}
