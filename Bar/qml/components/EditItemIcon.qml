import QtQuick

// A menu bar item's picture in the edit gallery: tray image or builtin glyph.
Item {
    id: root
    objectName: "editItemIcon"

    ShellBarTheme { id: theme }

    property string icon: ""
    property string glyph: ""
    property int size: 28
    readonly property bool iconIsImage: icon.indexOf("image://") === 0
        || icon.indexOf("file://") === 0
        || icon.indexOf("qrc:/") === 0
        || icon.indexOf("/") === 0
    readonly property bool hasPicture: iconIsImage || glyph !== ""

    width: size
    height: size

    Image {
        anchors.fill: parent
        visible: root.iconIsImage
        source: root.iconIsImage ? root.icon : ""
        sourceSize: Qt.size(root.size * 2, root.size * 2)
        fillMode: Image.PreserveAspectFit
        smooth: true
    }

    AppleIcon {
        id: appleIcon
        anchors.centerIn: parent
        width: root.size
        height: root.size
        iconKey: root.iconIsImage ? "" : theme.iconKeyForGlyph(root.glyph)
        foreground: theme.isLight ? theme.shellIconMain : "#ffffff"
    }

    Text {
        anchors.centerIn: parent
        visible: !root.iconIsImage && !appleIcon.hasIcon && root.glyph !== ""
        text: root.glyph
        color: theme.shellIconMain
        font { family: theme.iconFontFamily; pixelSize: root.size }
    }
}
