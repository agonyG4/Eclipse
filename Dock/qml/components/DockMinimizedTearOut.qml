import QtQuick

QtObject {
    id: root
    required property QtObject controller
    required property var previewService
    required property var previewSurface
    required property var tooltipSurface
    required property bool geometryAvailable
    required property int outputWidth
    required property int outputHeight
    required property int outputOriginX
    required property int outputOriginY
    required property point scenePosition
    required property point pointerOrigin
    required property var windowToOutputOffset
    required property var animationDuration
    required property var itemForWindow

    // Pulling a minimized tile away from the Dock tears it out: the window
    // grows from the tile to its real size under the pointer, and dropping it
    // restores the window right there, macOS style.
    property bool active: false
    property point grip: Qt.point(0.5, 0.5)
    property rect initialTileRect: Qt.rect(0, 0, 1, 1)
    property size windowSizeAtFullGrowth: Qt.size(1, 1)
    // Keeps a dropped window's tile hidden until the runtime removes it.
    property string restoringWindowId: ""
    // Keeps a tile hidden while its ghost slides back into the slot.
    property string returningWindowId: ""
    readonly property real tearOutThreshold: 30
    readonly property real tearOutGrowDistance: 200
    readonly property real tearOutWindowRadius: 10

    property Timer minimizedRestoreTimeout: Timer {
        interval: 1500
        onTriggered: root.restoringWindowId = ""
    }

    function clearRestoringWindow() {
        restoringWindowId = ""
        minimizedRestoreTimeout.stop()
    }

    // How far the pointer has moved from the press toward the desktop.
    function awayDistance() {
        const dx = scenePosition.x - pointerOrigin.x
        const dy = scenePosition.y - pointerOrigin.y
        if (controller.position === "left")
            return dx
        if (controller.position === "right")
            return -dx
        return -dy
    }

    // Where the pointer grips the window image, as fractions of its size.
    function setGrip(windowTile, sceneX, sceneY) {
        if (!windowTile) {
            grip = Qt.point(0.5, 0.5)
            return
        }
        const paintedWidth = Math.max(1, windowTile.paintedWidth || windowTile.width)
        const paintedHeight = Math.max(1, windowTile.paintedHeight || windowTile.height)
        const local = windowTile.mapFromItem(null, sceneX, sceneY)
        const gripX = (local.x - (windowTile.width - paintedWidth) / 2) / paintedWidth
        const gripY = (local.y - (windowTile.height - paintedHeight) / 2) / paintedHeight
        grip = Qt.point(isFinite(gripX) ? Math.max(0, Math.min(1, gripX)) : 0.5,
                        isFinite(gripY) ? Math.max(0, Math.min(1, gripY)) : 0.5)
    }

    function begin(sourceItem, windowId) {
        const service = previewService
        if (!sourceItem || !service || !previewSurface || !geometryAvailable)
            return false
        const thumbnail = service.imageUrl(windowId)
        const windowTile = sourceItem.windowTile
        if (thumbnail.length === 0 || !windowTile || !windowTile.imageReady)
            return false
        const paintedWidth = Math.max(1, windowTile.paintedWidth)
        const paintedHeight = Math.max(1, windowTile.paintedHeight)
        const left = (windowTile.width - paintedWidth) / 2
        const top = (windowTile.height - paintedHeight) / 2
        const topLeft = windowTile.mapToItem(null, left, top)
        const bottomRight = windowTile.mapToItem(null, left + paintedWidth, top + paintedHeight)
        const offset = windowToOutputOffset()
        initialTileRect = Qt.rect(topLeft.x + offset.x, topLeft.y + offset.y,
                                         Math.max(1, bottomRight.x - topLeft.x),
                                         Math.max(1, bottomRight.y - topLeft.y))
        var windowSize = service.windowSize(windowId)
        if (!windowSize || windowSize.width <= 0 || windowSize.height <= 0) {
            // An older compositor does not report the size: assume a window
            // filling most of the output with the thumbnail's aspect.
            const image = service.imageSize(windowId)
            const aspect = image.width > 0 && image.height > 0 ? image.width / image.height : 1.6
            const fitWidth = Math.min(outputWidth * 0.6, outputHeight * 0.6 * aspect)
            windowSize = Qt.size(fitWidth, fitWidth / aspect)
        }
        windowSizeAtFullGrowth = Qt.size(windowSize.width, windowSize.height)
        returningWindowId = ""
        if (tooltipSurface)
            tooltipSurface.hideTooltip()
        previewSurface.showGhost(windowId, thumbnail,
                                           outputWidth, outputHeight,
                                           outputOriginX, outputOriginY)
        active = true
        return true
    }

    // Pulled back into the Dock: the ghost shrinks into the tile's slot and
    // the tile reappears once it has landed.
    function end(windowId) {
        if (!active)
            return
        active = false
        retract(windowId)
    }

    function retract(windowId) {
        const surface = previewSurface
        if (!surface || !surface.ghostVisible)
            return
        const tileRect = currentMinimizedTileRect(windowId) || initialTileRect
        returningWindowId = windowId
        surface.animateGhost(tileRect.x, tileRect.y, tileRect.width, tileRect.height,
                             ghostRadius(0), 0, animationDuration(200), function() {
            surface.hideGhost()
            if (root.returningWindowId === windowId)
                root.returningWindowId = ""
        })
    }

    // The tile image's rect in output coordinates, at rest in its slot.
    function currentMinimizedTileRect(windowId) {
        const item = itemForWindow(windowId)
        const windowTile = item ? item.windowTile : null
        if (!windowTile || !geometryAvailable)
            return null
        const paintedWidth = Math.max(1, windowTile.paintedWidth)
        const paintedHeight = Math.max(1, windowTile.paintedHeight)
        const left = (windowTile.width - paintedWidth) / 2
        const top = (windowTile.height - paintedHeight) / 2
        const topLeft = windowTile.mapToItem(null, left, top)
        const bottomRight = windowTile.mapToItem(null, left + paintedWidth, top + paintedHeight)
        // Remove the drag lift and offset: the tile is about to settle.
        const restX = -item.visualOffsetX
        const restY = -item.visualOffsetY
        const offset = windowToOutputOffset()
        return Qt.rect(topLeft.x + offset.x + restX, topLeft.y + offset.y + restY,
                       Math.max(1, bottomRight.x - topLeft.x),
                       Math.max(1, bottomRight.y - topLeft.y))
    }

    // The ghost's rect for a growth progress: the grip point stays under the pointer.
    function ghostRect(progress) {
        const tileRect = initialTileRect
        const windowSize = windowSizeAtFullGrowth
        const width = tileRect.width + (windowSize.width - tileRect.width) * progress
        const height = tileRect.height + (windowSize.height - tileRect.height) * progress
        const offset = windowToOutputOffset()
        const pointerX = scenePosition.x + offset.x
        const pointerY = scenePosition.y + offset.y
        return Qt.rect(pointerX - grip.x * width,
                       pointerY - grip.y * height, width, height)
    }

    function ghostRadius(progress) {
        const tileRect = initialTileRect
        const tileRadius = Math.max(3, Math.round(Math.min(tileRect.width, tileRect.height) * 0.08))
        return tileRadius + (tearOutWindowRadius - tileRadius) * progress
    }

    // How far through the growth distance the pointer is, linearly.
    function ghostPull() {
        return Math.max(0, Math.min(1,
            (awayDistance() - tearOutThreshold) / tearOutGrowDistance))
    }

    function ghostProgress() {
        return 1 - Math.pow(1 - ghostPull(), 3)
    }

    function moveGhost() {
        if (!previewSurface)
            return
        const progress = ghostProgress()
        const rect = ghostRect(progress)
        previewSurface.moveGhost(rect.x, rect.y, rect.width, rect.height,
                                           ghostRadius(progress), progress)
    }

    // Grows the ghost to the window's size where it was dropped, then has the
    // compositor restore the window exactly underneath before the ghost fades.
    function drop(windowId, entry) {
        const surface = previewSurface
        // Let go barely out of the Dock: it slides back instead of opening a
        // window right on top of the Dock.
        if (!entry || !surface || ghostPull() < 0.3) {
            retract(windowId)
            return
        }
        const full = ghostRect(1)
        // Keep the title bar reachable on the output.
        const x = Math.max(80 - full.width, Math.min(outputWidth - 80, full.x))
        const y = Math.max(0, Math.min(outputHeight - 48, full.y))
        const taskKey = entry.taskKey
        const originX = outputOriginX
        const originY = outputOriginY
        restoringWindowId = windowId
        minimizedRestoreTimeout.restart()
        surface.animateGhost(x, y, full.width, full.height, tearOutWindowRadius, 1,
                             animationDuration(190), function() {
            const restored = controller.restoreMinimizedWindowAt(
                taskKey, windowId, Math.round(x) + originX, Math.round(y) + originY)
            surface.releaseGhost(restored ? 90 : 0)
            if (!restored)
                root.restoringWindowId = ""
        })
    }

    function cancel(windowId) {
        if (!active)
            return
        retract(windowId)
    }

}
