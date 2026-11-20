import QtQuick

Rectangle {
    id: root
    objectName: "menuItem"

    ShellBarTheme { id: theme }

    property string icon: ""
    property string text: ""
    property bool selected: false
    property color hoverColor: theme.shellSeparator
    property color textColor: theme.shellTextSecondary
    property color hoverTextColor: theme.shellTextActive
    property bool iconIsImage: icon.indexOf("image://") === 0
        || icon.indexOf("file://") === 0
        || icon.indexOf("qrc:/") === 0
        || icon.indexOf("/") === 0
    signal clicked()
    signal hovered()

    width: parent ? parent.width : 0
    height: Math.max(36, Math.ceil(theme.typography.role("label").pixelSize * theme.typography.role("label").lineHeight) + 16)
    radius: theme.shellRadiusMedium
    color: root.selected && root.enabled ? theme.shellHover
        : mouse.containsMouse && root.enabled ? root.hoverColor : "transparent"
    opacity: root.enabled ? 1 : theme.opacityMuted

    Behavior on color { ColorAnimation { duration: theme.animationFast } }
    Behavior on opacity { NumberAnimation { duration: theme.animationFast } }

    Row {
        anchors.fill: parent
        objectName: "menuItemRow"
        anchors.leftMargin: 12
        spacing: theme.spacingLarge

        Item {
            objectName: "menuItemIconSlot"
            width: root.icon === "" ? 0 : theme.fontSizeIcon
            height: parent.height

            Image {
                anchors.centerIn: parent
                width: Math.min(theme.fontSizeIcon, parent.width)
                height: width
                sourceSize: Qt.size(width, height)
                visible: root.iconIsImage
                source: root.iconIsImage ? root.icon : ""
                fillMode: Image.PreserveAspectFit
                smooth: true
            }

            Text {
                anchors.centerIn: parent
                visible: !root.iconIsImage && !appleIcon.hasIcon
                text: root.icon
                color: mouse.containsMouse && root.enabled
                    ? theme.shellIconActive : theme.shellIconMain
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
                Behavior on color { ColorAnimation { duration: theme.animationFast } }
            }

            AppleIcon {
                id: appleIcon
                anchors.centerIn: parent
                iconKey: root.iconIsImage ? "" : theme.iconKeyForGlyph(root.icon)
                foreground: mouse.containsMouse && root.enabled
                    ? theme.shellIconActive : theme.isLight ? theme.shellIconMain : "#ffffff"
            }
        }

        Text {
            objectName: "menuItemText"
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - 12
            text: root.text
            color: mouse.containsMouse && root.enabled
                ? root.hoverTextColor : root.textColor
            elide: Text.ElideRight
            font: theme.typography.font("label")
            lineHeight: theme.typography.role("label").lineHeight
            lineHeightMode: Text.ProportionalHeight
            renderType: Text.NativeRendering
            Behavior on color { ColorAnimation { duration: theme.animationFast } }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: root.enabled
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onEntered: root.hovered()
        onClicked: root.clicked()
    }
}
