import QtQuick
import QtQuick.Controls
import Astrea.Shared as Shared

Item {
    id: root

    property var theme
    property var items: []
    property string emptyText: ""
    property string scope: ""
    property string selectedKey: ""
    property string pendingKey: ""
    property var currentKeys: []
    property string appliedScope: ""
    property bool initialized: false

    StableModel { id: stableItems }

    Timer { id: syncTimer; interval: 0; onTriggered: root.syncItems() }

    function syncItems() {
        const reset = !initialized || appliedScope !== scope
        appliedScope = scope
        initialized = true
        const oldY = Math.max(0, grid.contentY - grid.originY)
        const oldIndex = Math.floor(oldY / grid.cellHeight) * columns
        const anchor = oldIndex < stableItems.count ? stableItems.get(oldIndex).itemKey : ""
        const remainder = oldY % grid.cellHeight
        const structural = stableItems.synchronize(items, item => item.key)
        if (reset) {
            grid.positionViewAtBeginning()
        } else if (structural) {
            grid.forceLayout()
            let index = -1
            for (let i = 0; i < stableItems.count; ++i) {
                if (stableItems.get(i).itemKey === anchor) { index = i; break }
            }
            if (index >= 0) {
                grid.positionViewAtIndex(index, GridView.Beginning)
                grid.contentY = Math.min(grid.contentY + remainder,
                    grid.originY + Math.max(0, grid.contentHeight - grid.height))
            } else {
                grid.contentY = grid.originY + Math.max(0, Math.min(oldY, grid.contentHeight - grid.height))
            }
        }
    }
    onItemsChanged: syncTimer.restart()
    onScopeChanged: syncTimer.restart()
    Component.onCompleted: syncTimer.restart()
    signal activated(var item)
    signal contextRequested(var item, real x, real y)
    signal propertiesRequested(var item)

    readonly property int columns: Math.max(2, Math.floor((width + 14) / 230))
    readonly property real cellWidth: Math.floor((width - 2) / columns)

    GridView {
        id: grid
        anchors.fill: parent
        clip: true
        model: stableItems
        cellWidth: root.cellWidth
        cellHeight: Math.round((root.cellWidth - 14) * 9 / 16) + 52
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        // Keep at most one extra row on either side of the viewport.
        cacheBuffer: cellHeight
        reuseItems: false

        delegate: WallpaperTile {
            required property string payload
            readonly property var dataItem: JSON.parse(payload)
            width: grid.cellWidth - 14
            height: grid.cellHeight - 14
            theme: root.theme
            item: dataItem
            selected: root.selectedKey === dataItem.key
            applying: root.pendingKey === dataItem.key && root.currentKeys.indexOf(dataItem.key) < 0
            current: root.currentKeys.indexOf(dataItem.key) >= 0
            onActivated: root.activated(dataItem)
            onContextRequested: (x, y) => root.contextRequested(dataItem, x, y)
            onPropertiesRequested: root.propertiesRequested(dataItem)
        }
    }

    Shared.AppEmptyState {
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 480)
        theme: root.theme
        visible: root.items.length === 0 && root.emptyText !== ""
        text: root.emptyText
    }
}
