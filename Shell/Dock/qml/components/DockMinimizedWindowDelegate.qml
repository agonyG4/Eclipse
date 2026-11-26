pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as MotionShared

Item {
    id: minimizedWindowDelegate
    required property var modelData
    required property Item dockPanel
    required property QtObject controller
    objectName: "minimized-window-" + modelData.windowId
    readonly property string hoverKey: "minimized:" + modelData.windowId
    readonly property Item tile: minimizedWindowCard
    readonly property Item windowTile: minimizedWindowTile
    property bool tornOut: false
    readonly property bool hiddenForWindowGhost: tornOut
        || dockPanel.minimizedRestoringWindowId === modelData.windowId
        || dockPanel.minimizedReturningWindowId === modelData.windowId
    // The slot opens first and the tile is only revealed once the Genie
    // has landed in it (see dockPanel.genieLandingMs).
    property real reveal: 1
    property real slotOpen: 1
    // Spring pop on reveal; multiplies into the tile, never replaces magnification.
    property real popScale: 1
    property real badgePopScale: 1
    property real ghostOpacity: hiddenForWindowGhost ? 0 : 1
    Behavior on ghostOpacity {
        NumberAnimation { duration: dockPanel.animationDuration(120); easing: MotionShared.Motion.curve("curves.outCubic") }
    }
    opacity: ghostOpacity * reveal
    onSlotOpenChanged: dockPanel.minimizedSlots.setSlotGrowth(modelData.windowId, slotOpen)
    readonly property real growth: dockPanel.minimizedSlots.slotGrowth[modelData.windowId] === undefined
        ? 1 : dockPanel.minimizedSlots.slotGrowth[modelData.windowId]
    readonly property real slotStart: dockPanel.trailingNow.starts[modelData.windowId] || 0
    NumberAnimation {
        id: slotAnimation
        target: minimizedWindowDelegate
        property: "slotOpen"
        to: 1
        easing: MotionShared.Motion.curve("curves.outCubic")
    }
    SequentialAnimation {
        id: revealAnimation
        PauseAnimation { id: revealPause }
        NumberAnimation {
            id: revealFade
            target: minimizedWindowDelegate
            property: "reveal"
            to: 1
            easing: MotionShared.Motion.curve("curves.outCubic")
        }
    }
    SequentialAnimation {
        id: tilePopAnimation
        PauseAnimation { id: tilePopPause }
        NumberAnimation {
            id: tilePopRise
            target: minimizedWindowDelegate
            property: "popScale"
            to: dockPanel.tilePopOvershootScale
            easing: MotionShared.Motion.curve("curves.outCubic")
        }
        NumberAnimation {
            id: tilePopSettle
            target: minimizedWindowDelegate
            property: "popScale"
            to: 1
            easing: MotionShared.Motion.curve("curves.inOutQuad")
        }
    }
    SequentialAnimation {
        id: badgePopAnimation
        PauseAnimation { id: badgePopPause }
        NumberAnimation {
            id: badgePopRise
            target: minimizedWindowDelegate
            property: "badgePopScale"
            to: dockPanel.tileBadgePopOvershootScale
            easing: MotionShared.Motion.curve("curves.outCubic")
        }
        NumberAnimation {
            id: badgePopSettle
            target: minimizedWindowDelegate
            property: "badgePopScale"
            to: 1
            easing: MotionShared.Motion.curve("curves.inOutQuad")
        }
    }
    // Called once per delegate; a rebuilt delegate resumes where
    // the arrival time says the slot and the reveal should be.
    function beginArrival() {
        const windowId = modelData.windowId
        const arrivedAt = dockPanel.minimizedSlots.noteArrival(windowId)
        if (arrivedAt === 0) {
            slotOpen = 1
            reveal = 1
            dockPanel.minimizedSlots.setSlotGrowth(windowId, 1)
            return
        }
        const elapsed = Math.max(0, Date.now() - arrivedAt)
        const openMs = dockPanel.animationDuration(dockPanel.minimizedSlots.slotOpenBaseMs)
        const fadeMs = dockPanel.animationDuration(dockPanel.tileRevealBaseMs)
        const leadMs = dockPanel.genieDuration(dockPanel.tileHandoffLeadBaseMs)
        // Fully visible at landing - lead; the ramp ends there.
        const revealAtMs = Math.max(0, dockPanel.genieLandingMs - leadMs - fadeMs)
        const riseMs = dockPanel.animationDuration(dockPanel.tilePopRiseBaseMs)
        const settleMs = dockPanel.animationDuration(dockPanel.tilePopSettleBaseMs)
        const badgeDelayMs = dockPanel.animationDuration(dockPanel.tileBadgePopDelayBaseMs)
        slotOpen = dockPanel.minimizedSlots.slotGrowth[windowId] === undefined ? 0 : dockPanel.minimizedSlots.slotGrowth[windowId]
        if (elapsed >= openMs) {
            slotOpen = 1
        } else {
            slotAnimation.duration = openMs - elapsed
            slotAnimation.start()
        }
        if (elapsed >= revealAtMs + fadeMs) {
            reveal = 1
        } else {
            const intoFade = Math.max(0, elapsed - revealAtMs)
            reveal = fadeMs > 0 ? intoFade / fadeMs : 0
            revealPause.duration = Math.max(0, revealAtMs - elapsed)
            revealFade.duration = Math.max(1, fadeMs - intoFade)
            revealAnimation.start()
        }
        const landingMs = dockPanel.genieLandingMs
        if (riseMs + settleMs > 0 && elapsed < landingMs + riseMs + settleMs) {
            popScale = dockPanel.tilePopStartScale
            tilePopPause.duration = Math.max(0, landingMs - elapsed)
            tilePopRise.duration = Math.max(1, riseMs)
            tilePopSettle.duration = Math.max(1, settleMs)
            tilePopAnimation.start()
            badgePopScale = dockPanel.tileBadgePopStartScale
            badgePopPause.duration = Math.max(0, landingMs + badgeDelayMs - elapsed)
            badgePopRise.duration = Math.max(1, riseMs)
            badgePopSettle.duration = Math.max(1, settleMs)
            badgePopAnimation.start()
        }
    }
    property real magnificationScale: 1.0
    property real visualOffsetX: 0
    property real visualOffsetY: 0
    property bool dragging: false
    property real dragScale: 1.0
    readonly property real visualScale: magnificationScale * dragScale
    // A growing slot is narrower than its tile, which stays centred.
    width: dockPanel.vertical ? controller.delegateWidth
                         : growth * controller.delegateWidth
    height: dockPanel.vertical ? growth * controller.delegateHeight
                          : controller.delegateHeight
    x: dockPanel.vertical ? 0 : slotStart
    y: dockPanel.vertical ? slotStart : 0
    z: dragging ? 100 : magnificationScale

    transform: Translate {
        x: minimizedWindowDelegate.visualOffsetX
        y: minimizedWindowDelegate.visualOffsetY
    }
    // A dragged tile follows the pointer rather than animating to it.
    Behavior on visualOffsetX {
        enabled: !minimizedWindowDelegate.dragging
        NumberAnimation { duration: dockPanel.animationDuration(110); easing: MotionShared.Motion.curve("curves.outCubic") }
    }
    Behavior on visualOffsetY {
        enabled: !minimizedWindowDelegate.dragging
        NumberAnimation { duration: dockPanel.animationDuration(110); easing: MotionShared.Motion.curve("curves.outCubic") }
    }
    Behavior on magnificationScale {
        NumberAnimation { duration: dockPanel.animationDuration(110); easing: MotionShared.Motion.curve("curves.outCubic") }
    }
    Behavior on dragScale {
        NumberAnimation { duration: dockPanel.animationDuration(110); easing: MotionShared.Motion.curve("curves.outCubic") }
    }
    onMagnificationScaleChanged: dockPanel.scheduleInputRegionUpdate()
    onDragScaleChanged: dockPanel.scheduleInputRegionUpdate()
    onVisualOffsetXChanged: dockPanel.scheduleInputRegionUpdate()
    onVisualOffsetYChanged: dockPanel.scheduleInputRegionUpdate()

    // Same geometry as an app icon; it is also the published
    // minimize anchor, so the lamp lands exactly in the tile.
    Item {
        id: minimizedWindowCard
        objectName: "minimized-window-card-" + minimizedWindowDelegate.modelData.windowId
        anchors.centerIn: parent
        width: controller.iconSize
        height: controller.iconSize
        scale: minimizedWindowDelegate.visualScale
        transformOrigin: !dockPanel.vertical ? Item.Bottom
                         : controller.position === "left" ? Item.Left : Item.Right

        DockMinimizedWindowTile {
            id: minimizedWindowTile
            objectName: "minimized-window-tile-" + minimizedWindowDelegate.modelData.windowId
            anchors.fill: parent
            source: dockPanel.dockWindowPreviewService
                ? dockPanel.dockWindowPreviewService.minimizedImageUrl(
                      minimizedWindowDelegate.modelData.windowId) : ""
            sourceSize: dockPanel.dockWindowPreviewService
                ? dockPanel.dockWindowPreviewService.imageSize(
                      minimizedWindowDelegate.modelData.windowId) : Qt.size(0, 0)
            iconName: minimizedWindowDelegate.modelData.iconName
            iconPath: minimizedWindowDelegate.modelData.iconPath
            appName: minimizedWindowDelegate.modelData.displayName
            maximumPresentationScale: Math.max(1, controller.magnificationScale)
            presentationScale: minimizedWindowDelegate.magnificationScale
            pressed: minimizedWindowTap.pressed
            badgePopScale: minimizedWindowDelegate.badgePopScale
            transform: Scale {
                xScale: minimizedWindowDelegate.popScale
                yScale: minimizedWindowDelegate.popScale
                origin.x: dockPanel.vertical
                    ? (controller.position === "left" ? 0 : minimizedWindowTile.width)
                    : minimizedWindowTile.width / 2
                origin.y: minimizedWindowTile.height / 2
            }
            // Full size from the start: the Genie lands on this exact
            // rect, so a shrunken placeholder would read as a jump.
            opacity: imageReady ? 1 : 0.9
            Behavior on opacity {
                NumberAnimation { duration: dockPanel.animationDuration(220); easing: MotionShared.Motion.curve("curves.outCubic") }
            }
            Behavior on scale {
                NumberAnimation { duration: dockPanel.animationDuration(260); easing: MotionShared.Motion.curve("curves.outBackOvershoot1_2") }
            }

            Connections {
                target: dockPanel.dockWindowPreviewService
                function onImageChanged(windowId) {
                    if (windowId !== minimizedWindowDelegate.modelData.windowId)
                        return
                    minimizedWindowTile.sourceSize =
                        dockPanel.dockWindowPreviewService.imageSize(windowId)
                    minimizedWindowTile.source =
                        dockPanel.dockWindowPreviewService.minimizedImageUrl(windowId)
                }
                function onGenerationChanged() {
                    minimizedWindowTile.sourceSize =
                        dockPanel.dockWindowPreviewService.imageSize(
                            minimizedWindowDelegate.modelData.windowId)
                    minimizedWindowTile.source =
                        dockPanel.dockWindowPreviewService.minimizedImageUrl(
                            minimizedWindowDelegate.modelData.windowId)
                    dockPanel.dockWindowPreviewService.requestWindowPreview(
                        minimizedWindowDelegate.modelData.windowId, false)
                }
            }
        }

        TapHandler {
            id: minimizedWindowTap
            acceptedButtons: Qt.LeftButton
            gesturePolicy: TapHandler.DragThreshold
            onTapped: controller.activateWindow(
                minimizedWindowDelegate.modelData.taskKey,
                minimizedWindowDelegate.modelData.windowId)
        }

        // Window menu for this exact tile; geometry matches the app
        // icon menu, anchored to the Dock slot.
        TapHandler {
            id: minimizedWindowContextTap
            acceptedButtons: Qt.RightButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: function(eventPoint) {
                if (!dockPanel.contextMenuController || !dockPanel.dockSurfaceGeometry
                        || !dockPanel.isMinimizedPointerTargetAt(
                            eventPoint, minimizedWindowDelegate.hoverKey))
                    return
                const topLeft = minimizedWindowDelegate.mapToItem(dockPanel, 0, 0)
                const outputRect = dockPanel.dockSurfaceGeometry.outputLocalDelegateRect(
                    dockPanel.outputWidth, dockPanel.outputHeight,
                    Math.round(dockPanel.width), Math.round(dockPanel.height),
                    controller.position, controller.layerShellEdgeMargin,
                    Qt.rect(topLeft.x, topLeft.y,
                            minimizedWindowDelegate.width,
                            minimizedWindowDelegate.height))
                dockPanel.contextMenuController.presentDockWindow(
                    minimizedWindowDelegate.modelData.taskKey,
                    minimizedWindowDelegate.modelData.windowId,
                    outputRect.x, outputRect.y,
                    outputRect.width, outputRect.height, dockPanel.outputKey)
            }
        }

        DragHandler {
            // Only one drag at a time: never while an app icon is reordering.
            enabled: dockPanel.draggedDesktopFileName.length === 0
            target: null
            acceptedButtons: Qt.LeftButton
            dragThreshold: 8
            onGrabChanged: function(transition) {
                const windowId = minimizedWindowDelegate.modelData.windowId
                if (transition === PointerDevice.GrabExclusive) {
                    dockPanel.beginMinimizedReorder(windowId,
                        centroid.scenePosition.x, centroid.scenePosition.y)
                } else if (transition === PointerDevice.UngrabExclusive) {
                    dockPanel.finishMinimizedReorder(windowId)
                } else if (transition === PointerDevice.CancelGrabExclusive) {
                    dockPanel.cancelMinimizedReorder(windowId)
                }
            }
            onTranslationChanged: {
                if (active) {
                    dockPanel.updateMinimizedReorder(
                        minimizedWindowDelegate.modelData.windowId,
                        centroid.scenePosition.x, centroid.scenePosition.y)
                }
            }
        }
    }

    Component.onCompleted: {
        beginArrival()
        if (dockPanel.dockWindowPreviewService)
            dockPanel.dockWindowPreviewService.requestWindowPreview(
                modelData.windowId, false)
    }
}
