import QtQuick
import QtQuick.Controls

// The inset, rounded, translucent card Settings' sidebar sits in. Content is
// stacked in a column inside a scroll view.
Item {
    id: root

    property var theme: AppThemeDefault
    default property alias contentData: contentColumn.data

    property real topMargin: 10
    property real bottomMargin: 10
    property real leftMargin: 10
    property real rightMargin: 8
    property real cornerRadius: theme.sidebarRadius
    property color backgroundColor: theme.sidebarBackground
    property color washColor: theme.sidebarWash
    property color borderColor: theme.sidebarBorder
    property int borderWidth: 1
    property real contentTopPadding: 16
    property real contentBottomPadding: 16
    property real contentSpacing: 2
    property bool clipContent: true

    Rectangle {
        id: card
        anchors {
            fill: parent
            topMargin: root.topMargin
            bottomMargin: root.bottomMargin
            leftMargin: root.leftMargin
            rightMargin: root.rightMargin
        }

        radius: root.cornerRadius
        clip: root.clipContent
        color: root.backgroundColor

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: root.washColor
            visible: color.a > 0
        }

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: root.theme.surfaceSheen.a > 0
            gradient: Gradient {
                GradientStop { position: 0; color: root.theme.surfaceSheen }
                GradientStop { position: 0.35; color: "transparent" }
            }
        }

        AppEdgeHighlight {
            theme: root.theme
            anchors { left: parent.left; right: parent.right; top: parent.top }
            radius: parent.radius
        }

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            visible: root.borderColor.a > 0
            border.width: root.borderWidth
            border.color: root.borderColor
        }

        ScrollView {
            anchors.fill: parent
            contentWidth: availableWidth
            ScrollBar.vertical.policy: ScrollBar.AlwaysOff
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            clip: true

            Column {
                id: contentColumn
                width: parent.width
                topPadding: root.contentTopPadding
                bottomPadding: root.contentBottomPadding
                spacing: root.contentSpacing
            }
        }
    }
}
