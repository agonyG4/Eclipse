import QtQuick
import QtQuick.Layouts

Rectangle {
    id: cardRoot

    property var theme: AppThemeDefault
    Layout.fillWidth: true
    radius: cardRoot.theme.cardRadius
    color: cardRoot.theme.cardBg
    border.width: cardRoot.border.color.a > 0 ? 1 : 0
    border.color: cardRoot.theme.cardBorder
    // Margins inset the content on every side, top and bottom included.
    implicitHeight: Math.max(48, contentCol.implicitHeight + margins * 2)

    default property alias content: contentCol.data
    property real spacing: 0
    property real margins: 0

    AppSurfaceShadow { theme: cardRoot.theme; radius: cardRoot.radius }
    // Top-lit sheen (glass): fades from the theme's sheen to nothing.
    Rectangle {
        anchors.fill: parent
        radius: cardRoot.radius
        visible: cardRoot.theme.surfaceSheen.a > 0
        gradient: Gradient {
            GradientStop { position: 0; color: cardRoot.theme.surfaceSheen }
            GradientStop { position: 0.6; color: "transparent" }
        }
    }
    AppEdgeHighlight {
        theme: cardRoot.theme
        anchors { left: parent.left; right: parent.right; top: parent.top }
        radius: cardRoot.radius
    }

    ColumnLayout {
        id: contentCol
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: cardRoot.margins
        spacing: cardRoot.spacing
    }
}
