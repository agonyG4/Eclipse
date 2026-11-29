import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared

ColumnLayout {
    id: root
    property var theme
    property var groups: []
    signal openGroup(string id)
    signal createGroup()
    spacing: 18

    Shared.AppPageHeader {
        theme: root.theme
        title: qsTr("Collections")
        subtitle: qsTr("Organize wallpapers into groups and automatic rotations.")
        Layout.bottomMargin: 0
        Shared.AppButton {
            theme: root.theme
            iconText: ""
            text: qsTr("New Collection")
            onClicked: root.createGroup()
        }
    }
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        GridView {
            id: grid
            anchors.fill: parent
            clip: true
            model: root.groups
            cellWidth: Math.floor(width / Math.max(2, Math.floor(width / 280)))
            cellHeight: Math.round((cellWidth - 16) * 9/16) + 76
            cacheBuffer: cellHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            delegate: Rectangle {
                id: collection
                required property var modelData
                width: grid.cellWidth - 16
                height: grid.cellHeight - 16
                radius: 12
                border.width: 1
                border.color: root.theme.cardBorder
                color: root.theme.cardBg
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name || ""
                Accessible.onPressAction: root.openGroup(modelData.id)
                WallpaperPreview {
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
                    height: Math.round(width * 9/16)
                    source: (collection.modelData.items || []).find(i => i.preview)?.preview || ""
                    radius: 11
                    previewLogicalWidth: 320
                    maximumPixelWidth: 768
                }
                ColumnLayout {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 10 }
                    spacing: 3
                    Shared.TitleText {
                        Layout.fillWidth: true
                        text: collection.modelData.name || ""
                        textFormat: Text.PlainText
                        color: root.theme.textPrimary
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: (collection.modelData.count || 0) + qsTr(" wallpapers") + (collection.modelData.rotating ? qsTr(" · Playing") : "")
                        color: root.theme.textSecondary
                        font.pixelSize: root.theme.fontSizeSmall
                    }
                }
                TapHandler { onTapped: root.openGroup(collection.modelData.id) }
            }
        }
        Shared.AppEmptyState {
            anchors.centerIn: parent
            width: Math.min(480, parent.width - 40)
            visible: root.groups.length === 0
            theme: root.theme
            text: qsTr("No collections yet. Create one to group wallpapers and rotate them automatically.")
        }
    }
}
