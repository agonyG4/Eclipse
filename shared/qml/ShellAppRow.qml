import QtQuick

ShellActionItem {
    id: root

    property var app: null
    property int iconSize: 24
    property int iconPadding: 0
    property int leftInset: 12
    property string subtitle: ""
    property bool elideSubtitle: true
    property bool selected: false
    property string fontFamily: ""
    property int titleSize: 13
    property color textColor: "white"
    property color subtitleColor: "#a0a0a0"
    property color iconPlateColor: "transparent"
    property color hoverColor: "#18ffffff"
    property color pressColor: "#28ffffff"
    property color selectionColor: pressColor
    property color selectionIndicatorColor: "transparent"
    property real backgroundInset: 0

    implicitHeight: 40
    readonly property string appName: app ? (app.name || "") : ""

    accessibleName: appName
    acceptsContextMenu: true

    Rectangle {
        anchors.fill: parent
        anchors.margins: root.backgroundInset
        radius: root.radius
        color: root.selected ? root.selectionColor : root.pressed ? root.pressColor
            : root.hovered || root.activeFocus ? root.hoverColor : "transparent"

        Rectangle {
            visible: root.selected && root.selectionIndicatorColor.a > 0
            width: 3
            height: 16
            radius: 1.5
            anchors.verticalCenter: parent.verticalCenter
            color: root.selectionIndicatorColor
        }
    }

    Rectangle {
        id: plate
        x: root.leftInset
        anchors.verticalCenter: parent.verticalCenter
        width: root.iconSize + 2 * root.iconPadding
        height: width
        color: root.iconPlateColor

        ShellAppEntryIcon {
            anchors.centerIn: parent
            app: root.app
            size: root.iconSize
        }
    }

    Column {
        anchors.left: plate.right
        anchors.leftMargin: 12
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter

        Text {
            width: parent.width
            elide: Text.ElideRight
            text: root.appName
            color: root.textColor
            font.family: root.fontFamily
            font.pixelSize: root.titleSize
        }

        Text {
            visible: root.subtitle !== ""
            width: root.elideSubtitle ? parent.width : implicitWidth
            elide: root.elideSubtitle ? Text.ElideRight : Text.ElideNone
            text: root.subtitle
            color: root.subtitleColor
            font.family: root.fontFamily
            font.pixelSize: 12
        }
    }
}
