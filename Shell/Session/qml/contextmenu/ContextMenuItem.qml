import QtQuick
import QtQuick.Shapes
import Qt5Compat.GraphicalEffects as Legacy

Rectangle {
    id: root

    ShellMenuTheme { id: theme }

    property string token: ""
    property string label: ""
    property string icon: ""
    readonly property string appleActionKey: icon === "preferences-system" ? "settings"
        : icon === "window-close" ? "force-quit"
        : icon === "list-add" ? "check"
        : icon === "list-remove" ? "force-quit" : ""
    property string shortcut: ""
    property bool nodeEnabled: true
    property bool selected: false
    property bool hasChildren: false
    property int checkType: 0
    property int checkState: 0
    property bool destructive: false
    readonly property bool mouseHovered: mouse.containsMouse
    signal hovered()
    signal triggered()

    Accessible.role: Accessible.MenuItem
    Accessible.name: root.label
    Accessible.description: root.shortcut

    height: theme.contextMenuNormalRowHeight
    radius: theme.shellRadiusMedium
    color: root.selected && root.nodeEnabled ? theme.shellHover
        : mouse.pressed && root.nodeEnabled ? theme.shellPressed : "transparent"
    opacity: root.nodeEnabled ? 1 : theme.opacityMuted

    Row {
        anchors.fill: parent
        anchors.leftMargin: theme.contextMenuRowHorizontalMargin
        anchors.rightMargin: theme.contextMenuRowHorizontalMargin
        spacing: theme.contextMenuRowSpacing

        Item {
            id: iconSlot
            width: theme.contextMenuIconSlotWidth
            height: parent.height

            Image {
                id: nativeIcon
                anchors.centerIn: parent
                width: 18
                height: 18
                sourceSize: Qt.size(18, 18)
                visible: root.icon !== "" && (root.icon.indexOf("image://") === 0
                                               || root.icon.indexOf("file://") === 0
                                               || root.icon.indexOf("qrc:/") === 0
                                               || root.icon.indexOf("/") === 0)
                source: visible ? root.icon : ""
                fillMode: Image.PreserveAspectFit
            }

            // "glyph:<name>" draws one of the Start menu's line glyphs.
            Shape {
                id: lineGlyph
                readonly property string glyphName: root.icon.indexOf("glyph:") === 0
                    ? root.icon.substring(6) : ""
                readonly property var paths: ({
                    "open": "M14 4h6v6 M20 4l-9 9 M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5",
                    "taskbar": "M3 17h18v3H3Z M7 18.5h.5 M10.5 18.5h.5",
                    "pin": "M9 4h6 M10 4v5l-3 4h10l-3-4V4 M12 13v7",
                    "unpin": "M9 4h6 M10 4v5l-3 4h10l-3-4V4 M12 13v7 M4 4l16 16",
                    "chevron-up": "M18 15l-6-6-6 6"
                })
                anchors.centerIn: parent
                width: 24
                height: 24
                visible: glyphName !== "" && paths[glyphName] !== undefined
                scale: 16 / 24
                layer.enabled: visible
                layer.samples: 4
                layer.smooth: true
                ShapePath {
                    strokeColor: root.destructive ? theme.shellIconWarning : theme.shellIconMain
                    strokeWidth: 1.7 * 24 / 16
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: lineGlyph.glyphName !== "" ? (lineGlyph.paths[lineGlyph.glyphName] || "") : "" }
                }
            }

            Image {
                id: appleActionIcon
                anchors.centerIn: parent
                width: 18
                height: 18
                sourceSize: Qt.size(18, 18)
                fillMode: Image.PreserveAspectFit
                mipmap: false
                readonly property bool selectedApple: typeof ThemeController !== "undefined"
                    && ThemeController
                source: {
                    if (!selectedApple || root.appleActionKey === "")
                        return ""
                    const revision = ThemeController.navigationIconOverridesRevision
                    const theme = ThemeController.navigationIconTheme
                    return theme.length > 0 && ThemeController.navigationIconWeight.length > 0
                        && ThemeController.themedNavigationIcon
                        ? ThemeController.themedNavigationIcon(root.appleActionKey) : ""
                }
                visible: source.toString() !== ""
                layer.enabled: visible
                layer.effect: Legacy.ColorOverlay {
                    color: root.destructive ? theme.shellIconWarning : theme.shellIconMain
                }
            }

            Text {
                anchors.centerIn: parent
                visible: root.icon !== "" && !nativeIcon.visible && !appleActionIcon.visible
                    && !lineGlyph.visible
                    && root.icon.indexOf("glyph:") !== 0
                text: root.icon
                color: root.destructive ? theme.shellIconWarning : theme.shellIconMain
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
                elide: Text.ElideRight
            }

            Text {
                anchors.centerIn: parent
                visible: root.checkType !== 0
                text: root.checkType === 2
                    ? (root.checkState === 2 ? "●" : "○")
                    : (root.checkState === 2 ? "✓" : "")
                color: root.nodeEnabled ? theme.shellTextActive : theme.shellTextSecondary
                font.pixelSize: theme.fontSizeBody
            }
        }

        Text {
            id: labelText
            LayoutMirroring.enabled: false
            width: Math.max(0, parent.width - iconSlot.width
                                - (shortcutText.visible ? shortcutText.implicitWidth : 0)
                                - (arrowText.visible ? arrowText.implicitWidth : 0)
                                - parent.spacing * (1 + (shortcutText.visible ? 1 : 0)
                                                     + (arrowText.visible ? 1 : 0)))
            anchors.verticalCenter: parent.verticalCenter
            text: root.label
            color: root.destructive ? theme.shellIconWarning : theme.shellTextActive
            elide: Text.ElideRight
            font: theme.labelFont
            lineHeight: theme.typography.role("label").lineHeight
            lineHeightMode: Text.ProportionalHeight
            renderType: Text.NativeRendering
        }

        Text {
            id: shortcutText
            anchors.verticalCenter: parent.verticalCenter
            text: root.shortcut
            color: theme.shellTextSecondary
            font: theme.captionFont
            lineHeight: theme.typography.role("caption").lineHeight
            lineHeightMode: Text.ProportionalHeight
            renderType: Text.NativeRendering
            visible: root.shortcut !== ""
        }

        Text {
            id: arrowText
            anchors.verticalCenter: parent.verticalCenter
            text: root.hasChildren ? "›" : ""
            color: theme.shellTextSecondary
            font: theme.labelFont
            lineHeight: theme.typography.role("label").lineHeight
            lineHeightMode: Text.ProportionalHeight
            renderType: Text.NativeRendering
            visible: root.hasChildren
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.nodeEnabled
        hoverEnabled: true
        cursorShape: root.nodeEnabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onEntered: root.hovered()
        onClicked: root.triggered()
    }
}
