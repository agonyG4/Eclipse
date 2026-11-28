import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    property var items: []
    property string emptyText: ""
    signal activated(var item)
    signal contextRequested(var item, real x, real y)
    signal propertiesRequested(var item)

    readonly property int columns: Math.max(2, Math.floor((width + 14) / 230))
    readonly property real cellWidth: Math.floor((width - 2) / columns)

    GridView {
        id: grid
        anchors.fill: parent
        clip: true
        model: root.items
        cellWidth: root.cellWidth
        cellHeight: Math.round((root.cellWidth - 14) * 9 / 16) + 52
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        cacheBuffer: 400

        delegate: WallpaperTile {
            required property var modelData
            width: grid.cellWidth - 14
            height: grid.cellHeight - 14
            theme: root.theme
            item: modelData
            onActivated: root.activated(modelData)
            onContextRequested: (x, y) => root.contextRequested(modelData, x, y)
            onPropertiesRequested: root.propertiesRequested(modelData)
        }
    }

    Text {
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 460)
        visible: root.items.length === 0 && root.emptyText !== ""
        text: root.emptyText
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        color: root.theme.textSecondary
        font.pixelSize: root.theme.fontSizeLarge
    }
}
