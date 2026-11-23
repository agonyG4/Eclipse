import QtQuick
import "../components"

// A menu bar item's picture in the edit gallery: tray image or builtin glyph.
Item {
    id: root
    objectName: "editItemIcon"

    ShellBarTheme { id: theme }

    property string icon: ""
    property string glyph: ""
    property int size: 28
    // Glyph colour; transparent follows the theme (white plates use their own).
    property color tint: "transparent"
    readonly property color glyphColor: tint.a > 0 ? tint
        : (theme.isLight ? theme.shellIconMain : "#ffffff")
    readonly property bool iconIsImage: icon.indexOf("image://") === 0
        || icon.indexOf("file://") === 0
        || icon.indexOf("qrc:/") === 0
        || icon.indexOf("/") === 0
    // Shown when a tray image fails to load, never an empty plate.
    property string fallbackGlyph: "\uDB80\uDC3B"
    readonly property bool imageFailed: iconIsImage
        && (picture.status === Image.Error || picture.status === Image.Null)
    readonly property bool hasPicture: iconIsImage || glyph !== ""

    width: size
    height: size

    // The same presenter as the bar and the Dock, so the picture is mipmapped
    // and stays sharp while the drag ghost shrinks.
    BarIcon {
        id: picture
        anchors.fill: parent
        iconSize: root.size
        visible: root.iconIsImage && !root.imageFailed
        source: root.iconIsImage ? root.icon : ""
    }

    AppleIcon {
        id: appleIcon
        anchors.centerIn: parent
        width: root.size
        height: root.size
        iconKey: root.iconIsImage ? "" : theme.iconKeyForGlyph(root.glyph)
        foreground: root.glyphColor
    }

    Text {
        anchors.centerIn: parent
        visible: root.imageFailed || (!root.iconIsImage && !appleIcon.hasIcon && root.glyph !== "")
        text: root.imageFailed ? root.fallbackGlyph : root.glyph
        color: root.glyphColor
        opacity: root.imageFailed ? 0.8 : 1
        font { family: theme.iconFontFamily; pixelSize: root.size }
    }
}
