import QtQuick
import "DockPanelLayout.js" as DockLayout

QtObject {
    required property Item panel
    required property QtObject controller
    required property Repeater apps

    // The tile rect a window will occupy once its slot has fully opened, in
    // global output coordinates. The Dock surface already has its final size
    // when the window starts minimizing, so the Genie targets the final slot,
    // not the half-open one on screen at that moment.
    function thumbnailAnchorRectForSlot(slotIndex, thumbnailCount) {
        const trailing = DockLayout.finalTrailing(
            thumbnailCount, panel.trashActive ? 1 : 0, panel.cellExtent,
            controller.itemSpacing, panel.groupGap)
        const trailingExtent = Math.ceil(trailing.gap + trailing.extent)
        const primaryExtent = panel.appPrimaryExtent + trailingExtent
            + controller.panelPadding * 2
        const restingWidth = panel.vertical ? panel.restingCross : primaryExtent
        const restingHeight = panel.vertical ? primaryExtent : panel.restingCross
        const maximumMagnificationExtra = panel.maximumMagnificationExtraPrimary
        const surfaceWidth = panel.vertical
            ? Math.max(restingWidth + panel.surfaceCrossInset,
                       Math.ceil(restingWidth + panel.surfaceHeadroom + panel.surfaceCrossInset))
            : Math.max(restingWidth, Math.ceil(restingWidth + maximumMagnificationExtra))
        const surfaceHeight = panel.vertical
            ? Math.max(restingHeight, Math.ceil(restingHeight + maximumMagnificationExtra))
            : Math.max(restingHeight + panel.surfaceCrossInset,
                       Math.ceil(restingHeight + panel.surfaceHeadroom + panel.surfaceCrossInset))

        const chromeX = panel.vertical
            ? (controller.position === "left" ? panel.surfaceCrossInset
                : surfaceWidth - restingWidth - panel.surfaceCrossInset)
            : (surfaceWidth - restingWidth) / 2
        const chromeY = panel.vertical
            ? (surfaceHeight - restingHeight) / 2
            : surfaceHeight - restingHeight - panel.surfaceCrossInset
        const appRowX = panel.vertical
            ? (restingWidth - controller.delegateWidth) / 2
            : (restingWidth - panel.appPrimaryExtent - trailingExtent) / 2
        const appRowY = panel.vertical
            ? (restingHeight - panel.appPrimaryExtent - trailingExtent) / 2
            : restingHeight - controller.delegateHeight - controller.chromeBottomMargin
        const gridX = panel.vertical
            ? (restingWidth - controller.delegateWidth) / 2
            : appRowX + panel.appPrimaryExtent + trailing.gap
        const gridY = panel.vertical
            ? appRowY + panel.appPrimaryExtent + trailing.gap : appRowY
        const slotStart = trailing.starts[String(slotIndex)] || 0
        const delegateX = panel.vertical ? gridX : gridX + slotStart
        const delegateY = panel.vertical ? gridY + slotStart : gridY
        const thumbnailWidth = controller.iconSize
        const thumbnailHeight = controller.iconSize
        const thumbnailRect = Qt.rect(
            chromeX + delegateX + (controller.delegateWidth - thumbnailWidth) / 2,
            chromeY + delegateY + (controller.delegateHeight - thumbnailHeight) / 2,
            thumbnailWidth, thumbnailHeight)
        const outputLocal = panel.dockSurfaceGeometry.outputLocalDelegateRect(
            panel.outputWidth, panel.outputHeight, surfaceWidth, surfaceHeight,
            controller.position, controller.layerShellEdgeMargin, thumbnailRect)
        return Qt.rect(outputLocal.x + panel.outputOriginX,
                       outputLocal.y + panel.outputOriginY,
                       outputLocal.width, outputLocal.height)
    }

    function publishMinimizeAnchors() {
        if (!panel.dockSurfaceGeometry || panel.outputKey === "")
            return
        for (var index = 0; index < apps.count; ++index) {
            const item = apps.itemAt(index)
            if (!item)
                continue
            const iconRect = panel.dockSurfaceGeometry.restingIconRectInGlobal(
                panel.outputWidth, panel.outputHeight, panel.surfaceWidth, panel.surfaceHeight,
                panel.outputOriginX, panel.outputOriginY, controller.position,
                controller.layerShellEdgeMargin, panel.surfaceCrossInset, controller.iconSize,
                controller.delegateWidth, controller.delegateHeight,
                controller.itemSpacing, controller.panelPadding, index, apps.count)
            // The icon rect assumes the app row alone is centred; the pinned
            // divider gap and the trailing group move it along the primary axis.
            const separatorGap = panel.unpinnedSeparatorIndex >= 0
                ? panel.groupGap - controller.itemSpacing : 0
            const gapBefore = panel.unpinnedSeparatorIndex >= 0
                && index >= panel.unpinnedSeparatorIndex ? separatorGap : 0
            const shift = gapBefore - (separatorGap + panel.trailingPrimaryExtent) / 2
            const rect = Qt.rect(iconRect.x + (panel.vertical ? 0 : shift),
                iconRect.y + (panel.vertical ? shift : 0),
                iconRect.width, iconRect.height)
            controller.setMinimizeAnchor(item.taskKey, rect)

            // Minimizing into the application icon: no tile, the icon is the target.
            if (!panel.tilesEnabled)
                continue
            const windows = controller.windowPreviewEntries(item.taskKey)
            for (var windowIndex = 0; windowIndex < windows.length; ++windowIndex) {
                const windowEntry = windows[windowIndex]
                var slotIndex = panel.minimizedCount
                for (var minimizedIndex = 0; minimizedIndex < panel.minimizedCount;
                     ++minimizedIndex) {
                    if (panel.minimizedEntries[minimizedIndex].windowId === windowEntry.windowId) {
                        slotIndex = minimizedIndex
                        break
                    }
                }
                const thumbnailCount = windowEntry.minimized
                    ? panel.minimizedCount : panel.minimizedCount + 1
                controller.setWindowMinimizeAnchor(
                    item.taskKey, windowEntry.windowId,
                    thumbnailAnchorRectForSlot(slotIndex, thumbnailCount))
            }
        }
    }
}
