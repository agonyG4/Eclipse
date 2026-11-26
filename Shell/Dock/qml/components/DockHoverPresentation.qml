import QtQuick
import Astrea.Shared as Shared

QtObject {
    id: root
    required property QtObject controller
    required property var tooltipSurface
    required property var previewSurface
    required property var previewService
    required property var isTooltipEligible
    required property bool pointerInside
    required property string targetKey
    required property var minimizedPreviewEntries
    required property Repeater apps
    required property Repeater minimizedWindows
    required property Item trash
    required property bool trashActive
    required property string trashLabel
    required property Item panel
    required property bool geometryAvailable
    required property var outputRegionFor
    required property int outputWidth
    required property int outputHeight
    required property int outputOriginX
    required property int outputOriginY

    property bool previewHovered: false
    property alias previewTaskKey: appHover.previewTaskKey

    property Shared.ShellAppHover appHover: Shared.ShellAppHover {
        id: appHover
        tooltipSurface: root.tooltipSurface
        previewSurface: root.previewSurface
        previewsEnabled: root.controller.windowPreviewsEnabled
        minimumEntries: 2
        edge: root.controller.position
        outputGeometry: Qt.rect(root.outputOriginX, root.outputOriginY,
                                root.outputWidth, root.outputHeight)
        windowEntries: function(taskKey) { return root.controller.windowPreviewEntries(taskKey) }
    }

    property DockTooltipTimer tooltipDelay: DockTooltipTimer {
        eligible: root.isTooltipEligible()
        taskKey: root.targetKey
        tooltipSurface: root.tooltipSurface
        onPresentationRequested: root.present()
    }

    property Timer previewDismissDelay: Timer {
        objectName: "dockPreviewDismissDelay"
        interval: 180
        repeat: false
        onTriggered: {
            if (root.pointerInside || root.previewHovered)
                return
            appHover.hidePreview()
            root.controller.setPointerInside(false)
        }
    }

    function schedule() {
        tooltipDelay.cancel()
        if (previewSurface && previewSurface.previewVisible) {
            if (isTooltipEligible())
                tooltipDelay.start()
            else if (!previewHovered)
                previewDismissDelay.start()
            return
        }
        if (isTooltipEligible())
            tooltipDelay.start()
    }

    function refresh() {
        tooltipDelay.refresh()
    }

    function scheduleDismissal() {
        previewDismissDelay.start()
    }

    function cancelDismissal() {
        previewDismissDelay.stop()
    }

    function hidePreview() {
        appHover.hidePreview()
    }

    function present() {
        if (!isTooltipEligible() || !tooltipSurface || !geometryAvailable) {
            if (tooltipSurface)
                tooltipSurface.hideTooltip()
            if (previewSurface && !previewHovered)
                previewSurface.hidePreview()
            return
        }

        var targetItem = null
        for (var i = 0; i < apps.count; ++i) {
            const item = apps.itemAt(i)
            if (item && item.taskKey === targetKey) {
                targetItem = item
                break
            }
        }
        if (!targetItem && targetKey.startsWith("minimized:")) {
            presentMinimizedWindowTooltip()
            return
        }
        if (!targetItem && targetKey === trash.hoverKey) {
            presentTrashTooltip()
            return
        }
        if (!targetItem) {
            tooltipSurface.hideTooltip()
            return
        }

        const region = targetItem.interactionRegion
        if (!region || !isFinite(region.x) || !isFinite(region.y)
            || !isFinite(region.width) || !isFinite(region.height)
            || region.width <= 0 || region.height <= 0) {
            tooltipSurface.hideTooltip()
            return
        }

        appHover.present(targetItem.taskKey, targetItem.displayName, outputRegionFor(region))
        if (appHover.previewTaskKey !== "")
            previewDismissDelay.stop()
    }

    function presentTrashTooltip() {
        if (previewSurface && !previewHovered)
            previewSurface.hidePreview()
        previewTaskKey = ""
        if (!trashActive || !trash.visible) {
            tooltipSurface.hideTooltip()
            return
        }
        const tileRect = trash.tile.mapToItem(panel, 0, 0,
            trash.tile.width, trash.tile.height)
        const outputRegion = outputRegionFor(tileRect)
        tooltipSurface.showTooltip(trashLabel, outputRegion, controller.position)
    }

    function presentMinimizedWindowTooltip() {
        if (previewSurface && !previewHovered)
            previewSurface.hidePreview()
        previewTaskKey = ""
        for (var index = 0; index < minimizedWindows.count; ++index) {
            const item = minimizedWindows.itemAt(index)
            if (!item || item.hoverKey !== targetKey)
                continue
            const tileRect = item.tile.mapToItem(panel, 0, 0, item.tile.width, item.tile.height)
            const outputRegion = outputRegionFor(tileRect)
            tooltipSurface.showTooltip(item.modelData.title || item.modelData.displayName,
                                           outputRegion, controller.position)
            return
        }
        tooltipSurface.hideTooltip()
    }

    function reconcileCache() {
        if (!previewService)
            return
        previewService.reconcileLiveWindowIds(appHover.liveWindowIds(apps))
        var minimizedIds = []
        const previewEntries = minimizedPreviewEntries || []
        for (var minIndex = 0; minIndex < previewEntries.length; ++minIndex)
            minimizedIds.push(previewEntries[minIndex].windowId)
        previewService.setMinimizedWindowIds(minimizedIds)
        if (previewSurface && previewSurface.previewVisible && !appHover.refreshPreview())
            appHover.hidePreview()
    }
}
