pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Astrea.Effects
import Astrea.Shared as Shared

Item {
    id: root

    Shared.ShellMaterialTheme {
        typographySurface: "dock"
        id: shellMaterial
    }
    readonly property real dockRadius: shellMaterial.tokens.value("dockRadius", DockController.cornerRadius)
    readonly property bool lightMaterial: shellMaterial.isLight
    // The macOS divider is a clearly visible hairline, unlike the faint
    // shell separator.
    readonly property color dividerColor: lightMaterial ? Qt.rgba(0, 0, 0, 0.2)
                                                        : Qt.rgba(1, 1, 1, 0.3)
    // The frosted plate gets its own blur surface when the shell material blurs.
    readonly property bool frostedGlassAvailable: frostedGlassLoader.status === Loader.Ready
    readonly property bool frostedIconPresented: frostedGlassAvailable
        && !!frostedGlassLoader.item && frostedGlassLoader.item.iconPresented
    property Item frostedPressDelegate: null
    // An app dragged in from Spotlight, whose surface holds the pointer: the
    // slot it would land in opens up, or -1 away from the Dock.
    property int externalDropIndex: -1
    function setFrostedPress(delegateItem, active) {
        if (active)
            root.frostedPressDelegate = delegateItem
        else if (root.frostedPressDelegate === delegateItem)
            root.frostedPressDelegate = null
    }

    readonly property bool vertical: DockController.vertical
    readonly property bool growsPositiveCross: DockController.position === "left"
    // Minimized windows get their own tile unless they minimize into the app icon.
    readonly property bool tilesEnabled: DockController.usesMinimizedTiles
    readonly property var minimizedEntries: tilesEnabled
        ? DockController.minimizedWindowEntries : []
    readonly property int minimizedCount: minimizedEntries ? minimizedEntries.length : 0
    // Minimized windows still captured for the window preview popover, whether
    // or not they have a tile of their own.
    readonly property var minimizedPreviewEntries: DockController.minimizedThumbnailsEnabled
        ? DockController.minimizedWindowEntries : []
    readonly property bool trashActive: DockController.showTrash
    readonly property string trashLabel: root.translated("shell.dock.trash.label", "Trash")

    // Dock layout along its primary axis, left to right for a bottom Dock:
    //   pinned apps | unpinned running apps | divider | minimized tiles, Trash
    // The two groups are separated by groupGap with a hairline divider centred
    // in it. The pinned/unpinned divider only exists while both groups do.
    // macOS: across a divider the art of two icons sits ~0.42 tile further
    // apart than between neighbours.
    readonly property real groupGap: Math.round(cellExtent * 0.42)
    readonly property int pinnedRowCount: DockController.appModel.pinnedRowCount
    readonly property int unpinnedSeparatorIndex: DockController.separateUnpinnedApps
        && pinnedRowCount > 0 && pinnedRowCount < appRepeater.count ? pinnedRowCount : -1
    readonly property real cellExtent: vertical ? DockController.delegateHeight
                                                 : DockController.delegateWidth

    // Minimize slot timing. Typhon plays the minimize "lamp" (Genie) over
    // 400 ms at animation speed 1.0 and divides that by its own minimize
    // (or restore) speed, which the Dock reads from Typhon's configuration;
    // the Dock's animationSpeed never times the Genie handoff.
    // The slot for a newly minimized window opens while the Genie is in
    // flight, but the tile stays invisible until the Genie has landed in it
    // and then fades in quickly.
    readonly property int genieDurationMs: 400
    readonly property bool genieAnimated: DockController.animationsEnabled
        && DockController.genieAnimationsEnabled
    readonly property int genieLandingMs: genieAnimated
        ? Math.round(genieDurationMs / DockController.genieMinimizeSpeed) : 0
    readonly property int genieRestoreMs: genieAnimated
        ? Math.round(genieDurationMs / DockController.genieRestoreSpeed) : 0
    // Genie-relative intervals scale with the Genie, not with the Dock.
    function genieDuration(base) {
        return genieAnimated ? Math.round(base / DockController.genieMinimizeSpeed) : 0
    }
    readonly property int slotOpenBaseMs: 220
    readonly property int slotCloseBaseMs: 200
    readonly property real slotRestoreHoldShare: 0.45
    // The tile stays hidden while the Genie is in flight and appears at once,
    // at full size, shortly before the Genie lands on exactly the same rect
    // with the same image and rounded corners (Typhon draws it opaque through
    // its last frame). Showing it much earlier would put the final tile and
    // the still-running Genie on screen together. The lead covers the Dock
    // learning about the minimize after the Genie started (measured ~15 ms
    // late at 165 Hz) and falls inside the Genie's eased-out tail, where it
    // already rests on the tile, so the handoff never shows an empty slot.
    readonly property int tileRevealBaseMs: 0
    readonly property int tileHandoffLeadBaseMs: 48
    // After the landing the tile gives one soft bounce, starting from the
    // size the Genie left it at: 1.0 -> overshoot -> 1.0.
    readonly property real tilePopStartScale: 1.0
    readonly property real tilePopOvershootScale: 1.06
    readonly property int tilePopRiseBaseMs: 150
    readonly property int tilePopSettleBaseMs: 190
    readonly property int tileBadgePopDelayBaseMs: 60
    readonly property real tileBadgePopStartScale: 0.8
    readonly property real tileBadgePopOvershootScale: 1.15
    // The app icon absorbing a window minimized into it (minimize to app).
    readonly property real iconAbsorbStartScale: 0.92
    readonly property real iconAbsorbOvershootScale: 1.04
    readonly property int iconAbsorbRiseBaseMs: 130
    readonly property int iconAbsorbSettleBaseMs: 190

    // Slot growth of every minimized tile, 0 (collapsed) to 1 (open), and the
    // order the slots occupy. A window that leaves keeps a collapsing slot.
    property var slotGrowth: ({})
    property var slotOrder: []
    property var collapsingIds: []
    property var arrivalStarts: ({})
    property bool arrivalsArmed: false
    property bool appsPopulated: false
    property real trashProgress: trashActive ? 1 : 0
    Behavior on trashProgress {
        NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
    }

    // Lays the trailing group (tiles in slotOrder, then the Trash) out for the
    // given growths. Each cell sits behind the spacing it owns, which grows
    // with it, so a half-open slot costs half a slot. Returns the cell starts,
    // the group's extent and how many slots it holds in total.
    function layoutTrailing(order, growth, trash) {
        const cell = root.cellExtent
        const spacing = DockController.itemSpacing
        var starts = ({})
        var before = 0
        var cursor = 0
        for (var index = 0; index < order.length; ++index) {
            const id = order[index]
            const open = growth[id] === undefined ? 1 : growth[id]
            const start = cursor + spacing * open * Math.min(1, before)
            starts[id] = start
            cursor = start + open * cell
            before += open
        }
        const trashStart = cursor + spacing * trash * Math.min(1, before)
        starts["trash"] = trashStart
        cursor = trashStart + trash * cell
        before += trash
        return { starts: starts, extent: cursor, slots: before }
    }

    function finalTrailing(tileCount) {
        var order = []
        for (var index = 0; index < tileCount; ++index)
            order.push(String(index))
        const layout = root.layoutTrailing(order, ({}), root.trashActive ? 1 : 0)
        layout.gap = root.groupGap * Math.min(1, layout.slots)
        return layout
    }

    readonly property var trailingNow: layoutTrailing(slotOrder, slotGrowth, trashProgress)
    readonly property real trailingGapNow: groupGap * Math.min(1, trailingNow.slots)
    readonly property real trailingPrimaryNow: trailingGapNow + trailingNow.extent
    readonly property var trailingFinal: finalTrailing(minimizedCount)
    readonly property int trailingPrimaryExtent: Math.ceil(trailingFinal.gap + trailingFinal.extent)

    function translated(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    readonly property int appPrimaryExtent: Math.ceil(vertical ? appRow.implicitHeight
                                                               : appRow.implicitWidth)
    readonly property int restingPrimary: appPrimaryExtent + trailingPrimaryExtent
        + DockController.panelPadding * 2
    readonly property int restingCross: DockController.restingCrossThickness
    readonly property int restingWidth: vertical ? restingCross : restingPrimary
    readonly property int restingHeight: vertical ? restingPrimary : restingCross
    readonly property int contentWidth: restingWidth
    readonly property int contentHeight: restingHeight
    readonly property int surfaceCrossInset: DockController.chromeEdgeInset
    readonly property int slotPitch: (vertical ? DockController.delegateHeight
                                                : DockController.delegateWidth)
        + DockController.itemSpacing
    readonly property string configuredHoverEffect: DockController.hoverEffect
    readonly property real iconRestingTop: DockController.iconRestingTop
    readonly property real liftScale: 1.1
    readonly property real liftOffsetY: 5
    readonly property real reorderScale: 1.06
    readonly property real reorderOffsetY: 8
    readonly property real liftHeadroom: Math.max(0,
        DockController.iconSize * (liftScale - 1) + liftOffsetY - iconRestingTop)
    readonly property real dragHeadroom: Math.max(0,
        DockController.iconSize * (reorderScale - 1) + reorderOffsetY - iconRestingTop)
    readonly property real maxMagnificationHeadroom: Math.max(0,
        DockController.iconSize * (Math.max(1, DockController.magnificationScale) - 1))
    // Launch bounce height matches DockAppDelegate.bounceHeight.
    readonly property real bounceHeadroom: Math.max(0,
        Math.round(DockController.iconSize * 0.42) - iconRestingTop)
    readonly property real surfaceHeadroom: Math.max(maxMagnificationHeadroom,
        liftHeadroom, dragHeadroom, bounceHeadroom)
    readonly property int maximumMagnifiedDelegateCount: Math.min(appRepeater.count + minimizedCount
        + (trashActive ? 1 : 0),
        2 * Math.ceil(Math.max(1, DockController.magnificationRadius)) + 1)
    readonly property real maximumMagnificationExtraWidth:
        maximumMagnifiedDelegateCount * DockController.iconSize
        * (Math.max(1, DockController.magnificationScale) - 1)
    readonly property real maximumMagnificationExtraPrimary: Math.max(maximumMagnificationExtraWidth,
                                                                      slotPitch)
    readonly property int surfaceWidth: vertical
        ? Math.max(restingWidth + surfaceCrossInset,
                   Math.ceil(restingWidth + surfaceHeadroom + surfaceCrossInset))
        : Math.max(restingWidth + 2 * shadowReach,
                   Math.ceil(restingWidth + maximumMagnificationExtraPrimary))
    readonly property int surfaceHeight: vertical
        ? Math.max(restingHeight + 2 * shadowReach,
                   Math.ceil(restingHeight + maximumMagnificationExtraPrimary))
        : Math.max(restingHeight + surfaceCrossInset,
                   Math.ceil(restingHeight + surfaceHeadroom + surfaceCrossInset))
    // Kept as a read-only compatibility property. The envelope reserves this
    // headroom structurally instead of resizing as the pointer moves.
    readonly property real visualHeadroom: surfaceHeadroom
    readonly property real animationSpeed: Math.max(0.25, DockController.animationSpeed)
    // pointerX remains the relative pointer coordinate for the current primary
    // axis. For Bottom this is the historical centered X coordinate.
    property real pointerX: 0
    property bool pointerInside: false
    property bool previewHovered: false
    property string previewTaskKey: ""
    property string pointerTargetTaskKey: ""
    property int tooltipLifecycleEpoch: 0
    property int tooltipRefreshQueuedEpoch: -1
    property string tooltipRefreshQueuedTaskKey: ""
    readonly property string pointerTargetDesktopFileName:
        pointerTargetTaskKey.startsWith("desktop:")
            ? pointerTargetTaskKey.substring("desktop:".length) : pointerTargetTaskKey
    property var contextMenuController: null
    property var dockSurfaceGeometry: null
    property var dockTooltipSurface: null
    property var dockWindowPreviewSurface: null
    property var dockWindowPreviewService: null
    property var inputRegionBridge: null
    property string outputKey: ""
    property int outputWidth: 1
    property int outputHeight: 1
    property int outputOriginX: 0
    property int outputOriginY: 0
    property string draggedDesktopFileName: ""
    property int draggedSourceIndex: -1
    property int dragTargetIndex: -1
    // False for apps without a .desktop identity: they can never be pinned.
    property bool draggedPinnable: true
    // Minimized tile reorder. Only the primary-axis component of the pointer
    // reorders; the panel-space pointer is kept for the cross-axis drag that
    // will place a window back on the desktop.
    property string minimizedDragWindowId: ""
    property int minimizedDragSourceIndex: -1
    property int minimizedDragTargetIndex: -1
    property real minimizedDragPointerOriginPrimary: 0
    property real minimizedDragOriginCenterRelativeX: 0
    property real minimizedDragCenterRelativeX: 0
    property point minimizedDragPanelPosition: Qt.point(0, 0)
    property point minimizedDragScenePosition: Qt.point(0, 0)
    property point minimizedDragPointerOriginScene: Qt.point(0, 0)
    // Pulling a minimized tile away from the Dock tears it out: the window
    // grows from the tile to its real size under the pointer, and dropping it
    // restores the window right there, macOS style.
    property bool minimizedTearOut: false
    property point minimizedGhostGrip: Qt.point(0.5, 0.5)
    property rect minimizedGhostTileRect: Qt.rect(0, 0, 1, 1)
    property size minimizedGhostWindowSize: Qt.size(1, 1)
    // Keeps a dropped window's tile hidden until the runtime removes it.
    property string minimizedRestoringWindowId: ""
    // Keeps a tile hidden while its ghost slides back into the slot.
    property string minimizedReturningWindowId: ""
    readonly property real tearOutThreshold: 30
    readonly property real tearOutGrowDistance: 200
    readonly property real tearOutWindowRadius: 10
    // Both values are relative to the panel center on the primary axis. This
    // keeps the drag coordinate invariant while the visual chrome changes.
    property real dragOriginCenterRelativeX: 0
    property real dragCenterRelativeX: 0
    property var magnificationScales: []
    property var extraWidths: []
    property var prefixExtraWidths: []
    property real magnificationExtraPrimary: 0
    property var inputInteractionRects: []

    signal reorderRequested(string desktopFileName, int targetPinIndex)
    signal pinRequested(string desktopFileName, int targetPinIndex)
    signal unpinRequested(string desktopFileName)

    function isTooltipEligible() {
        return pointerInside && pointerTargetTaskKey.length > 0
            && DockController.visible && DockController.revealed
            && !isReordering()
            && (!contextMenuController || !contextMenuController.hasActivePresentation)
    }

    width: surfaceWidth
    height: surfaceHeight

    onPointerInsideChanged: root.scheduleTooltip()
    onPointerTargetTaskKeyChanged: root.scheduleTooltip()
    onDraggedDesktopFileNameChanged: root.scheduleTooltip()
    onMinimizedDragWindowIdChanged: root.scheduleTooltip()

    Timer {
        id: tooltipDelay
        objectName: "dockTooltipDelay"
        interval: 420
        repeat: false
        onTriggered: root.presentTooltipForCurrentTarget()
    }

    Timer {
        id: previewDismissDelay
        objectName: "dockPreviewDismissDelay"
        interval: 180
        repeat: false
        onTriggered: {
            if (root.pointerInside || root.previewHovered)
                return
            if (root.dockWindowPreviewSurface)
                root.dockWindowPreviewSurface.hidePreview()
            root.previewTaskKey = ""
            DockController.setPointerInside(false)
        }
    }

    function animationDuration(base) {
        if (!DockController.animationsEnabled)
            return 0
        const themedDuration = shellMaterial.tokens.value("animationFast", undefined)
        if (themedDuration !== undefined)
            return Math.max(0, Math.round(base * themedDuration / 150 / root.animationSpeed))
        return Math.max(1, Math.round(base / root.animationSpeed))
    }

    function crossOffset(value) {
        if (!vertical)
            return -value
        return growsPositiveCross ? value : -value
    }

    function primaryExtent() {
        return vertical ? height : width
    }

    // Auto-hide slides the Dock out past the screen edge and back, like
    // macOS, instead of popping it in and out. revealProgress is 1 at rest.
    property real revealProgress: DockController.revealed ? 1 : 0
    Behavior on revealProgress {
        NumberAnimation {
            id: revealAnimation
            duration: root.animationDuration(DockController.revealed ? 260 : 200)
            easing.type: DockController.revealed ? Easing.OutCubic : Easing.InCubic
        }
    }
    onRevealProgressChanged: {
        if (revealProgress === 0 || revealProgress === 1)
            root.scheduleInputRegionUpdate()
    }
    // Far enough to carry the chrome and its shadow fully past the edge.
    readonly property real revealTravel: (vertical ? dockChrome.width : dockChrome.height)
        + surfaceCrossInset + 16
    readonly property real revealOffset: (1 - revealProgress) * revealTravel
    // The chrome's resting position; input and hit testing always use it.
    readonly property real chromeRestX: vertical
        ? (DockController.position === "left" ? surfaceCrossInset
                                              : width - dockChrome.width - surfaceCrossInset)
        : (width - dockChrome.width) / 2
    readonly property real chromeRestY: vertical
        ? (height - dockChrome.height) / 2
        : height - dockChrome.height - surfaceCrossInset

    // macOS casts a soft shadow around the Dock, only outside the plate
    // (measured on a Sequoia capture: ~17 % black at the edge, ~4 % 0.4 tile
    // out, gone by ~1 tile). The glass stays untouched: the shadow is masked
    // away inside the chrome's rounded rect.
    readonly property real shadowReach: Math.round(appRow.slotExtent * 0.8)
    Item {
        id: dockShadow
        objectName: "dockShadow"
        x: dockChrome.x - root.shadowReach
        y: dockChrome.y - root.shadowReach
        width: dockChrome.width + 2 * root.shadowReach
        height: dockChrome.height + 2 * root.shadowReach
        visible: dockChrome.visible
        layer.enabled: visible
        layer.effect: MultiEffect {
            maskEnabled: true
            maskInverted: true
            maskSource: dockShadowMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        RectangularShadow {
            x: root.shadowReach
            y: root.shadowReach
            width: dockChrome.width
            height: dockChrome.height
            radius: dockChrome.radius
            blur: root.shadowReach * 0.8
            color: Qt.rgba(0, 0, 0, root.lightMaterial ? 0.3 : 0.38)
        }
    }
    Item {
        id: dockShadowMask
        width: dockShadow.width
        height: dockShadow.height
        visible: false
        layer.enabled: dockShadow.visible
        Rectangle {
            x: root.shadowReach
            y: root.shadowReach
            width: dockChrome.width
            height: dockChrome.height
            radius: dockChrome.radius
            antialiasing: true
            color: "black"
        }
    }

    Rectangle {
        id: dockChrome
        objectName: "dockChrome"
        x: root.vertical
           ? root.chromeRestX + (DockController.position === "left" ? -root.revealOffset
                                                                     : root.revealOffset)
           : root.chromeRestX
        y: root.vertical ? root.chromeRestY : root.chromeRestY + root.revealOffset
        // The primary extent is the apps' (animated) base plus the trailing group
        // as it is right now, so a slot opening or closing widens the Dock
        // exactly as fast as it moves its neighbours.
        width: root.vertical ? root.restingWidth : primaryBase + root.trailingPrimaryNow
        height: root.vertical ? primaryBase + root.trailingPrimaryNow : root.restingHeight
        radius: root.dockRadius
        color: shellMaterial.background
        border.color: shellMaterial.border
        border.width: 1
        visible: root.revealProgress > 0

        // Magnification tracks the pointer tightly; config and app-count
        // changes glide at the same pace as the icons resizing inside.
        readonly property int resizeDuration: root.animationDuration(root.pointerInside ? 90 : 220)
        property real primaryBase: root.appPrimaryExtent + DockController.panelPadding * 2
            + root.magnificationExtraPrimary
        Behavior on primaryBase {
            NumberAnimation { duration: dockChrome.resizeDuration; easing.type: Easing.OutCubic }
        }
        Behavior on width {
            enabled: root.vertical
            NumberAnimation { duration: dockChrome.resizeDuration; easing.type: Easing.OutCubic }
        }
        Behavior on height {
            enabled: !root.vertical
            NumberAnimation { duration: dockChrome.resizeDuration; easing.type: Easing.OutCubic }
        }
        Behavior on radius {
            NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
        }
        onWidthChanged: root.scheduleInputRegionUpdate()
        onHeightChanged: root.scheduleInputRegionUpdate()
        // A slide moves x/y every frame; the region settles once it ends.
        onXChanged: if (!revealAnimation.running) root.scheduleInputRegionUpdate()
        onYChanged: if (!revealAnimation.running) root.scheduleInputRegionUpdate()

        Item {
            id: appRow
            // Slot sizes and spacing glide when the configuration changes, in
            // step with the delegates' own animations.
            property real slotWidthAnimated: DockController.delegateWidth
            property real slotHeightAnimated: DockController.delegateHeight
            property real spacing: DockController.itemSpacing
            property real separatorGap: root.unpinnedSeparatorIndex >= 0
                ? root.groupGap - DockController.itemSpacing : 0
            Behavior on slotWidthAnimated {
                NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
            }
            Behavior on slotHeightAnimated {
                NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
            }
            Behavior on spacing {
                NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
            }
            Behavior on separatorGap {
                NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
            }
            readonly property real slotExtent: root.vertical ? slotHeightAnimated : slotWidthAnimated
            readonly property real crossExtent: root.vertical ? slotWidthAnimated : slotHeightAnimated
            readonly property real primaryTotal: appRepeater.count > 0
                ? appRepeater.count * slotExtent + (appRepeater.count - 1) * spacing
                  + (root.unpinnedSeparatorIndex >= 0 ? separatorGap : 0)
                : 0
            // Resting start of an app slot along the primary axis.
            function positionFor(index) {
                return index * (slotExtent + spacing)
                    + (root.unpinnedSeparatorIndex >= 0 && index >= root.unpinnedSeparatorIndex
                       ? separatorGap : 0)
            }
            implicitWidth: root.vertical ? crossExtent : primaryTotal
            implicitHeight: root.vertical ? primaryTotal : crossExtent
            x: root.vertical ? (dockChrome.width - implicitWidth) / 2
                             : (dockChrome.width - implicitWidth - root.trailingPrimaryNow) / 2
            y: root.vertical ? (dockChrome.height - implicitHeight
                                - root.trailingPrimaryNow) / 2
                             : dockChrome.height - implicitHeight - DockController.chromeBottomMargin
            width: root.vertical ? dockChrome.width : implicitWidth
            height: implicitHeight

            Repeater {
                id: appRepeater
                model: DockController.appModel
                onCountChanged: root.updateHoverEffect()
                onItemAdded: {
                    root.updateHoverEffect()
                    root.scheduleMinimizeAnchorPublication()
                    root.reconcileWindowPreviewCache()
                }
                onItemRemoved: function(index, item) {
                    if (item && item.taskKey)
                        DockController.clearMinimizeAnchor(item.taskKey)
                    root.updateHoverEffect()
                    root.scheduleMinimizeAnchorPublication()
                    root.reconcileWindowPreviewCache()
                }

                delegate: DockAppDelegate {
                    id: appDelegate
                    dockPanel: root
                    // Slots are placed by hand: the pinned/unpinned divider needs
                    // a gap no Grid cell could hold. No move transition: hover and
                    // reorder geometry read resting slot positions right after a move.
                    x: root.vertical ? 0 : appRow.positionFor(index)
                    y: root.vertical ? appRow.positionFor(index) : 0
                    iconSize: DockController.iconSize
                    slotWidth: DockController.delegateWidth
                    slotHeight: DockController.delegateHeight
                    contextMenuController: root.contextMenuController
                    dockSurfaceGeometry: root.dockSurfaceGeometry
                    outputKey: root.outputKey
                    outputOriginX: root.outputOriginX
                    outputOriginY: root.outputOriginY
                    unreadCount: model.unreadCount
                    unreadCountVisible: model.unreadCountVisible
                    pinned: model.pinned
                    pointerTarget: dockPanel.pointerTargetTaskKey === taskKey
                    onActivated: function(key) { DockController.activateOrLaunchTask(key) }
                    onNewWindowRequested: function(desktopFileName) {
                        DockController.launchNewWindow(desktopFileName)
                    }
                    onDragStarted: function(key) { root.beginReorder(key) }
                    onDragMoved: function(key, translationX, sceneX, sceneY) {
                        root.updateReorder(key, translationX, sceneX, sceneY)
                    }
                    onDragFinished: function(key) { root.finishReorder(key) }
                    onDragCanceled: function(key) { root.cancelReorder(key) }

                    // Icons joining the Dock pop in.
                    ParallelAnimation {
                        id: popIn
                        NumberAnimation { target: appDelegate; property: "opacity"; from: 0; to: 1; duration: root.animationDuration(220); easing.type: Easing.OutCubic }
                        NumberAnimation { target: appDelegate; property: "scale"; from: 0.4; to: 1; duration: root.animationDuration(320); easing.type: Easing.OutBack }
                    }
                    Component.onCompleted: {
                        if (root.appsPopulated && root.animationDuration(220) > 0)
                            popIn.start()
                    }
                }
            }
        }

        // Between the pinned apps and the other running ones.
        Rectangle {
            id: pinnedDivider
            objectName: "pinnedAppsDivider"
            color: root.dividerColor
            width: root.vertical ? Math.round(appRow.slotExtent * 0.91) : 1
            height: root.vertical ? 1 : Math.round(appRow.slotExtent * 0.91)
            property real visualOffset: 0
            transform: Translate {
                x: root.vertical ? 0 : pinnedDivider.visualOffset
                y: root.vertical ? pinnedDivider.visualOffset : 0
            }
            Behavior on visualOffset {
                NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
            }
            readonly property real dividerStart: root.unpinnedSeparatorIndex * (appRow.slotExtent + appRow.spacing)
                - appRow.spacing + Math.floor((root.groupGap - 1) / 2)
            x: root.vertical ? (dockChrome.width - width) / 2 : appRow.x + dividerStart
            y: root.vertical ? appRow.y + dividerStart
                             : appRow.y + (appRow.implicitHeight - height) / 2
            visible: root.unpinnedSeparatorIndex >= 0
            // A group that a drag would empty has no divider.
            opacity: root.isReordering() && root.dragPinnedCount() <= 0 ? 0 : 1
            Behavior on opacity {
                NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
            }
        }

        Rectangle {
            id: minimizedDivider
            objectName: "minimizedWindowDivider"
            color: root.dividerColor
            width: root.vertical ? Math.round(appRow.slotExtent * 0.91) : 1
            height: root.vertical ? 1 : Math.round(appRow.slotExtent * 0.91)
            property real visualOffset: 0
            transform: Translate {
                x: root.vertical ? 0 : minimizedDivider.visualOffset
                y: root.vertical ? minimizedDivider.visualOffset : 0
            }
            Behavior on visualOffset {
                NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
            }
            x: root.vertical ? (dockChrome.width - width) / 2
                             : appRow.x + appRow.implicitWidth + Math.floor((root.groupGap - 1) / 2)
            y: root.vertical ? appRow.y + appRow.implicitHeight + Math.floor((root.groupGap - 1) / 2)
                             : appRow.y + (appRow.implicitHeight - height) / 2
            opacity: Math.min(1, root.trailingNow.slots)
            visible: root.trailingNow.slots > 0.001
        }

        // Minimized window tiles, then the Trash. Cells are placed by hand: a
        // slot opens and closes by growing from nothing, which no Grid can.
        Item {
            id: minimizedWindowGrid
            objectName: "minimizedWindowGrid"
            visible: root.trailingNow.slots > 0.001
            width: root.vertical ? DockController.delegateWidth : root.trailingNow.extent
            height: root.vertical ? root.trailingNow.extent : DockController.delegateHeight
            x: root.vertical ? (dockChrome.width - width) / 2
                             : appRow.x + appRow.implicitWidth + root.trailingGapNow
            y: root.vertical ? appRow.y + appRow.implicitHeight + root.trailingGapNow
                             : appRow.y + (appRow.implicitHeight - height) / 2

            Repeater {
                id: minimizedRepeater
                model: root.minimizedEntries
                onItemAdded: root.updateHoverEffect()
                onItemRemoved: root.updateHoverEffect()

                delegate: Item {
                    id: minimizedWindowDelegate
                    required property var modelData
                    required property int index
                    objectName: "minimized-window-" + modelData.windowId
                    readonly property string hoverKey: "minimized:" + modelData.windowId
                    readonly property Item tile: minimizedWindowCard
                    readonly property Item windowTile: minimizedWindowTile
                    property bool tornOut: false
                    readonly property bool hiddenForWindowGhost: tornOut
                        || root.minimizedRestoringWindowId === modelData.windowId
                        || root.minimizedReturningWindowId === modelData.windowId
                    // The slot opens first and the tile is only revealed once the Genie
                    // has landed in it (see root.genieLandingMs).
                    property real reveal: 1
                    property real slotOpen: 1
                    // Spring pop on reveal; multiplies into the tile, never replaces magnification.
                    property real popScale: 1
                    property real badgePopScale: 1
                    property real ghostOpacity: hiddenForWindowGhost ? 0 : 1
                    Behavior on ghostOpacity {
                        NumberAnimation { duration: root.animationDuration(120); easing.type: Easing.OutCubic }
                    }
                    opacity: ghostOpacity * reveal
                    onSlotOpenChanged: root.setSlotGrowth(modelData.windowId, slotOpen)
                    readonly property real growth: root.slotGrowth[modelData.windowId] === undefined
                        ? 1 : root.slotGrowth[modelData.windowId]
                    readonly property real slotStart: root.trailingNow.starts[modelData.windowId] || 0
                    NumberAnimation {
                        id: slotAnimation
                        target: minimizedWindowDelegate
                        property: "slotOpen"
                        to: 1
                        easing.type: Easing.OutCubic
                    }
                    SequentialAnimation {
                        id: revealAnimation
                        PauseAnimation { id: revealPause }
                        NumberAnimation {
                            id: revealFade
                            target: minimizedWindowDelegate
                            property: "reveal"
                            to: 1
                            easing.type: Easing.OutCubic
                        }
                    }
                    SequentialAnimation {
                        id: tilePopAnimation
                        PauseAnimation { id: tilePopPause }
                        NumberAnimation {
                            id: tilePopRise
                            target: minimizedWindowDelegate
                            property: "popScale"
                            to: root.tilePopOvershootScale
                            easing.type: Easing.OutCubic
                        }
                        NumberAnimation {
                            id: tilePopSettle
                            target: minimizedWindowDelegate
                            property: "popScale"
                            to: 1
                            easing.type: Easing.InOutQuad
                        }
                    }
                    SequentialAnimation {
                        id: badgePopAnimation
                        PauseAnimation { id: badgePopPause }
                        NumberAnimation {
                            id: badgePopRise
                            target: minimizedWindowDelegate
                            property: "badgePopScale"
                            to: root.tileBadgePopOvershootScale
                            easing.type: Easing.OutCubic
                        }
                        NumberAnimation {
                            id: badgePopSettle
                            target: minimizedWindowDelegate
                            property: "badgePopScale"
                            to: 1
                            easing.type: Easing.InOutQuad
                        }
                    }
                    // Called once per delegate; a rebuilt delegate resumes where
                    // the arrival time says the slot and the reveal should be.
                    function beginArrival() {
                        const windowId = modelData.windowId
                        const arrivedAt = root.noteArrival(windowId)
                        if (arrivedAt === 0) {
                            slotOpen = 1
                            reveal = 1
                            root.setSlotGrowth(windowId, 1)
                            return
                        }
                        const elapsed = Math.max(0, Date.now() - arrivedAt)
                        const openMs = root.animationDuration(root.slotOpenBaseMs)
                        const fadeMs = root.animationDuration(root.tileRevealBaseMs)
                        const leadMs = root.genieDuration(root.tileHandoffLeadBaseMs)
                        // Fully visible at landing - lead; the ramp ends there.
                        const revealAtMs = Math.max(0, root.genieLandingMs - leadMs - fadeMs)
                        const riseMs = root.animationDuration(root.tilePopRiseBaseMs)
                        const settleMs = root.animationDuration(root.tilePopSettleBaseMs)
                        const badgeDelayMs = root.animationDuration(root.tileBadgePopDelayBaseMs)
                        slotOpen = root.slotGrowth[windowId] === undefined ? 0 : root.slotGrowth[windowId]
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
                        const landingMs = root.genieLandingMs
                        if (riseMs + settleMs > 0 && elapsed < landingMs + riseMs + settleMs) {
                            popScale = root.tilePopStartScale
                            tilePopPause.duration = Math.max(0, landingMs - elapsed)
                            tilePopRise.duration = Math.max(1, riseMs)
                            tilePopSettle.duration = Math.max(1, settleMs)
                            tilePopAnimation.start()
                            badgePopScale = root.tileBadgePopStartScale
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
                    width: root.vertical ? DockController.delegateWidth
                                         : growth * DockController.delegateWidth
                    height: root.vertical ? growth * DockController.delegateHeight
                                          : DockController.delegateHeight
                    x: root.vertical ? 0 : slotStart
                    y: root.vertical ? slotStart : 0
                    z: dragging ? 100 : magnificationScale

                    transform: Translate {
                        x: minimizedWindowDelegate.visualOffsetX
                        y: minimizedWindowDelegate.visualOffsetY
                    }
                    // A dragged tile follows the pointer rather than animating to it.
                    Behavior on visualOffsetX {
                        enabled: !minimizedWindowDelegate.dragging
                        NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
                    }
                    Behavior on visualOffsetY {
                        enabled: !minimizedWindowDelegate.dragging
                        NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
                    }
                    Behavior on magnificationScale {
                        NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
                    }
                    Behavior on dragScale {
                        NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
                    }
                    onMagnificationScaleChanged: root.scheduleInputRegionUpdate()
                    onDragScaleChanged: root.scheduleInputRegionUpdate()
                    onVisualOffsetXChanged: root.scheduleInputRegionUpdate()
                    onVisualOffsetYChanged: root.scheduleInputRegionUpdate()

                    // Same geometry as an app icon; it is also the published
                    // minimize anchor, so the lamp lands exactly in the tile.
                    Item {
                        id: minimizedWindowCard
                        objectName: "minimized-window-card-" + minimizedWindowDelegate.modelData.windowId
                        anchors.centerIn: parent
                        width: DockController.iconSize
                        height: DockController.iconSize
                        scale: minimizedWindowDelegate.visualScale
                        transformOrigin: !root.vertical ? Item.Bottom
                                         : DockController.position === "left" ? Item.Left : Item.Right

                        DockMinimizedWindowTile {
                            id: minimizedWindowTile
                            objectName: "minimized-window-tile-" + minimizedWindowDelegate.modelData.windowId
                            anchors.fill: parent
                            source: root.dockWindowPreviewService
                                ? root.dockWindowPreviewService.imageUrl(
                                      minimizedWindowDelegate.modelData.windowId) : ""
                            sourceSize: root.dockWindowPreviewService
                                ? root.dockWindowPreviewService.imageSize(
                                      minimizedWindowDelegate.modelData.windowId) : Qt.size(0, 0)
                            iconName: minimizedWindowDelegate.modelData.iconName
                            iconPath: minimizedWindowDelegate.modelData.iconPath
                            appName: minimizedWindowDelegate.modelData.displayName
                            maximumPresentationScale: Math.max(1, DockController.magnificationScale)
                            presentationScale: minimizedWindowDelegate.magnificationScale
                            pressed: minimizedWindowTap.pressed
                            badgePopScale: minimizedWindowDelegate.badgePopScale
                            transform: Scale {
                                xScale: minimizedWindowDelegate.popScale
                                yScale: minimizedWindowDelegate.popScale
                                origin.x: root.vertical
                                    ? (DockController.position === "left" ? 0 : minimizedWindowTile.width)
                                    : minimizedWindowTile.width / 2
                                origin.y: minimizedWindowTile.height / 2
                            }
                            // Full size from the start: the Genie lands on this exact
                            // rect, so a shrunken placeholder would read as a jump.
                            opacity: imageReady ? 1 : 0.9
                            Behavior on opacity {
                                NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
                            }
                            Behavior on scale {
                                NumberAnimation { duration: root.animationDuration(260); easing.type: Easing.OutBack; easing.overshoot: 1.2 }
                            }

                            Connections {
                                target: root.dockWindowPreviewService
                                function onImageChanged(windowId) {
                                    if (windowId !== minimizedWindowDelegate.modelData.windowId)
                                        return
                                    minimizedWindowTile.sourceSize =
                                        root.dockWindowPreviewService.imageSize(windowId)
                                    minimizedWindowTile.source =
                                        root.dockWindowPreviewService.imageUrl(windowId)
                                }
                                function onGenerationChanged() {
                                    minimizedWindowTile.sourceSize =
                                        root.dockWindowPreviewService.imageSize(
                                            minimizedWindowDelegate.modelData.windowId)
                                    minimizedWindowTile.source =
                                        root.dockWindowPreviewService.imageUrl(
                                            minimizedWindowDelegate.modelData.windowId)
                                    root.dockWindowPreviewService.requestWindowPreview(
                                        minimizedWindowDelegate.modelData.windowId, false)
                                }
                            }
                        }

                        TapHandler {
                            id: minimizedWindowTap
                            acceptedButtons: Qt.LeftButton
                            gesturePolicy: TapHandler.DragThreshold
                            onTapped: DockController.activateWindow(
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
                                if (!root.contextMenuController || !root.dockSurfaceGeometry
                                        || !root.isMinimizedPointerTargetAt(
                                            eventPoint, minimizedWindowDelegate.hoverKey))
                                    return
                                const topLeft = minimizedWindowDelegate.mapToItem(root, 0, 0)
                                const outputRect = root.dockSurfaceGeometry.outputLocalDelegateRect(
                                    root.outputWidth, root.outputHeight,
                                    Math.round(root.width), Math.round(root.height),
                                    DockController.position, DockController.layerShellEdgeMargin,
                                    Qt.rect(topLeft.x, topLeft.y,
                                            minimizedWindowDelegate.width,
                                            minimizedWindowDelegate.height))
                                root.contextMenuController.presentDockWindow(
                                    minimizedWindowDelegate.modelData.taskKey,
                                    minimizedWindowDelegate.modelData.windowId,
                                    outputRect.x, outputRect.y,
                                    outputRect.width, outputRect.height, root.outputKey)
                            }
                        }

                        DragHandler {
                            // Only one drag at a time: never while an app icon is reordering.
                            enabled: root.draggedDesktopFileName.length === 0
                            target: null
                            acceptedButtons: Qt.LeftButton
                            dragThreshold: 8
                            onGrabChanged: function(transition) {
                                const windowId = minimizedWindowDelegate.modelData.windowId
                                if (transition === PointerDevice.GrabExclusive) {
                                    root.beginMinimizedReorder(windowId,
                                        centroid.scenePosition.x, centroid.scenePosition.y)
                                } else if (transition === PointerDevice.UngrabExclusive) {
                                    root.finishMinimizedReorder(windowId)
                                } else if (transition === PointerDevice.CancelGrabExclusive) {
                                    root.cancelMinimizedReorder(windowId)
                                }
                            }
                            onTranslationChanged: {
                                if (active) {
                                    root.updateMinimizedReorder(
                                        minimizedWindowDelegate.modelData.windowId,
                                        centroid.scenePosition.x, centroid.scenePosition.y)
                                }
                            }
                        }
                    }

                    Component.onCompleted: {
                        beginArrival()
                        if (root.dockWindowPreviewService)
                            root.dockWindowPreviewService.requestWindowPreview(
                                modelData.windowId, false)
                    }
                }
            }

            // The Trash, last of all: a regular Dock tile that opens the trash,
            // takes dropped files and offers Open / Empty Trash.
            Item {
                id: trashDelegate
                objectName: "dock-trash"
                readonly property string hoverKey: "trash"
                readonly property Item tile: trashCard
                readonly property bool pointerTarget: root.pointerTargetTaskKey === hoverKey
                readonly property bool dropHovered: trashDrop.dropAcceptable
                property real magnificationScale: 1.0
                property real visualOffsetX: 0
                property real visualOffsetY: 0
                property bool dragging: false
                property real dragScale: 1.0
                property bool tornOut: false
                readonly property real pressStrength: DockController.pressEffectStrength / 100
                property real pressAmount: trashTap.pressed && DockController.pressEffect === "darken" ? 1 : 0
                property real pressScale: trashTap.pressed && (DockController.pressEffect === "shrink"
                    || DockController.pressEffect === "frosted") ? 1 - pressStrength / 3 : 1.0
                property real dropScale: dropHovered ? 1.12 : 1.0
                readonly property real visualScale: magnificationScale * dropScale
                visible: root.trashProgress > 0.001
                opacity: root.trashProgress
                width: root.vertical ? DockController.delegateWidth
                                     : root.trashProgress * DockController.delegateWidth
                height: root.vertical ? root.trashProgress * DockController.delegateHeight
                                      : DockController.delegateHeight
                x: root.vertical ? 0 : (root.trailingNow.starts["trash"] || 0)
                y: root.vertical ? (root.trailingNow.starts["trash"] || 0) : 0
                z: magnificationScale
                transform: Translate { x: trashDelegate.visualOffsetX; y: trashDelegate.visualOffsetY }
                Behavior on pressAmount {
                    NumberAnimation { duration: root.animationDuration(trashTap.pressed ? 90 : 200); easing.type: Easing.OutCubic }
                }
                Behavior on pressScale {
                    NumberAnimation { duration: root.animationDuration(trashTap.pressed ? 90 : 200); easing.type: Easing.OutCubic }
                }
                Behavior on dropScale {
                    NumberAnimation { duration: root.animationDuration(140); easing.type: Easing.OutCubic }
                }
                Behavior on visualOffsetX {
                    NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
                }
                Behavior on visualOffsetY {
                    NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
                }
                Behavior on magnificationScale {
                    NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
                }
                onMagnificationScaleChanged: root.scheduleInputRegionUpdate()
                onVisualOffsetXChanged: root.scheduleInputRegionUpdate()
                onVisualOffsetYChanged: root.scheduleInputRegionUpdate()
                onVisibleChanged: root.scheduleInputRegionUpdate()

                // Hover plate, as behind an app icon.
                Rectangle {
                    objectName: "dock-trash-plate"
                    readonly property real inset: Math.round(DockController.iconSize * 0.08)
                    readonly property real shade: root.lightMaterial ? 0 : 1
                    property real alpha: trashDelegate.dropHovered ? 0.28
                        : (DockController.hoverIndicator === "plate" && trashDelegate.pointerTarget
                           ? DockController.hoverIndicatorStrength / 100 : 0)
                    x: trashCard.x - inset
                    y: trashCard.y - inset
                    width: trashCard.width + inset * 2
                    height: trashCard.height + inset * 2
                    scale: trashCard.scale
                    transformOrigin: trashCard.transformOrigin
                    radius: 10 + inset
                    color: Qt.rgba(shade, shade, shade, alpha)
                    border.width: 1
                    border.color: Qt.rgba(shade, shade, shade, alpha * 0.8)
                    visible: alpha > 0.001
                    Behavior on alpha {
                        NumberAnimation { duration: root.animationDuration(120); easing.type: Easing.OutCubic }
                    }
                }

                Item {
                    id: trashCard
                    objectName: "dock-trash-card"
                    anchors.centerIn: parent
                    width: DockController.iconSize
                    height: DockController.iconSize
                    scale: trashDelegate.visualScale * trashDelegate.pressScale
                    transformOrigin: !root.vertical ? Item.Bottom
                                     : DockController.position === "left" ? Item.Left : Item.Right

                    Shared.AstreaAppIcon {
                        id: trashIcon
                        objectName: "dock-trash-icon"
                        anchors.fill: parent
                        iconName: DockController.trashEmpty ? "user-trash" : "user-trash-full"
                        appName: root.trashLabel
                        retainWhileLoading: true
                        iconSize: DockController.iconSize
                        maximumPresentationScale: Math.max(1, DockController.magnificationScale)
                        iconRadius: 10
                        fallbackRadius: 10
                        layer.enabled: trashDelegate.pressAmount > 0.001
                        layer.textureSize: Qt.size(
                            Math.ceil(width * Math.max(1, trashCard.scale) * Screen.devicePixelRatio),
                            Math.ceil(height * Math.max(1, trashCard.scale) * Screen.devicePixelRatio))
                        layer.smooth: true
                        layer.effect: MultiEffect {
                            brightness: -trashDelegate.pressStrength * trashDelegate.pressAmount
                        }
                    }

                    TapHandler {
                        id: trashTap
                        acceptedButtons: Qt.LeftButton
                        gesturePolicy: TapHandler.ReleaseWithinBounds
                        onTapped: DockController.openTrash()
                    }

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        gesturePolicy: TapHandler.ReleaseWithinBounds
                        onTapped: function(eventPoint) {
                            if (!root.contextMenuController || !root.dockSurfaceGeometry
                                    || !root.isMinimizedPointerTargetAt(eventPoint,
                                                                         trashDelegate.hoverKey))
                                return
                            const topLeft = trashDelegate.mapToItem(root, 0, 0)
                            const outputRect = root.dockSurfaceGeometry.outputLocalDelegateRect(
                                root.outputWidth, root.outputHeight,
                                Math.round(root.width), Math.round(root.height),
                                DockController.position, DockController.layerShellEdgeMargin,
                                Qt.rect(topLeft.x, topLeft.y, trashDelegate.width,
                                        trashDelegate.height))
                            root.contextMenuController.presentDockTrash(
                                outputRect.x, outputRect.y, outputRect.width, outputRect.height,
                                root.outputKey)
                        }
                    }

                    // Files dropped from the file manager or any other app move
                    // to the trash; the tile lights up while a valid drag is over it.
                    DropArea {
                        id: trashDrop
                        objectName: "dock-trash-drop"
                        anchors.fill: parent
                        property bool dropAcceptable: false
                        onEntered: function(drag) {
                            dropAcceptable = drag.hasUrls
                            drag.accepted = drag.hasUrls
                        }
                        onExited: dropAcceptable = false
                        onDropped: function(drop) {
                            dropAcceptable = false
                            if (!drop.hasUrls)
                                return
                            var urls = []
                            for (var index = 0; index < drop.urls.length; ++index)
                                urls.push(String(drop.urls[index]))
                            drop.accept(Qt.MoveAction)
                            DockController.moveUrlsToTrash(urls)
                        }
                    }
                }
            }
        }
    }

    BackdropEffectRegions {
        id: backdropRegions
        anchors.fill: parent
        enabled: shellMaterial.isFrosted

        BackdropRegion {
            item: dockChrome
            enabled: dockChrome.visible
            radius: dockChrome.radius
        }
    }

    Loader {
        id: frostedGlassLoader
        objectName: "dockFrostedGlassLoader"
        anchors.fill: parent
        active: shellMaterial.isFrosted && DockController.pressEffect === "frosted"
        sourceComponent: Component {
            DockFrostedGlass {
                source: root.frostedPressDelegate
                lightMaterial: root.lightMaterial
            }
        }
    }

    // A mapped, bounded edge target keeps Always/Intelligent auto-hide
    // revealable without making transparent surface headroom clickable. It
    // spans the Dock's own length, so pushing the pointer against the edge
    // anywhere under the Dock reveals it, not only near the centre.
    Rectangle {
        id: edgeRevealTarget
        objectName: "edgeRevealTarget"
        width: root.vertical ? 4 : Math.min(root.width, Math.max(96, root.restingWidth))
        height: root.vertical ? Math.min(root.height, Math.max(96, root.restingHeight)) : 4
        x: root.vertical
           ? (DockController.position === "left" ? 0 : root.width - width)
           : (root.width - width) / 2
        y: root.vertical ? (root.height - height) / 2 : root.height - height
        radius: Math.min(width, height) / 2
        color: "transparent"
        visible: DockController.physicalEdgeReveal && !DockController.revealed
    }

    Connections {
        target: DockController.appModel
        function onRowsMoved(sourceParent, sourceStart, sourceEnd, destinationParent, destinationRow) {
            Qt.callLater(function() {
                // Repeater applies a rowsMoved reconciliation after the model
                // signal. A second event-loop turn reads the live delegate
                // order rather than the pre-move itemAt order.
                Qt.callLater(function() {
                    root.updateHoverEffect()
                    root.updateInputRegion()
                    root.scheduleMinimizeAnchorPublication()
                })
            })
        }
    }

    Connections {
        target: root.inputRegionBridge
        function onWindowReady() {
            root.scheduleInputRegionUpdate()
        }
    }

    Connections {
        target: DockController
        function onConfigChanged() {
            if (!DockController.windowPreviewsEnabled && root.dockWindowPreviewSurface) {
                root.dockWindowPreviewSurface.hidePreview()
                root.previewTaskKey = ""
            }
            root.scheduleInputRegionUpdate()
            Qt.callLater(root.reconcileWindowPreviewCache)
            Qt.callLater(root.updateHoverEffect)
            root.scheduleMinimizeAnchorPublication()
            root.scheduleTooltip()
        }
        function onModelChanged() {
            root.scheduleMinimizeAnchorPublication()
            root.refreshVisibleTooltip()
            Qt.callLater(root.reconcileWindowPreviewCache)
        }
        function onExternalDragMoved(x, y) { root.updateExternalDrop(x, y) }
        function onExternalDragChanged() {
            root.externalDropIndex = -1
            // The pointer is on Spotlight, so this keeps an auto-hidden Dock up.
            if (DockController.externalDragActive)
                DockController.setPointerInside(true)
            else
                root.setPointerInside(root.pointerInside)
            root.updateHoverEffect()
        }
        function onVisibleChanged() { root.scheduleTooltip() }
        function onRevealedChanged() {
            root.updateHoverEffect()
            root.scheduleInputRegionUpdate()
            root.scheduleTooltip()
        }
        function onSurfacePlacementChanged() {
            root.updateHoverEffect()
            root.scheduleInputRegionUpdate()
            root.scheduleTooltip()
        }
    }

    Connections {
        target: root.contextMenuController
        function onPresentationChanged() { root.scheduleTooltip() }
    }

    onOutputKeyChanged: root.scheduleMinimizeAnchorPublication()
    onOutputWidthChanged: {
        root.scheduleMinimizeAnchorPublication()
        root.refreshVisibleTooltip()
    }
    onOutputHeightChanged: {
        root.scheduleMinimizeAnchorPublication()
        root.refreshVisibleTooltip()
    }
    onOutputOriginXChanged: root.scheduleMinimizeAnchorPublication()
    onOutputOriginYChanged: root.scheduleMinimizeAnchorPublication()

    function scheduleMinimizeAnchorPublication() {
        Qt.callLater(root.publishMinimizeAnchors)
    }

    // The tile rect a window will occupy once its slot has fully opened, in
    // global output coordinates. The Dock surface already has its final size
    // when the window starts minimizing, so the Genie targets the final slot,
    // not the half-open one on screen at that moment.
    function thumbnailAnchorRectForSlot(slotIndex, thumbnailCount) {
        const trailing = root.finalTrailing(thumbnailCount)
        const trailingExtent = Math.ceil(trailing.gap + trailing.extent)
        const primaryExtent = root.appPrimaryExtent + trailingExtent
            + DockController.panelPadding * 2
        const restingWidth = root.vertical ? root.restingCross : primaryExtent
        const restingHeight = root.vertical ? primaryExtent : root.restingCross
        const maximumMagnificationExtra = root.maximumMagnificationExtraPrimary
        const surfaceWidth = root.vertical
            ? Math.max(restingWidth + root.surfaceCrossInset,
                       Math.ceil(restingWidth + root.surfaceHeadroom + root.surfaceCrossInset))
            : Math.max(restingWidth, Math.ceil(restingWidth + maximumMagnificationExtra))
        const surfaceHeight = root.vertical
            ? Math.max(restingHeight, Math.ceil(restingHeight + maximumMagnificationExtra))
            : Math.max(restingHeight + root.surfaceCrossInset,
                       Math.ceil(restingHeight + root.surfaceHeadroom + root.surfaceCrossInset))

        const chromeX = root.vertical
            ? (DockController.position === "left" ? root.surfaceCrossInset
                : surfaceWidth - restingWidth - root.surfaceCrossInset)
            : (surfaceWidth - restingWidth) / 2
        const chromeY = root.vertical
            ? (surfaceHeight - restingHeight) / 2
            : surfaceHeight - restingHeight - root.surfaceCrossInset
        const appRowX = root.vertical
            ? (restingWidth - DockController.delegateWidth) / 2
            : (restingWidth - root.appPrimaryExtent - trailingExtent) / 2
        const appRowY = root.vertical
            ? (restingHeight - root.appPrimaryExtent - trailingExtent) / 2
            : restingHeight - DockController.delegateHeight - DockController.chromeBottomMargin
        const gridX = root.vertical
            ? (restingWidth - DockController.delegateWidth) / 2
            : appRowX + root.appPrimaryExtent + trailing.gap
        const gridY = root.vertical
            ? appRowY + root.appPrimaryExtent + trailing.gap : appRowY
        const slotStart = trailing.starts[String(slotIndex)] || 0
        const delegateX = root.vertical ? gridX : gridX + slotStart
        const delegateY = root.vertical ? gridY + slotStart : gridY
        const thumbnailWidth = DockController.iconSize
        const thumbnailHeight = DockController.iconSize
        const thumbnailRect = Qt.rect(
            chromeX + delegateX + (DockController.delegateWidth - thumbnailWidth) / 2,
            chromeY + delegateY + (DockController.delegateHeight - thumbnailHeight) / 2,
            thumbnailWidth, thumbnailHeight)
        const outputLocal = root.dockSurfaceGeometry.outputLocalDelegateRect(
            root.outputWidth, root.outputHeight, surfaceWidth, surfaceHeight,
            DockController.position, DockController.layerShellEdgeMargin, thumbnailRect)
        return Qt.rect(outputLocal.x + root.outputOriginX,
                       outputLocal.y + root.outputOriginY,
                       outputLocal.width, outputLocal.height)
    }

    function publishMinimizeAnchors() {
        if (!root.dockSurfaceGeometry || root.outputKey === "")
            return
        for (var index = 0; index < appRepeater.count; ++index) {
            const item = appRepeater.itemAt(index)
            if (!item)
                continue
            const iconRect = root.dockSurfaceGeometry.restingIconRectInGlobal(
                root.outputWidth, root.outputHeight, root.surfaceWidth, root.surfaceHeight,
                root.outputOriginX, root.outputOriginY, DockController.position,
                DockController.layerShellEdgeMargin, root.surfaceCrossInset, DockController.iconSize,
                DockController.delegateWidth, DockController.delegateHeight,
                DockController.itemSpacing, DockController.panelPadding, index, appRepeater.count)
            // The icon rect assumes the app row alone is centred; the pinned
            // divider gap and the trailing group move it along the primary axis.
            const separatorGap = root.unpinnedSeparatorIndex >= 0
                ? root.groupGap - DockController.itemSpacing : 0
            const gapBefore = root.unpinnedSeparatorIndex >= 0
                && index >= root.unpinnedSeparatorIndex ? separatorGap : 0
            const shift = gapBefore - (separatorGap + root.trailingPrimaryExtent) / 2
            const rect = Qt.rect(iconRect.x + (root.vertical ? 0 : shift),
                iconRect.y + (root.vertical ? shift : 0),
                iconRect.width, iconRect.height)
            DockController.setMinimizeAnchor(item.taskKey, rect)

            // Minimizing into the application icon: no tile, the icon is the target.
            if (!root.tilesEnabled)
                continue
            const windows = DockController.windowPreviewEntries(item.taskKey)
            for (var windowIndex = 0; windowIndex < windows.length; ++windowIndex) {
                const windowEntry = windows[windowIndex]
                var slotIndex = root.minimizedCount
                for (var minimizedIndex = 0; minimizedIndex < root.minimizedCount;
                     ++minimizedIndex) {
                    if (root.minimizedEntries[minimizedIndex].windowId === windowEntry.windowId) {
                        slotIndex = minimizedIndex
                        break
                    }
                }
                const thumbnailCount = windowEntry.minimized
                    ? root.minimizedCount : root.minimizedCount + 1
                DockController.setWindowMinimizeAnchor(
                    item.taskKey, windowEntry.windowId,
                    root.thumbnailAnchorRectForSlot(slotIndex, thumbnailCount))
            }
        }
    }

    HoverHandler {
        id: hoverHandler
        objectName: "dockHoverHandler"
        onPointChanged: root.updatePointerAtPoint(point.position.x, point.position.y)
        onHoveredChanged: {
            if (hovered)
                root.updatePointerAtPoint(point.position.x, point.position.y)
            else
                root.setPointerInside(false)
        }
    }

    function setPointerInside(inside) {
        pointerInside = inside
        DockController.setPointerInside(inside || previewHovered
            || (dockWindowPreviewSurface && dockWindowPreviewSurface.previewVisible))
        if (!inside)
            pointerX = 0
        if (inside) {
            previewDismissDelay.stop()
        } else if (previewHovered) {
            previewDismissDelay.stop()
        } else if (dockWindowPreviewSurface && dockWindowPreviewSurface.previewVisible) {
            previewDismissDelay.start()
        }
        updateHoverEffect()
    }

    function setPreviewHovered(hovered) {
        previewHovered = hovered
        DockController.setPointerInside(pointerInside || previewHovered
            || (dockWindowPreviewSurface && dockWindowPreviewSurface.previewVisible))
        if (hovered) {
            previewDismissDelay.stop()
        } else if (!pointerInside && dockWindowPreviewSurface
                   && dockWindowPreviewSurface.previewVisible) {
            previewDismissDelay.start()
        }
    }

    // Keep the one-argument helper as a compatibility surface for tests and
    // non-pointer callers. It represents a primary-axis coordinate.
    function updatePointer(primary) {
        if (!isFinite(primary))
            return
        pointerX = primary - primaryExtent() / 2
        pointerInside = true
        DockController.setPointerInside(true)
        updateHoverEffect()
    }

    function updatePointerAtPoint(x, y) {
        if (!isFinite(x) || !isFinite(y))
            return
        pointerX = (vertical ? y : x) - primaryExtent() / 2
        const interactive = isInteractivePoint(Qt.point(x, y))
        pointerInside = interactive
        DockController.setPointerInside(interactive)
        updateHoverEffect()
    }

    function updatePointerFromScene(sceneX, sceneY) {
        if (!isFinite(sceneX) || !isFinite(sceneY))
            return
        const panelPoint = mapFromItem(null, sceneX, sceneY)
        updatePointerAtPoint(panelPoint.x, panelPoint.y)
    }

    function isInteractivePoint(point) {
        if (!point || !isFinite(point.x) || !isFinite(point.y))
            return false

        if (!DockController.revealed && DockController.physicalEdgeReveal) {
            return point.x >= edgeRevealTarget.x && point.x < edgeRevealTarget.x + edgeRevealTarget.width
                && point.y >= edgeRevealTarget.y && point.y < edgeRevealTarget.y + edgeRevealTarget.height
        }

        if (!DockController.revealed)
            return false

        // While auto-hide floats the Dock off the edge, the gap down to the
        // edge belongs to it: the pointer that revealed it is still there.
        if (DockController.physicalEdgeReveal) {
            const bridge = revealBridgeRect()
            if (point.x >= bridge.x && point.x < bridge.x + bridge.width
                && point.y >= bridge.y && point.y < bridge.y + bridge.height)
                return true
        }

        if (point.x >= root.chromeRestX && point.x < root.chromeRestX + dockChrome.width
            && point.y >= root.chromeRestY && point.y < root.chromeRestY + dockChrome.height)
            return true

        for (var i = 0; i < appRepeater.count; ++i) {
            const item = appRepeater.itemAt(i)
            if (!item)
                continue
            // Repeater::itemAt is typed as QQuickItem; the delegate's
            // interactionRegion is intentionally read dynamically here.
            const region = item["interaction" + "Region"]
            if (region && isFinite(region.x) && isFinite(region.y)
                && isFinite(region.width) && isFinite(region.height)
                && point.x >= region.x && point.x < region.x + region.width
                && point.y >= region.y && point.y < region.y + region.height)
                return true
        }
        return false
    }

    // The strip between the floating chrome and the physical screen edge,
    // across the chrome's length, in panel coordinates.
    function revealBridgeRect() {
        if (DockController.position === "left")
            return Qt.rect(0, root.chromeRestY, root.chromeRestX, dockChrome.height)
        if (DockController.position === "right") {
            const right = root.chromeRestX + dockChrome.width
            return Qt.rect(right, root.chromeRestY, root.width - right, dockChrome.height)
        }
        const bottom = root.chromeRestY + dockChrome.height
        return Qt.rect(root.chromeRestX, bottom, dockChrome.width, root.height - bottom)
    }

    function scheduleInputRegionUpdate() {
        if (inputRegionBridge)
            Qt.callLater(root.updateInputRegion)
    }

    function windowRect(panelRect) {
        const topLeft = root.mapToItem(null, panelRect.x, panelRect.y)
        const bottomRight = root.mapToItem(null, panelRect.x + panelRect.width,
                                           panelRect.y + panelRect.height)
        return Qt.rect(topLeft.x, topLeft.y, bottomRight.x - topLeft.x,
                       bottomRight.y - topLeft.y)
    }

    function updateInputRegion() {
        if (!inputRegionBridge)
            return

        inputInteractionRects.length = 0
        if (!DockController.revealed && DockController.physicalEdgeReveal) {
            inputRegionBridge.update(windowRect(Qt.rect(edgeRevealTarget.x, edgeRevealTarget.y,
                                                        edgeRevealTarget.width, edgeRevealTarget.height)),
                                     inputInteractionRects, appRepeater.count)
            return
        }
        if (!DockController.revealed) {
            inputRegionBridge.update(Qt.rect(), inputInteractionRects, appRepeater.count)
            return
        }
        for (var i = 0; i < appRepeater.count; ++i) {
            const item = appRepeater.itemAt(i)
            if (!item)
                continue
            const region = item["interaction" + "Region"]
            if (region && isFinite(region.x) && isFinite(region.y)
                && isFinite(region.width) && isFinite(region.height))
                inputInteractionRects.push(windowRect(region))
        }
        for (var m = 0; m < minimizedRepeater.count; ++m) {
            const tileItem = minimizedRepeater.itemAt(m)
            if (tileItem && tileItem.tile)
                inputInteractionRects.push(windowRect(tileItem.tile.mapToItem(root, 0, 0,
                    tileItem.tile.width, tileItem.tile.height)))
        }
        if (root.trashActive && trashDelegate.visible)
            inputInteractionRects.push(windowRect(trashDelegate.tile.mapToItem(root, 0, 0,
                trashDelegate.tile.width, trashDelegate.tile.height)))
        if (DockController.physicalEdgeReveal)
            inputInteractionRects.push(windowRect(revealBridgeRect()))
        const chromeRect = windowRect(Qt.rect(root.chromeRestX, root.chromeRestY,
                                              dockChrome.width, dockChrome.height))
        inputRegionBridge.update(chromeRect, inputInteractionRects,
                                 appRepeater.count + minimizedRepeater.count
                                 + (root.trashActive ? 1 : 0)
                                 + (DockController.physicalEdgeReveal ? 1 : 0))
    }

    function scheduleTooltip() {
        ++tooltipLifecycleEpoch
        tooltipDelay.stop()
        if (dockTooltipSurface)
            dockTooltipSurface.hideTooltip()
        if (dockWindowPreviewSurface && dockWindowPreviewSurface.previewVisible) {
            if (isTooltipEligible())
                tooltipDelay.start()
            else if (!previewHovered)
                previewDismissDelay.start()
            return
        }
        if (isTooltipEligible())
            tooltipDelay.start()
    }

    function refreshTooltipAnchor(taskKey) {
        if (taskKey !== pointerTargetTaskKey)
            return
        refreshVisibleTooltip()
    }

    function refreshVisibleTooltip() {
        if (!dockTooltipSurface || !dockTooltipSurface.tooltipVisible || !isTooltipEligible())
            return

        const refreshEpoch = tooltipLifecycleEpoch
        const refreshTaskKey = pointerTargetTaskKey
        if (tooltipRefreshQueuedEpoch === refreshEpoch
            && tooltipRefreshQueuedTaskKey === refreshTaskKey)
            return

        tooltipRefreshQueuedEpoch = refreshEpoch
        tooltipRefreshQueuedTaskKey = refreshTaskKey
        Qt.callLater(function() {
            if (root.tooltipRefreshQueuedEpoch === refreshEpoch
                && root.tooltipRefreshQueuedTaskKey === refreshTaskKey) {
                root.tooltipRefreshQueuedEpoch = -1
                root.tooltipRefreshQueuedTaskKey = ""
            }

            if (root.tooltipLifecycleEpoch !== refreshEpoch
                || root.pointerTargetTaskKey !== refreshTaskKey
                || !root.dockTooltipSurface
                || !root.dockTooltipSurface.tooltipVisible
                || !root.isTooltipEligible())
                return

            root.presentTooltipForCurrentTarget()
        })
    }

    function presentTooltipForCurrentTarget() {
        if (!isTooltipEligible() || !dockTooltipSurface || !dockSurfaceGeometry) {
            if (dockTooltipSurface)
                dockTooltipSurface.hideTooltip()
            if (dockWindowPreviewSurface && !previewHovered)
                dockWindowPreviewSurface.hidePreview()
            return
        }

        var targetItem = null
        for (var i = 0; i < appRepeater.count; ++i) {
            const item = appRepeater.itemAt(i)
            if (item && item.taskKey === pointerTargetTaskKey) {
                targetItem = item
                break
            }
        }
        if (!targetItem && pointerTargetTaskKey.startsWith("minimized:")) {
            presentMinimizedWindowTooltip()
            return
        }
        if (!targetItem && pointerTargetTaskKey === trashDelegate.hoverKey) {
            presentTrashTooltip()
            return
        }
        if (!targetItem) {
            dockTooltipSurface.hideTooltip()
            return
        }

        const region = targetItem.interactionRegion
        if (!region || !isFinite(region.x) || !isFinite(region.y)
            || !isFinite(region.width) || !isFinite(region.height)
            || region.width <= 0 || region.height <= 0) {
            dockTooltipSurface.hideTooltip()
            return
        }

        const windowRegion = windowRect(region)
        const outputRegion = dockSurfaceGeometry.outputLocalDelegateRect(
            outputWidth, outputHeight, surfaceWidth, surfaceHeight,
            DockController.position, DockController.layerShellEdgeMargin, windowRegion)
        const windows = DockController.windowPreviewEntries(targetItem.taskKey)
        if (DockController.windowPreviewsEnabled && windows.length >= 2 && dockWindowPreviewSurface) {
            previewDismissDelay.stop()
            previewTaskKey = targetItem.taskKey
            dockTooltipSurface.hideTooltip()
            dockWindowPreviewSurface.showPreview(targetItem.taskKey, windows, outputRegion,
                                                  DockController.position,
                                                  outputWidth, outputHeight,
                                                  outputOriginX, outputOriginY)
            return
        }
        if (dockWindowPreviewSurface)
            dockWindowPreviewSurface.hidePreview()
        previewTaskKey = ""
        dockTooltipSurface.showTooltip(targetItem.displayName, outputRegion,
                                       DockController.position)
    }

    function presentTrashTooltip() {
        if (dockWindowPreviewSurface && !previewHovered)
            dockWindowPreviewSurface.hidePreview()
        previewTaskKey = ""
        if (!trashActive || !trashDelegate.visible) {
            dockTooltipSurface.hideTooltip()
            return
        }
        const tileRect = trashDelegate.tile.mapToItem(root, 0, 0,
            trashDelegate.tile.width, trashDelegate.tile.height)
        const outputRegion = dockSurfaceGeometry.outputLocalDelegateRect(
            outputWidth, outputHeight, surfaceWidth, surfaceHeight,
            DockController.position, DockController.layerShellEdgeMargin,
            windowRect(tileRect))
        dockTooltipSurface.showTooltip(trashLabel, outputRegion, DockController.position)
    }

    function presentMinimizedWindowTooltip() {
        if (dockWindowPreviewSurface && !previewHovered)
            dockWindowPreviewSurface.hidePreview()
        previewTaskKey = ""
        for (var index = 0; index < minimizedRepeater.count; ++index) {
            const item = minimizedRepeater.itemAt(index)
            if (!item || item.hoverKey !== pointerTargetTaskKey)
                continue
            const tileRect = item.tile.mapToItem(root, 0, 0, item.tile.width, item.tile.height)
            const outputRegion = dockSurfaceGeometry.outputLocalDelegateRect(
                outputWidth, outputHeight, surfaceWidth, surfaceHeight,
                DockController.position, DockController.layerShellEdgeMargin,
                windowRect(tileRect))
            dockTooltipSurface.showTooltip(item.modelData.title || item.modelData.displayName,
                                           outputRegion, DockController.position)
            return
        }
        dockTooltipSurface.hideTooltip()
    }

    function reconcileWindowPreviewCache() {
        if (!dockWindowPreviewService)
            return
        var ids = []
        for (var row = 0; row < appRepeater.count; ++row) {
            const item = appRepeater.itemAt(row)
            if (!item)
                continue
            const windows = DockController.windowPreviewEntries(item.taskKey)
            for (var index = 0; index < windows.length; ++index)
                ids.push(windows[index].windowId)
        }
        dockWindowPreviewService.reconcileLiveWindowIds(ids)
        var minimizedIds = []
        const previewEntries = minimizedPreviewEntries || []
        for (var minIndex = 0; minIndex < previewEntries.length; ++minIndex)
            minimizedIds.push(previewEntries[minIndex].windowId)
        dockWindowPreviewService.setMinimizedWindowIds(minimizedIds)
        if (dockWindowPreviewSurface && dockWindowPreviewSurface.previewVisible) {
            const liveEntries = DockController.windowPreviewEntries(previewTaskKey)
            if (!DockController.windowPreviewsEnabled || liveEntries.length < 2) {
                dockWindowPreviewSurface.hidePreview()
                previewTaskKey = ""
            } else {
                dockWindowPreviewSurface.showPreview(previewTaskKey, liveEntries,
                    dockWindowPreviewSurface.anchorRect, DockController.position,
                    outputWidth, outputHeight, outputOriginX, outputOriginY)
            }
        }
    }

    function delegateRestingCenterInPanel(item) {
        if (!item || !item.parent)
            return NaN
        const center = item.parent.mapToItem(root,
                                            item.x + item.width / 2,
                                            item.y + item.height / 2)
        return vertical ? center.y : center.x
    }

    function isReordering() {
        return draggedDesktopFileName.length > 0 || minimizedDragWindowId.length > 0
    }

    function isMinimizedPointerTargetAt(eventPoint, hoverKey) {
        updatePointerFromScene(eventPoint.scenePosition.x, eventPoint.scenePosition.y)
        return pointerTargetTaskKey === hoverKey
    }

    // App delegates first, then minimized window tiles, then the Trash: one
    // magnification wave.
    function hoverItemAt(index) {
        if (index < appRepeater.count)
            return appRepeater.itemAt(index)
        const tileIndex = index - appRepeater.count
        if (tileIndex < minimizedRepeater.count)
            return minimizedRepeater.itemAt(tileIndex)
        return trashActive ? trashDelegate : null
    }

    function hoverItemKey(item) {
        return item ? (item.hoverKey || item.taskKey) : ""
    }

    function updateHoverEffect() {
        const count = appRepeater.count + minimizedRepeater.count + (trashActive ? 1 : 0)
        const externalDrag = DockController.externalDragActive
        const magnificationActive = pointerInside && configuredHoverEffect === "magnification"
            && !isReordering() && !externalDrag
        const liftActive = pointerInside && configuredHoverEffect === "lift" && !isReordering()
            && !externalDrag
        const slotPitch = Math.max(1, root.slotPitch)
        const radius = Math.max(1, DockController.magnificationRadius) * slotPitch
        const maximumScale = Math.max(1, DockController.magnificationScale)
        var totalExtra = 0
        var maximumExtra = 0
        var hoveredIndex = -1
        var closestIndex = -1
        var closestDistance = Number.POSITIVE_INFINITY
        var computedScales = []
        var computedExtras = []
        var computedPrefixes = []
        const localPointerPrimary = pointerX + primaryExtent() / 2

        for (var i = 0; i < count; ++i) {
            const item = hoverItemAt(i)
            if (!item)
                continue

            const itemCenter = delegateRestingCenterInPanel(item)
            const itemStart = itemCenter - (vertical ? item.height : item.width) / 2
            const itemEnd = itemStart + (vertical ? item.height : item.width)
            const slotHovered = pointerInside && localPointerPrimary >= itemStart
                && localPointerPrimary < itemEnd
            if (slotHovered)
                hoveredIndex = i

            var scale = liftActive && slotHovered ? liftScale : 1
            if (magnificationActive) {
                const center = itemCenter - primaryExtent() / 2
                const distance = Math.abs(pointerX - center)
                const t = Math.min(distance / radius, 1)
                const influence = t < 1 ? 0.5 * (1 + Math.cos(Math.PI * t)) : 0
                scale = 1 + (maximumScale - 1) * influence
                if (distance < closestDistance) {
                    closestDistance = distance
                    closestIndex = i
                }
            }
            const extra = magnificationActive ? DockController.iconSize * (scale - 1) : 0
            computedScales[i] = scale
            computedExtras[i] = extra
            computedPrefixes[i] = totalExtra
            magnificationScales[i] = scale
            extraWidths[i] = extra
            prefixExtraWidths[i] = totalExtra
            totalExtra += extra
            maximumExtra = Math.max(maximumExtra, extra)
        }

        magnificationExtraPrimary = externalDropIndex >= 0 ? slotPitch
            : magnificationActive ? totalExtra : 0
        const targetIndex = magnificationActive ? closestIndex : hoveredIndex
        const targetItem = targetIndex >= 0 ? hoverItemAt(targetIndex) : null
        pointerTargetTaskKey = hoverItemKey(targetItem)
        const liftedItem = liftActive && hoveredIndex >= 0 ? hoverItemAt(hoveredIndex) : null
        updateDelegateTransforms(totalExtra, slotPitch,
                                 liftedItem ? (liftedItem.hoverKey || liftedItem.objectName) : "",
                                 computedScales, computedExtras, computedPrefixes)
        scheduleInputRegionUpdate()
        refreshVisibleTooltip()
    }

    // The chrome grows by one slot around its center: each side moves half of it.
    function dropGapOffset(index) {
        if (externalDropIndex < 0)
            return 0
        return (index >= externalDropIndex ? 0.5 : -0.5) * root.slotPitch
    }

    // Output coordinates, since the pointer belongs to another surface.
    function updateExternalDrop(outputX, outputY) {
        var dropIndex = -1
        if (DockController.externalDragAcceptable && dockSurfaceGeometry) {
            const origin = dockSurfaceGeometry.outputLocalDelegateRect(
                outputWidth, outputHeight, Math.round(width), Math.round(height),
                DockController.position, DockController.layerShellEdgeMargin,
                windowRect(Qt.rect(0, 0, 1, 1)))
            const x = outputX - origin.x
            const y = outputY - origin.y
            const chrome = dockChrome.mapToItem(root, 0, 0, dockChrome.width, dockChrome.height)
            const reach = root.slotPitch
            if (x >= chrome.x - reach && x < chrome.x + chrome.width + reach
                && y >= chrome.y - reach && y < chrome.y + chrome.height + reach) {
                const first = appRepeater.count > 0 ? appRepeater.itemAt(0) : null
                const start = first ? delegateRestingCenterInPanel(first) : (vertical ? y : x)
                dropIndex = Math.max(0, Math.min(DockController.pinCount,
                    Math.ceil(((vertical ? y : x) - start) / Math.max(1, root.slotPitch))))
            }
        }
        if (dropIndex === externalDropIndex)
            return
        externalDropIndex = dropIndex
        DockController.setExternalDropIndex(dropIndex)
        updateHoverEffect()
    }

    // Where a resting slot's item sits while sourceIndex is lifted toward targetIndex.
    function slotPreviewIndex(originalIndex, sourceIndex, targetIndex) {
        if (originalIndex === sourceIndex)
            return targetIndex
        if (sourceIndex < targetIndex
            && originalIndex > sourceIndex && originalIndex <= targetIndex)
            return originalIndex - 1
        if (sourceIndex > targetIndex
            && originalIndex >= targetIndex && originalIndex < sourceIndex)
            return originalIndex + 1
        return originalIndex
    }

    function previewIndexFor(originalIndex) {
        return slotPreviewIndex(originalIndex, draggedSourceIndex, dragTargetIndex)
    }

    function updateDelegateTransforms(totalExtra, slotPitch, liftedKey,
                                      computedScales, computedExtras, computedPrefixes) {
        const count = appRepeater.count
        const dragging = isReordering()
        for (var i = 0; i < count; ++i) {
            const item = appRepeater.itemAt(i)
            if (!item)
                continue

            const extra = computedExtras[i] || 0
            var offset = (computedPrefixes[i] || 0) + extra / 2 - totalExtra / 2 + dropGapOffset(i)
            if (dragging) {
                if (i === draggedSourceIndex) {
                    const currentCenterRelative = delegateRestingCenterInPanel(item)
                        - primaryExtent() / 2
                    offset += dragCenterRelativeX - currentCenterRelative
                } else {
                    offset += (previewIndexFor(i) - i) * slotPitch
                }
            }
            item.magnificationScale = dragging ? 1
                : (computedScales[i] || 1)
            item.visualOffsetX = vertical ? 0 : offset
            item.visualOffsetY = vertical ? offset
                : (dragging && i === draggedSourceIndex ? crossOffset(reorderOffsetY)
                   : (!dragging && item.objectName === liftedKey ? crossOffset(liftOffsetY) : 0))
            if (vertical && dragging && i === draggedSourceIndex)
                item.visualOffsetX = crossOffset(reorderOffsetY)
            else if (vertical)
                item.visualOffsetX = item.objectName === liftedKey ? crossOffset(liftOffsetY) : 0
            item.dragScale = dragging && i === draggedSourceIndex ? reorderScale : 1
            item.dragging = i === draggedSourceIndex
        }

        const appExtra = count > 0 ? (computedPrefixes[count - 1] || 0)
            + (computedExtras[count - 1] || 0) : 0
        minimizedDivider.visualOffset = appExtra - totalExtra / 2 + dropGapOffset(count)
        const separator = root.unpinnedSeparatorIndex
        // The divider follows the group boundary the drag would produce.
        pinnedDivider.visualOffset = separator >= 0
            ? (computedPrefixes[separator] || 0) - totalExtra / 2 + dropGapOffset(separator)
              + (dragPinnedCount() - pinnedRowCount) * slotPitch : 0
        const minimizedDragging = minimizedDragWindowId.length > 0
        for (var m = 0; m < minimizedRepeater.count; ++m) {
            const tile = minimizedRepeater.itemAt(m)
            if (!tile)
                continue
            const index = count + m
            const tileExtra = computedExtras[index] || 0
            var tileOffset = (computedPrefixes[index] || 0) + tileExtra / 2 - totalExtra / 2
                + dropGapOffset(index)
            const lifted = minimizedDragging && m === minimizedDragSourceIndex
            if (minimizedDragging) {
                if (lifted) {
                    const currentCenterRelative = delegateRestingCenterInPanel(tile)
                        - primaryExtent() / 2
                    tileOffset += minimizedDragCenterRelativeX - currentCenterRelative
                } else {
                    tileOffset += (slotPreviewIndex(m, minimizedDragSourceIndex,
                                                    minimizedDragTargetIndex) - m) * slotPitch
                }
            }
            tile.magnificationScale = dragging ? 1 : (computedScales[index] || 1)
            const crossOffsetValue = lifted ? crossOffset(reorderOffsetY)
                : (tile.hoverKey === liftedKey ? crossOffset(liftOffsetY) : 0)
            // Offsets land while the tile still reads as dragged, so no animation
            // runs. A repeater can hand a dragged delegate to another window, and
            // its stale offset must snap back rather than fly to the new slot.
            tile.visualOffsetX = vertical ? crossOffsetValue : tileOffset
            tile.visualOffsetY = vertical ? tileOffset : crossOffsetValue
            tile.dragging = lifted
            tile.dragScale = lifted ? reorderScale : 1
            tile.tornOut = lifted && minimizedTearOut
        }

        if (trashActive) {
            const trashIndex = count + minimizedRepeater.count
            const trashExtra = computedExtras[trashIndex] || 0
            const trashOffset = (computedPrefixes[trashIndex] || 0) + trashExtra / 2
                - totalExtra / 2 + dropGapOffset(trashIndex)
            trashDelegate.magnificationScale = dragging || minimizedDragging
                ? 1 : (computedScales[trashIndex] || 1)
            const trashCross = trashDelegate.hoverKey === liftedKey ? crossOffset(liftOffsetY) : 0
            trashDelegate.visualOffsetX = vertical ? trashCross : trashOffset
            trashDelegate.visualOffsetY = vertical ? trashOffset : trashCross
        }
    }

    // Pinned groups the drag would leave behind: crossing the divider moves
    // the boundary by one slot.
    function dragPinnedCount() {
        const pinned = pinnedRowCount
        if (draggedDesktopFileName.length === 0)
            return pinned
        if (draggedSourceIndex < pinned && dragTargetIndex >= pinned)
            return pinned - 1
        if (draggedSourceIndex >= pinned && dragTargetIndex < pinned)
            return pinned + 1
        return pinned
    }

    // Slot under a drag distance measured from the first slot's centre. The
    // divider gap sits between the groups and is not part of the slot pitch.
    function slotIndexForDistance(distance) {
        const pitch = Math.max(1, root.slotPitch)
        var adjusted = distance
        const separator = root.unpinnedSeparatorIndex
        if (separator >= 0) {
            const gap = appRow.separatorGap
            if (adjusted > (separator - 1) * pitch + (pitch + gap) / 2)
                adjusted -= gap
        }
        return Math.max(0, Math.min(appRepeater.count - 1, Math.round(adjusted / pitch)))
    }

    function beginReorder(key) {
        if (isReordering())
            return

        var source = -1
        for (var i = 0; i < appRepeater.count; ++i) {
            const item = appRepeater.itemAt(i)
            if (item && item.dragKey === key) {
                source = i
                break
            }
        }
        if (source < 0)
            return

        const sourceItem = appRepeater.itemAt(source)
        const visualCenter = sourceItem.mapToItem(root, sourceItem.width / 2,
                                                  sourceItem.height / 2)
        draggedPinnable = sourceItem.desktopFileName.length > 0
        draggedDesktopFileName = key
        draggedSourceIndex = source
        dragTargetIndex = source
        dragOriginCenterRelativeX = (vertical ? visualCenter.y : visualCenter.x) - primaryExtent() / 2
        dragCenterRelativeX = dragOriginCenterRelativeX
        updateHoverEffect()
    }

    function updateReorder(key, translationX, sceneX, sceneY) {
        if (key !== draggedDesktopFileName)
            return

        updatePointerFromScene(sceneX, sceneY)
        dragCenterRelativeX = dragOriginCenterRelativeX + translationX
        const firstItem = appRepeater.itemAt(0)
        if (!firstItem)
            return
        const firstCenterRelative = delegateRestingCenterInPanel(firstItem) - primaryExtent() / 2
        const slot = slotIndexForDistance(dragCenterRelativeX - firstCenterRelative)
        const pinned = pinnedRowCount
        if (draggedSourceIndex < pinned) {
            // Pinned apps reorder, or cross the divider to be unpinned.
            dragTargetIndex = slot
        } else {
            // The order of unpinned apps is runtime-defined: only entering the
            // pinned group opens a gap, and only for apps that can be pinned.
            dragTargetIndex = slot < pinned && draggedPinnable ? slot : draggedSourceIndex
        }
        updateHoverEffect()
    }

    function finishReorder(key) {
        if (key !== draggedDesktopFileName)
            return
        const target = dragTargetIndex
        const source = draggedSourceIndex
        const pinned = pinnedRowCount
        const pinnable = draggedPinnable
        draggedDesktopFileName = ""
        draggedSourceIndex = -1
        dragTargetIndex = -1
        draggedPinnable = true
        dragOriginCenterRelativeX = 0
        dragCenterRelativeX = 0
        pointerTargetTaskKey = ""
        updateHoverEffect()
        if (source < 0 || target < 0)
            return
        if (source < pinned) {
            if (target >= pinned)
                unpinRequested(key)
            else if (source !== target)
                reorderRequested(key, target)
        } else if (target < pinned && pinnable) {
            pinRequested(key, target)
        }
    }

    function cancelReorder(key) {
        if (key !== draggedDesktopFileName)
            return
        draggedDesktopFileName = ""
        draggedSourceIndex = -1
        dragTargetIndex = -1
        draggedPinnable = true
        dragOriginCenterRelativeX = 0
        dragCenterRelativeX = 0
        updateHoverEffect()
    }

    function recordMinimizedDragPointer(sceneX, sceneY) {
        if (!isFinite(sceneX) || !isFinite(sceneY))
            return false
        const panelPoint = root.mapFromItem(null, sceneX, sceneY)
        if (!isFinite(panelPoint.x) || !isFinite(panelPoint.y))
            return false
        minimizedDragScenePosition = Qt.point(sceneX, sceneY)
        minimizedDragPanelPosition = Qt.point(panelPoint.x, panelPoint.y)
        return true
    }

    function minimizedPrimaryOfPanelPosition() {
        return vertical ? minimizedDragPanelPosition.y : minimizedDragPanelPosition.x
    }

    function minimizedIndexForWindow(windowId) {
        // Read the entries themselves: minimizedCount can still hold the old
        // length while a change handler runs.
        const entries = minimizedEntries || []
        for (var index = 0; index < entries.length; ++index) {
            if (entries[index] && entries[index].windowId === windowId)
                return index
        }
        return -1
    }

    function beginMinimizedReorder(windowId, sceneX, sceneY) {
        if (isReordering() || !recordMinimizedDragPointer(sceneX, sceneY))
            return false
        const source = minimizedIndexForWindow(windowId)
        const sourceItem = source >= 0 ? minimizedRepeater.itemAt(source) : null
        if (!sourceItem)
            return false
        minimizedDragWindowId = windowId
        minimizedDragSourceIndex = source
        minimizedDragTargetIndex = source
        minimizedDragPointerOriginPrimary = minimizedPrimaryOfPanelPosition()
        minimizedDragPointerOriginScene = Qt.point(sceneX, sceneY)
        minimizedGhostGrip = minimizedGripFor(sourceItem.windowTile, sceneX, sceneY)
        minimizedDragOriginCenterRelativeX = delegateRestingCenterInPanel(sourceItem)
            - primaryExtent() / 2
        minimizedDragCenterRelativeX = minimizedDragOriginCenterRelativeX
        updateHoverEffect()
        return true
    }

    function updateMinimizedReorder(windowId, sceneX, sceneY) {
        if (windowId !== minimizedDragWindowId || !recordMinimizedDragPointer(sceneX, sceneY))
            return
        updatePointerFromScene(sceneX, sceneY)
        // Primary axis only: the tile follows the pointer along the dock and its
        // neighbours shift by one slot pitch.
        const unclamped = minimizedDragOriginCenterRelativeX
            + minimizedPrimaryOfPanelPosition() - minimizedDragPointerOriginPrimary
        const firstItem = minimizedRepeater.itemAt(0)
        const lastItem = minimizedRepeater.itemAt(minimizedRepeater.count - 1)
        if (firstItem && lastItem) {
            const firstCenterRelative = delegateRestingCenterInPanel(firstItem)
                - primaryExtent() / 2
            const lastCenterRelative = firstCenterRelative
                + (minimizedRepeater.count - 1) * root.slotPitch
            // The tile stays within the minimized windows: it cannot leave the
            // Dock sideways, and a lone window has no slot to move to.
            minimizedDragCenterRelativeX = Math.max(firstCenterRelative,
                                                    Math.min(lastCenterRelative, unclamped))
            minimizedDragTargetIndex = Math.max(0, Math.min(minimizedCount - 1,
                Math.round((minimizedDragCenterRelativeX - firstCenterRelative)
                           / Math.max(1, root.slotPitch))))
        } else {
            minimizedDragCenterRelativeX = minimizedDragOriginCenterRelativeX
        }
        // Cross-axis: pulling away from the Dock tears the window out.
        const away = minimizedAwayDistance()
        if (!minimizedTearOut && away > tearOutThreshold)
            beginMinimizedTearOut()
        else if (minimizedTearOut && away < tearOutThreshold / 2)
            endMinimizedTearOut()
        if (minimizedTearOut) {
            // Torn out, the window no longer belongs to a slot.
            minimizedDragTargetIndex = minimizedDragSourceIndex
            updateMinimizedGhost()
        }
        updateHoverEffect()
    }

    // How far the pointer has moved from the press toward the desktop.
    function minimizedAwayDistance() {
        const dx = minimizedDragScenePosition.x - minimizedDragPointerOriginScene.x
        const dy = minimizedDragScenePosition.y - minimizedDragPointerOriginScene.y
        if (DockController.position === "left")
            return dx
        if (DockController.position === "right")
            return -dx
        return -dy
    }

    // Where the pointer grips the window image, as fractions of its size.
    function minimizedGripFor(windowTile, sceneX, sceneY) {
        if (!windowTile)
            return Qt.point(0.5, 0.5)
        const paintedWidth = Math.max(1, windowTile.paintedWidth || windowTile.width)
        const paintedHeight = Math.max(1, windowTile.paintedHeight || windowTile.height)
        const local = windowTile.mapFromItem(null, sceneX, sceneY)
        const gripX = (local.x - (windowTile.width - paintedWidth) / 2) / paintedWidth
        const gripY = (local.y - (windowTile.height - paintedHeight) / 2) / paintedHeight
        return Qt.point(isFinite(gripX) ? Math.max(0, Math.min(1, gripX)) : 0.5,
                        isFinite(gripY) ? Math.max(0, Math.min(1, gripY)) : 0.5)
    }

    // Dock window coordinates translate into output-local ones by a constant.
    function windowToOutputOffset() {
        const mapped = dockSurfaceGeometry.outputLocalDelegateRect(
            outputWidth, outputHeight, surfaceWidth, surfaceHeight,
            DockController.position, DockController.layerShellEdgeMargin,
            Qt.rect(0, 0, 100, 100))
        return Qt.point(mapped.x, mapped.y)
    }

    function beginMinimizedTearOut() {
        const sourceItem = minimizedRepeater.itemAt(minimizedDragSourceIndex)
        const service = dockWindowPreviewService
        if (!sourceItem || !service || !dockWindowPreviewSurface || !dockSurfaceGeometry)
            return false
        const thumbnail = service.imageUrl(minimizedDragWindowId)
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
        minimizedGhostTileRect = Qt.rect(topLeft.x + offset.x, topLeft.y + offset.y,
                                         Math.max(1, bottomRight.x - topLeft.x),
                                         Math.max(1, bottomRight.y - topLeft.y))
        var windowSize = service.windowSize(minimizedDragWindowId)
        if (!windowSize || windowSize.width <= 0 || windowSize.height <= 0) {
            // An older compositor does not report the size: assume a window
            // filling most of the output with the thumbnail's aspect.
            const image = service.imageSize(minimizedDragWindowId)
            const aspect = image.width > 0 && image.height > 0 ? image.width / image.height : 1.6
            const fitWidth = Math.min(outputWidth * 0.6, outputHeight * 0.6 * aspect)
            windowSize = Qt.size(fitWidth, fitWidth / aspect)
        }
        minimizedGhostWindowSize = Qt.size(windowSize.width, windowSize.height)
        minimizedReturningWindowId = ""
        if (dockTooltipSurface)
            dockTooltipSurface.hideTooltip()
        dockWindowPreviewSurface.showGhost(minimizedDragWindowId, thumbnail,
                                           outputWidth, outputHeight,
                                           outputOriginX, outputOriginY)
        minimizedTearOut = true
        return true
    }

    // Pulled back into the Dock: the ghost shrinks into the tile's slot and
    // the tile reappears once it has landed.
    function endMinimizedTearOut() {
        if (!minimizedTearOut)
            return
        minimizedTearOut = false
        retractMinimizedGhost(minimizedDragWindowId)
    }

    function retractMinimizedGhost(windowId) {
        const surface = dockWindowPreviewSurface
        if (!surface || !surface.ghostVisible)
            return
        const tileRect = currentMinimizedTileRect(windowId) || minimizedGhostTileRect
        minimizedReturningWindowId = windowId
        surface.animateGhost(tileRect.x, tileRect.y, tileRect.width, tileRect.height,
                             minimizedGhostRadius(0), 0, animationDuration(200), function() {
            surface.hideGhost()
            if (root.minimizedReturningWindowId === windowId)
                root.minimizedReturningWindowId = ""
        })
    }

    // The tile image's rect in output coordinates, at rest in its slot.
    function currentMinimizedTileRect(windowId) {
        const index = minimizedIndexForWindow(windowId)
        const item = index >= 0 ? minimizedRepeater.itemAt(index) : null
        const windowTile = item ? item.windowTile : null
        if (!windowTile || !dockSurfaceGeometry)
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
    function minimizedGhostRect(progress) {
        const tileRect = minimizedGhostTileRect
        const windowSize = minimizedGhostWindowSize
        const width = tileRect.width + (windowSize.width - tileRect.width) * progress
        const height = tileRect.height + (windowSize.height - tileRect.height) * progress
        const offset = windowToOutputOffset()
        const pointerX = minimizedDragScenePosition.x + offset.x
        const pointerY = minimizedDragScenePosition.y + offset.y
        return Qt.rect(pointerX - minimizedGhostGrip.x * width,
                       pointerY - minimizedGhostGrip.y * height, width, height)
    }

    function minimizedGhostRadius(progress) {
        const tileRect = minimizedGhostTileRect
        const tileRadius = Math.max(3, Math.round(Math.min(tileRect.width, tileRect.height) * 0.08))
        return tileRadius + (tearOutWindowRadius - tileRadius) * progress
    }

    // How far through the growth distance the pointer is, linearly.
    function minimizedGhostPull() {
        return Math.max(0, Math.min(1,
            (minimizedAwayDistance() - tearOutThreshold) / tearOutGrowDistance))
    }

    function minimizedGhostProgress() {
        return 1 - Math.pow(1 - minimizedGhostPull(), 3)
    }

    function updateMinimizedGhost() {
        if (!dockWindowPreviewSurface)
            return
        const progress = minimizedGhostProgress()
        const rect = minimizedGhostRect(progress)
        dockWindowPreviewSurface.moveGhost(rect.x, rect.y, rect.width, rect.height,
                                           minimizedGhostRadius(progress), progress)
    }

    // Grows the ghost to the window's size where it was dropped, then has the
    // compositor restore the window exactly underneath before the ghost fades.
    function dropMinimizedTearOut(windowId) {
        const index = minimizedIndexForWindow(windowId)
        const entry = index >= 0 ? minimizedEntries[index] : null
        const surface = dockWindowPreviewSurface
        // Let go barely out of the Dock: it slides back instead of opening a
        // window right on top of the Dock.
        if (!entry || !surface || minimizedGhostPull() < 0.3) {
            retractMinimizedGhost(windowId)
            return
        }
        const full = minimizedGhostRect(1)
        // Keep the title bar reachable on the output.
        const x = Math.max(80 - full.width, Math.min(outputWidth - 80, full.x))
        const y = Math.max(0, Math.min(outputHeight - 48, full.y))
        const taskKey = entry.taskKey
        const originX = outputOriginX
        const originY = outputOriginY
        minimizedRestoringWindowId = windowId
        minimizedRestoreTimeout.restart()
        surface.animateGhost(x, y, full.width, full.height, tearOutWindowRadius, 1,
                             animationDuration(190), function() {
            const restored = DockController.restoreMinimizedWindowAt(
                taskKey, windowId, Math.round(x) + originX, Math.round(y) + originY)
            surface.releaseGhost(restored ? 90 : 0)
            if (!restored)
                root.minimizedRestoringWindowId = ""
        })
    }

    function cancelMinimizedTearOut() {
        if (!minimizedTearOut)
            return
        retractMinimizedGhost(minimizedDragWindowId)
    }

    function finishMinimizedReorder(windowId) {
        if (windowId !== minimizedDragWindowId)
            return
        if (minimizedTearOut) {
            dropMinimizedTearOut(windowId)
            minimizedDragTargetIndex = minimizedDragSourceIndex
        }
        // Commit on the next turn. The move rebuilds the minimized repeater, and
        // the handler reporting this release belongs to one of its delegates.
        Qt.callLater(root.commitMinimizedReorder, windowId)
    }

    function commitMinimizedReorder(windowId) {
        if (windowId !== minimizedDragWindowId)
            return
        const target = minimizedDragTargetIndex
        if (target >= 0 && target !== minimizedDragSourceIndex)
            DockController.moveMinimizedWindow(windowId, target)
        clearMinimizedReorder()
    }

    function cancelMinimizedReorder(windowId) {
        if (windowId !== minimizedDragWindowId)
            return
        cancelMinimizedTearOut()
        clearMinimizedReorder()
    }

    function clearMinimizedReorder() {
        minimizedDragWindowId = ""
        minimizedDragSourceIndex = -1
        minimizedDragTargetIndex = -1
        minimizedDragPointerOriginPrimary = 0
        minimizedDragOriginCenterRelativeX = 0
        minimizedDragCenterRelativeX = 0
        minimizedTearOut = false
        updateHoverEffect()
    }

    Timer {
        id: minimizedRestoreTimeout
        interval: 1500
        onTriggered: root.minimizedRestoringWindowId = ""
    }

    // --- Minimize slots -------------------------------------------------------
    property var slotsTilesMode: null
    readonly property bool runtimeKnownNow: DockController.runtimeKnown
    onTilesEnabledChanged: root.reconcileSlots()
    // Windows already minimized when the Dock starts, reconnects or switches
    // tile mode appear in place; only later arrivals animate.
    onRuntimeKnownNowChanged: {
        root.arrivalsArmed = false
        arrivalArmTimer.restart()
    }

    Timer {
        id: arrivalArmTimer
        interval: 600
        repeat: false
        onTriggered: root.arrivalsArmed = true
    }

    // Minimize to application: a window newly minimized into an app icon makes
    // that icon pop once the Genie has landed. Tile mode and windows already
    // minimized at start (or before the Dock is armed) stay silent.
    property var absorbSeen: ({})
    readonly property var allMinimizedEntries: DockController.minimizedWindowEntries
    function noteAbsorbedWindows() {
        const entries = root.allMinimizedEntries || []
        var seen = ({})
        for (var index = 0; index < entries.length; ++index) {
            const entry = entries[index]
            seen[entry.windowId] = true
            if (root.absorbSeen[entry.windowId] !== undefined || root.tilesEnabled
                    || !root.arrivalsArmed || !root.animationsOn())
                continue
            for (var item = 0; item < appRepeater.count; ++item) {
                const appItem = appRepeater.itemAt(item)
                if (appItem && appItem.taskKey === entry.taskKey) {
                    const lead = root.genieDuration(root.tileHandoffLeadBaseMs)
                    appItem.absorbMinimizedWindow(Math.max(0, root.genieLandingMs - lead))
                    break
                }
            }
        }
        root.absorbSeen = seen
    }
    onAllMinimizedEntriesChanged: root.noteAbsorbedWindows()
    function animationsOn() { return DockController.animationsEnabled }

    // The moment a window's slot started opening, or 0 for one that appears
    // in place. Registered once, by whichever of the reconcile or the tile
    // delegate gets there first.
    function noteArrival(windowId) {
        if (root.arrivalStarts[windowId] === undefined)
            root.arrivalStarts[windowId] = root.arrivalsArmed
                && root.animationDuration(root.slotOpenBaseMs) > 0 ? Date.now() : 0
        return root.arrivalStarts[windowId]
    }

    function setSlotGrowth(windowId, value) {
        if (root.slotGrowth[windowId] === value)
            return
        var next = Object.assign({}, root.slotGrowth)
        next[windowId] = value
        root.slotGrowth = next
    }

    // Brings the slot bookkeeping in line with the minimized entries: new
    // windows get a closed slot to open, departed ones a slot to collapse.
    function reconcileSlots() {
        if (root.slotsTilesMode !== null && root.slotsTilesMode !== root.tilesEnabled) {
            root.arrivalsArmed = false
            arrivalArmTimer.restart()
        }
        root.slotsTilesMode = root.tilesEnabled

        const entries = root.minimizedEntries || []
        var live = ({})
        var ids = []
        for (var index = 0; index < entries.length; ++index) {
            ids.push(entries[index].windowId)
            live[entries[index].windowId] = true
        }
        var order = ids.slice()
        var growth = Object.assign({}, root.slotGrowth)
        var starts = root.arrivalStarts
        var collapsing = []
        const previous = root.slotOrder
        for (var k = 0; k < previous.length; ++k) {
            const id = previous[k]
            if (live[id])
                continue
            delete starts[id]
            if ((growth[id] === undefined ? 0 : growth[id]) <= 0.001) {
                delete growth[id]
                continue
            }
            // A departed window's slot closes where it was.
            var at = 0
            for (var j = k - 1; j >= 0; --j) {
                const found = order.indexOf(previous[j])
                if (found >= 0) {
                    at = found + 1
                    break
                }
            }
            order.splice(at, 0, id)
            collapsing.push(id)
        }
        for (var n = 0; n < ids.length; ++n) {
            if (growth[ids[n]] === undefined)
                growth[ids[n]] = root.noteArrival(ids[n]) === 0 ? 1 : 0
        }
        for (const key in growth) {
            if (order.indexOf(key) < 0)
                delete growth[key]
        }
        root.slotGrowth = growth
        root.slotOrder = order
        root.collapsingIds = collapsing
    }

    function dropCollapsedSlot(windowId) {
        if (root.minimizedIndexForWindow(windowId) >= 0)
            return
        var growth = Object.assign({}, root.slotGrowth)
        delete growth[windowId]
        root.slotGrowth = growth
        root.slotOrder = root.slotOrder.filter(function(id) { return id !== windowId })
        root.collapsingIds = root.collapsingIds.filter(function(id) { return id !== windowId })
    }

    // Closes the slot of a window that left: shrinks it from where it is.
    Repeater {
        model: root.collapsingIds
        delegate: Item {
            id: collapser
            required property string modelData
            property real progress: 1
            onProgressChanged: root.setSlotGrowth(modelData, progress)
            // A restored window leaves through the Genie, which starts in this
            // very slot: keep the slot open until the window's near edge has
            // left the Dock (45 % of the Genie), then close it.
            SequentialAnimation {
                id: collapse
                PauseAnimation { id: collapseHold }
                NumberAnimation {
                    id: collapseShrink
                    target: collapser
                    property: "progress"
                    to: 0
                    easing.type: Easing.OutCubic
                }
                onFinished: root.dropCollapsedSlot(collapser.modelData)
            }
            Component.onCompleted: {
                const start = root.slotGrowth[modelData] === undefined ? 0 : root.slotGrowth[modelData]
                const duration = root.animationDuration(root.slotCloseBaseMs)
                if (duration <= 0 || start <= 0.001) {
                    Qt.callLater(root.dropCollapsedSlot, modelData)
                    return
                }
                progress = start
                collapseHold.duration = Math.round(root.genieRestoreMs * root.slotRestoreHoldShare)
                collapseShrink.duration = Math.max(1, Math.round(duration * start))
                collapse.start()
            }
        }
    }

    onMinimizedEntriesChanged: {
        root.reconcileSlots()
        if (minimizedRestoringWindowId.length > 0
                && minimizedIndexForWindow(minimizedRestoringWindowId) < 0) {
            minimizedRestoringWindowId = ""
            minimizedRestoreTimeout.stop()
        }
    }

    Component.onCompleted: {
        root.noteAbsorbedWindows()
        root.reconcileSlots()
        arrivalArmTimer.start()
        Qt.callLater(function() { root.appsPopulated = true })
        updateHoverEffect()
        scheduleInputRegionUpdate()
        reconcileWindowPreviewCache()
    }
    onWidthChanged: {
        updateHoverEffect()
        scheduleMinimizeAnchorPublication()
    }
    onHeightChanged: {
        updateHoverEffect()
        scheduleMinimizeAnchorPublication()
    }
    onConfiguredHoverEffectChanged: updateHoverEffect()
}
