import QtQuick

ShellActionItem {
    id: root

    property var app: null
    property int iconSize: 32
    property real iconY: 14
    property real titleY: 54
    readonly property real titleHeight: title.implicitHeight
    property real titleInset: 4
    property int titleAlignment: Text.AlignHCenter
    property string fontFamily: ""
    property color textColor: "white"
    property color fillColor: "transparent"
    property color hoverColor: "#18ffffff"
    property color pressColor: "#28ffffff"
    property color hoverBorderColor: "transparent"
    property real backgroundInset: 0
    property real backgroundBorderWidth: 0
    property real pressedIconScale: 1

    implicitWidth: 84
    implicitHeight: 84
    readonly property string appName: app ? (app.name || "") : ""

    accessibleName: appName
    acceptsContextMenu: true

    Rectangle {
        anchors.fill: parent
        anchors.margins: root.backgroundInset
        radius: root.radius
        color: root.pressed ? root.pressColor : root.hovered || root.activeFocus ? root.hoverColor : root.fillColor
        border.width: root.backgroundBorderWidth
        border.color: root.hovered || root.activeFocus ? root.hoverBorderColor : "transparent"
    }

    ShellAppEntryIcon {
        y: root.iconY
        anchors.horizontalCenter: parent.horizontalCenter
        app: root.app
        size: root.iconSize
        scale: root.pressed ? root.pressedIconScale : 1
        Behavior on scale { NumberAnimation { duration: Motion.duration("shared.shellAppTile.ms90Linear"); easing: Motion.curve("shared.shellAppTile.ms90Linear") } }
    }

    Text {
        id: title
        y: root.titleY
        x: root.titleInset
        width: Math.max(0, parent.width - 2 * root.titleInset)
        horizontalAlignment: root.titleAlignment
        elide: Text.ElideRight
        text: root.appName
        color: root.textColor
        font.family: root.fontFamily
        font.pixelSize: 12
    }
}
