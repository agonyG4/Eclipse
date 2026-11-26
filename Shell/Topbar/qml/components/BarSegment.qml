import QtQuick
import Astrea.Shared as MotionShared

Item {
    id: root

    ShellBarTheme { id: theme }

    default property alias contentData: content.data
    property bool interactive: false
    property bool active: false
    readonly property real surfaceRadius: theme.shellRadiusLarge - 2
    property int segmentHeight: theme.pillHeight
    property int fixedWidth: 0
    // How much of the pill's width is not drawn yet on each side: the window is
    // already as wide as the pill will be while a gap opens or closes, and the
    // visible edge follows the items.
    property real leadingInset: 0
    property real trailingInset: 0
    readonly property alias surface: segmentSurface
    property int horizontalPadding: 10
    property alias spacing: content.spacing
    signal clicked()

    implicitWidth: content.implicitWidth + horizontalPadding * 2
    implicitHeight: segmentHeight
    width: fixedWidth > 0 ? fixedWidth : implicitWidth
    height: segmentHeight
    opacity: 0

    function reveal() { opacity = 1 }

    Component.onCompleted: reveal()

    HoverHandler { id: hoverHandler }

    Rectangle {
        id: segmentSurface
        objectName: "barSegmentSurface"
        anchors.fill: parent
        anchors.leftMargin: root.leadingInset
        anchors.rightMargin: root.trailingInset
        radius: root.surfaceRadius
        color: theme.shellBackground
        border.color: hoverHandler.hovered ? theme.shellBorderHover : theme.shellBorder
        border.width: 1
        Behavior on border.color { ColorAnimation { duration: theme.animationNormal } }
    }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: theme.spacing
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.interactive
        hoverEnabled: false
        onClicked: root.clicked()
    }

    Behavior on opacity {
        NumberAnimation { duration: theme.animationSlow; easing: MotionShared.Motion.curve("curves.outCubic") }
    }
}
