import QtQuick
import QtQuick.Layouts
// Centered secondary message for an empty list inside a card.
Item {
    id: root

    property var theme: AppThemeDefault

    property string text: ""

    Layout.fillWidth: true
    Layout.preferredHeight: visible ? implicitHeight : 0
    implicitHeight: 64
    Accessible.role: Accessible.StaticText
    Accessible.name: root.text

    Text {
        anchors.fill: parent
        anchors.leftMargin: root.theme.spacingXLarge
        anchors.rightMargin: root.theme.spacingXLarge
        text: root.text
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
        color: root.theme.textSecondary
        font.family: root.theme.typography.role("body").family
        font.pixelSize: root.theme.typography.role("body").pixelSize
        lineHeight: root.theme.typography.role("body").lineHeight
        lineHeightMode: Text.ProportionalHeight
        font.letterSpacing: root.theme.typography.role("body").letterSpacing
    }
}
