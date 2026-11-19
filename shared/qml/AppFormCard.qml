import QtQuick
import QtQuick.Layouts

Rectangle {
    id: cardRoot

    property var theme: AppThemeDefault
    Layout.fillWidth: true
    radius: cardRoot.theme.cardRadius
    color: cardRoot.theme.cardBg
    border.width: 1
    border.color: cardRoot.theme.cardBorder
    // Margins inset the content on every side, top and bottom included.
    implicitHeight: Math.max(48, contentCol.implicitHeight + margins * 2)

    default property alias content: contentCol.data
    property real spacing: 0
    property real margins: 0

    ColumnLayout {
        id: contentCol
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: cardRoot.margins
        spacing: cardRoot.spacing
    }
}
