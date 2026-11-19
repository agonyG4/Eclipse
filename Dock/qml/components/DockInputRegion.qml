import QtQuick

QtObject {
    required property Item panel
    required property QtObject bridge
    required property string position
    required property bool revealed
    required property bool physicalEdgeReveal
    required property rect chromeRect
    required property Item edgeTarget
    required property Repeater apps
    required property Repeater minimizedWindows
    required property Item trash
    required property bool trashActive

    property var interactionRects: []

    function containsPoint(rect, point) {
        return point.x >= rect.x && point.x < rect.x + rect.width
            && point.y >= rect.y && point.y < rect.y + rect.height
    }

    function appRegionAt(index) {
        const item = apps.itemAt(index)
        // Repeater::itemAt is typed as QQuickItem, so the delegate's
        // interactionRegion is read dynamically.
        const region = item ? item["interaction" + "Region"] : null
        return region && isFinite(region.x) && isFinite(region.y)
            && isFinite(region.width) && isFinite(region.height) ? region : null
    }

    function contains(point) {
        if (!point || !isFinite(point.x) || !isFinite(point.y))
            return false
        if (!revealed)
            return physicalEdgeReveal && containsPoint(edgeTarget, point)
        if (containsPoint(chromeRect, point))
            return true
        if (physicalEdgeReveal && containsPoint(revealBridgeRect(), point))
            return true

        for (var i = 0; i < apps.count; ++i) {
            const region = appRegionAt(i)
            if (region && containsPoint(region, point))
                return true
        }
        return false
    }

    // The floating Dock owns the strip between the chrome and screen edge.
    function revealBridgeRect() {
        if (position === "left")
            return Qt.rect(0, chromeRect.y, chromeRect.x, chromeRect.height)
        if (position === "right") {
            const right = chromeRect.x + chromeRect.width
            return Qt.rect(right, chromeRect.y, panel.width - right, chromeRect.height)
        }
        const bottom = chromeRect.y + chromeRect.height
        return Qt.rect(chromeRect.x, bottom, chromeRect.width, panel.height - bottom)
    }

    function windowRect(panelRect) {
        const topLeft = panel.mapToItem(null, panelRect.x, panelRect.y)
        const bottomRight = panel.mapToItem(null, panelRect.x + panelRect.width,
                                           panelRect.y + panelRect.height)
        return Qt.rect(topLeft.x, topLeft.y, bottomRight.x - topLeft.x,
                       bottomRight.y - topLeft.y)
    }

    function tileRect(tile) {
        return windowRect(tile.mapToItem(panel, 0, 0, tile.width, tile.height))
    }

    function publish() {
        if (!bridge)
            return

        interactionRects.length = 0
        if (!revealed) {
            const region = physicalEdgeReveal
                ? windowRect(Qt.rect(edgeTarget.x, edgeTarget.y, edgeTarget.width, edgeTarget.height))
                : Qt.rect()
            bridge.update(region, interactionRects, apps.count)
            return
        }
        for (var i = 0; i < apps.count; ++i) {
            const region = appRegionAt(i)
            if (region)
                interactionRects.push(windowRect(region))
        }
        for (var j = 0; j < minimizedWindows.count; ++j) {
            const item = minimizedWindows.itemAt(j)
            const tile = item ? item["tile"] : null
            if (tile)
                interactionRects.push(tileRect(tile))
        }
        if (trashActive && trash.visible)
            interactionRects.push(tileRect(trash["tile"]))
        if (physicalEdgeReveal)
            interactionRects.push(windowRect(revealBridgeRect()))

        bridge.update(windowRect(chromeRect), interactionRects,
                      apps.count + minimizedWindows.count + (trashActive ? 1 : 0)
                      + (physicalEdgeReveal ? 1 : 0))
    }
}
