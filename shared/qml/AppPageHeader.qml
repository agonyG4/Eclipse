import QtQuick
import QtQuick.Layouts
// The title block every settings page opens with: a large title, an optional
// one-line description, and an optional trailing control (a switch or action).
Item {
    id: header

    property var theme: AppThemeDefault
    property string title: ""
    property string subtitle: ""
    property string titleObjectName: ""
    default property alias trailing: trailingSlot.data
    // Optional leading element (e.g. an icon tile) shown left of the title block.
    property alias leading: leadingSlot.data

    Layout.fillWidth: true
    Layout.bottomMargin: header.theme.spacingXLarge
    implicitHeight: row.implicitHeight

    RowLayout {
        id: row
        anchors { left: parent.left; right: parent.right; top: parent.top }
        spacing: header.theme.spacingLarge

        Item {
            id: leadingSlot
            Layout.alignment: Qt.AlignVCenter
            visible: children.length > 0
            implicitWidth: children.length > 0 ? children[0].implicitWidth : 0
            implicitHeight: children.length > 0 ? children[0].implicitHeight : 0
            Layout.preferredWidth: implicitWidth
            Layout.preferredHeight: implicitHeight
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: header.theme.spacingMicro

            AppDisplayLabel {

                theme: header.theme
                objectName: header.titleObjectName
                Layout.fillWidth: true
                text: header.title
                font.pixelSize: header.theme.titlePixelSize > 0 ? header.theme.titlePixelSize
                    : header.theme.typography.role("display").pixelSize
                font.weight: header.theme.titleWeight >= 0 ? header.theme.titleWeight
                    : header.theme.typography.role("display").weight
                font.letterSpacing: header.theme.polished ? header.theme.titleTracking
                    : header.theme.typography.role("display").letterSpacing
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            AppTextLabel {
                theme: header.theme
                Layout.fillWidth: true
                visible: header.subtitle !== ""
                text: header.subtitle
                textColor: header.theme.textSecondary
                font.pixelSize: header.theme.typography.role("body").pixelSize
                wrapMode: Text.WordWrap
            }
        }

        Item {
            id: trailingSlot
            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
            implicitWidth: children.length > 0 ? children[0].implicitWidth : 0
            implicitHeight: children.length > 0 ? children[0].implicitHeight : 0
            Layout.preferredWidth: implicitWidth
            Layout.preferredHeight: implicitHeight
        }
    }
}
