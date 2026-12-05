import QtQuick
import QtQuick.Layouts

Item {
    id: labelRoot

    property var theme: AppThemeDefault
    property string text: ""
    property color textSecondary: labelRoot.theme.textSecondary
    property color textHighlight: "#ffffff" // A slightly brighter option

    implicitWidth: layout.implicitWidth
    implicitHeight: layout.implicitHeight
    Layout.fillWidth: true

    RowLayout {
        id: layout
        spacing: labelRoot.theme.spacing
        anchors.fill: parent
        anchors.leftMargin: labelRoot.theme.sectionIndent

        Text {
            text: labelRoot.text
            font.family: labelRoot.theme.typography.role("caption").family
            font.pixelSize: labelRoot.theme.sectionPixelSize > 0 ? labelRoot.theme.sectionPixelSize
                : labelRoot.theme.typography.role("caption").pixelSize
            font.weight: labelRoot.theme.sectionWeight >= 0 ? labelRoot.theme.sectionWeight
                : labelRoot.theme.typography.role("caption").weight
            font.letterSpacing: labelRoot.theme.polished ? labelRoot.theme.sectionTracking
                : labelRoot.theme.typography.role("caption").letterSpacing
            color: labelRoot.textSecondary
            elide: Text.ElideRight
            Layout.maximumWidth: Math.min(260, Math.max(120, labelRoot.width * 0.45))

            // Add a very subtle inner shadow if needed, or just crisp text
            renderType: Text.NativeRendering
        }

        // Modern UI subtle dash line stretching next to the header
        Rectangle {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredHeight: 1
            visible: labelRoot.theme.sectionRule > 0
            color: labelRoot.theme.sectionRule === 2 ? labelRoot.theme.hairline : Qt.rgba(labelRoot.textSecondary.r, labelRoot.textSecondary.g, labelRoot.textSecondary.b, 0.22)
            // Just a small gradient fade out effect is premium
            gradient: labelRoot.theme.sectionRule === 1 ? fade : null
            Gradient {
                id: fade
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.rgba(labelRoot.textSecondary.r, labelRoot.textSecondary.g, labelRoot.textSecondary.b, 0.38) }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
    }
}
