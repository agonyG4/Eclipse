pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Effects
import Astrea.Shared as Shared
import "DockPanelLayout.js" as DockLayout

Item {
    id: root

    Shared.ShellMaterialTheme {
        typographySurface: "dock"
        id: shellMaterial
    }
    readonly property real dockRadius: shellMaterial.tokens.value("dockRadius", DockController.cornerRadius)
    readonly property bool lightMaterial: shellMaterial.isLight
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
    readonly property var minimizedEntriesById: DockLayout.entriesByWindowId(minimizedEntries)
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
    readonly property real groupGap: 20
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
    readonly property alias slotGrowth: slotLayout.slotGrowth
    readonly property alias slotOrder: slotLayout.slotOrder
    readonly property alias minimizedSlots: slotLayout
    property alias arrivalsArmed: slotLayout.arrivalsArmed
    property bool appsPopulated: false
    property real trashProgress: trashActive ? 1 : 0
    Behavior on trashProgress {
        NumberAnimation { duration: root.animationDuration(220); easing.type: Easing.OutCubic }
    }

    readonly property var trailingNow: DockLayout.layoutTrailing(
        slotOrder, slotGrowth, trashProgress, cellExtent, DockController.itemSpacing)
    readonly property real trailingGapNow: groupGap * Math.min(1, trailingNow.slots)
    readonly property real trailingPrimaryNow: trailingGapNow + trailingNow.extent
    readonly property var trailingFinal: DockLayout.finalTrailing(
        minimizedCount, trashActive ? 1 : 0, cellExtent, DockController.itemSpacing, groupGap)
    readonly property int trailingPrimaryExtent: Math.ceil(trailingFinal.gap + trailingFinal.extent)

    function translated(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    readonly property bool showStartButton: DockController.startMenuStyle === "windows10"
        || DockController.startMenuStyle === "windows11"
    readonly property rect startBarRect: startOutputRect(Qt.rect(
        chromeRestX, chromeRestY, dockChrome.width, dockChrome.height))
    function startButtonRect() {
        return startOutputRect(Qt.rect(chromeRestX + appRow.x, chromeRestY + appRow.y,
            startButton.width, startButton.height))
    }

    function startOutputRect(rect) {
        if (!showStartButton || !dockSurfaceGeometry || outputWidth <= 1 || outputHeight <= 1)
            return Qt.rect(0, 0, 0, 0)
        return dockSurfaceGeometry.outputLocalDelegateRect(outputWidth, outputHeight,
            Math.round(width), Math.round(height), DockController.position,
            DockController.layerShellEdgeMargin, rect)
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
    // Launch bounce height matches DockAppDelegate.bounceHeight. The pointer
    // can rest on a bouncing icon, so the hop rides on the magnified icon.
    readonly property real bounceHeadroom: Math.max(0,
        DockController.iconSize * (Math.max(1, DockController.magnificationScale) - 1)
        + Math.round(DockController.iconSize * 0.42) - iconRestingTop)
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
    property alias previewHovered: hoverPresentation.previewHovered
    property alias previewTaskKey: hoverPresentation.previewTaskKey
    property string pointerTargetTaskKey: ""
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
    readonly property alias minimizedTearOut: tearOut.active
    readonly property alias minimizedRestoringWindowId: tearOut.restoringWindowId
    readonly property alias minimizedReturningWindowId: tearOut.returningWindowId
    // Both values are relative to the panel center on the primary axis. This
    // keeps the drag coordinate invariant while the visual chrome changes.
    property real dragOriginCenterRelativeX: 0
    property real dragCenterRelativeX: 0
    property var magnificationScales: []
    property real magnificationExtraPrimary: 0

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

    onPointerInsideChanged: hoverPresentation.schedule()
    onPointerTargetTaskKeyChanged: hoverPresentation.schedule()
    onDraggedDesktopFileNameChanged: hoverPresentation.schedule()
    onMinimizedDragWindowIdChanged: hoverPresentation.schedule()

    DockHoverPresentation {
        id: hoverPresentation
        controller: DockController
        tooltipSurface: root.dockTooltipSurface
        previewSurface: root.dockWindowPreviewSurface
        previewService: root.dockWindowPreviewService
        isTooltipEligible: root.isTooltipEligible
        pointerInside: root.pointerInside
        targetKey: root.pointerTargetTaskKey
        minimizedPreviewEntries: root.minimizedPreviewEntries
        apps: appRepeater
        minimizedWindows: minimizedRepeater
        trash: trashDelegate
        trashLabel: root.trashLabel
        trashActive: root.trashActive
        panel: root
        geometryAvailable: !!root.dockSurfaceGeometry
        outputRegionFor: root.tooltipOutputRegion
        outputWidth: root.outputWidth
        outputHeight: root.outputHeight
        outputOriginX: root.outputOriginX
        outputOriginY: root.outputOriginY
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

    readonly property real shadowReach: Math.round(appRow.slotExtent * 0.8)

    DockChromeShadow {
        chrome: dockChrome
        reach: root.shadowReach
        lightMaterial: root.lightMaterial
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
            readonly property real startExtent: root.showStartButton
                ? slotExtent + (appRepeater.count > 0 ? spacing : 0) : 0
            readonly property real primaryTotal: startExtent + (appRepeater.count > 0
                ? appRepeater.count * slotExtent + (appRepeater.count - 1) * spacing
                  + (root.unpinnedSeparatorIndex >= 0 ? separatorGap : 0)
                : 0)
            // Resting start of an app slot along the primary axis.
            function positionFor(index) {
                return startExtent + index * (slotExtent + spacing)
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

            Rectangle {
                id: startButton
                objectName: "dockStartButton"
                visible: root.showStartButton
                width: appRow.slotWidthAnimated
                height: appRow.slotHeightAnimated
                radius: 8
                color: startTap.pressed ? shellMaterial.border : "transparent"

                Image {
                    anchors.centerIn: parent
                    source: root.showStartButton ? "qrc:/qt/qml/Astrea/Shell/Bar/assets/astrea.png" : ""
                    width: DockController.iconSize * 0.72
                    height: width
                    sourceSize: Qt.size(width, height)
                    fillMode: Image.PreserveAspectFit
                }

                Accessible.role: Accessible.Button
                Accessible.name: root.translated("shell.taskbar.start", "Start")
                Accessible.onPressAction: DockController.requestLauncher()

                TapHandler {
                    id: startTap
                    onTapped: DockController.requestLauncher()
                }
            }

            Repeater {
                id: appRepeater
                model: DockController.appModel
                onCountChanged: root.updateHoverEffect()
                onItemAdded: {
                    root.updateHoverEffect()
                    root.scheduleMinimizeAnchorPublication()
                    hoverPresentation.reconcileCache()
                }
                onItemRemoved: function(index, item) {
                    if (item && item.taskKey)
                        DockController.clearMinimizeAnchor(item.taskKey)
                    root.updateHoverEffect()
                    root.scheduleMinimizeAnchorPublication()
                    hoverPresentation.reconcileCache()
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
            color: shellMaterial.separator
            width: root.vertical ? Math.round(DockController.iconSize * 0.75) : 1
            height: root.vertical ? 1 : Math.round(DockController.iconSize * 0.75)
            property real visualOffset: 0
            transform: Translate {
                x: root.vertical ? 0 : pinnedDivider.visualOffset
                y: root.vertical ? pinnedDivider.visualOffset : 0
            }
            Behavior on visualOffset {
                NumberAnimation { duration: root.animationDuration(110); easing.type: Easing.OutCubic }
            }
            readonly property real dividerStart: appRow.startExtent + root.unpinnedSeparatorIndex * (appRow.slotExtent + appRow.spacing)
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
            color: shellMaterial.separator
            width: root.vertical ? Math.round(DockController.iconSize * 0.75) : 1
            height: root.vertical ? 1 : Math.round(DockController.iconSize * 0.75)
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
                model: ListModel { id: minimizedRows }
                onItemAdded: root.updateHoverEffect()
                onItemRemoved: root.updateHoverEffect()

                delegate: DockMinimizedWindowDelegate {
                    required property string windowId
                    modelData: root.minimizedEntriesById[windowId] ?? ({ windowId })
                    dockPanel: root
                    controller: DockController
                }
            }

            DockTrashTile {
                id: trashDelegate
                controller: DockController
                label: root.trashLabel
                lightMaterial: root.lightMaterial
                animationDuration: root.animationDuration
                pointerTarget: root.pointerTargetTaskKey === hoverKey
                visible: root.trashProgress > 0.001
                opacity: root.trashProgress
                width: root.vertical ? DockController.delegateWidth
                                     : root.trashProgress * DockController.delegateWidth
                height: root.vertical ? root.trashProgress * DockController.delegateHeight
                                      : DockController.delegateHeight
                x: root.vertical ? 0 : (root.trailingNow.starts["trash"] || 0)
                y: root.vertical ? (root.trailingNow.starts["trash"] || 0) : 0

                onMagnificationScaleChanged: root.scheduleInputRegionUpdate()
                onVisualOffsetXChanged: root.scheduleInputRegionUpdate()
                onVisualOffsetYChanged: root.scheduleInputRegionUpdate()
                onVisibleChanged: root.scheduleInputRegionUpdate()
                onMenuRequested: function(eventPoint) {
                    if (!root.contextMenuController || !root.dockSurfaceGeometry
                            || !root.isMinimizedPointerTargetAt(eventPoint, trashDelegate.hoverKey))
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
        }
    }

    BackdropEffectRegions {
        id: backdropRegions
        anchors.fill: parent
        enabled: shellMaterial.isFrosted

        analyticCoverage: RoundedBackdropCoverage {
            item: dockChrome
            cornerRadius: dockChrome.radius
        }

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

    DockInputRegion {
        id: pointerRegion
        panel: root
        bridge: root.inputRegionBridge
        position: DockController.position
        revealed: DockController.revealed
        physicalEdgeReveal: DockController.physicalEdgeReveal
        chromeRect: Qt.rect(root.chromeRestX, root.chromeRestY, dockChrome.width, dockChrome.height)
        edgeTarget: edgeRevealTarget
        apps: appRepeater
        minimizedWindows: minimizedRepeater
        trash: trashDelegate
        trashActive: root.trashActive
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
                hoverPresentation.hidePreview()
            }
            root.scheduleInputRegionUpdate()
            Qt.callLater(hoverPresentation.reconcileCache)
            Qt.callLater(root.updateHoverEffect)
            root.scheduleMinimizeAnchorPublication()
            hoverPresentation.schedule()
        }
        function onModelChanged() {
            root.scheduleMinimizeAnchorPublication()
            hoverPresentation.refresh()
            Qt.callLater(hoverPresentation.reconcileCache)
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
        function onVisibleChanged() { hoverPresentation.schedule() }
        function onRevealedChanged() {
            root.updateHoverEffect()
            root.scheduleInputRegionUpdate()
            hoverPresentation.schedule()
        }
        function onSurfacePlacementChanged() {
            root.updateHoverEffect()
            root.scheduleInputRegionUpdate()
            hoverPresentation.schedule()
        }
    }

    Connections {
        target: root.contextMenuController
        function onPresentationChanged() { hoverPresentation.schedule() }
    }

    onOutputKeyChanged: root.scheduleMinimizeAnchorPublication()
    onOutputWidthChanged: {
        root.scheduleMinimizeAnchorPublication()
        hoverPresentation.refresh()
    }
    onOutputHeightChanged: {
        root.scheduleMinimizeAnchorPublication()
        hoverPresentation.refresh()
    }
    onOutputOriginXChanged: root.scheduleMinimizeAnchorPublication()
    onOutputOriginYChanged: root.scheduleMinimizeAnchorPublication()

    function scheduleMinimizeAnchorPublication() {
        Qt.callLater(minimizeAnchors.publishMinimizeAnchors)
    }

    DockMinimizeAnchors {
        id: minimizeAnchors
        panel: root
        controller: DockController
        apps: appRepeater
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
            hoverPresentation.cancelDismissal()
        } else if (previewHovered) {
            hoverPresentation.cancelDismissal()
        } else if (dockWindowPreviewSurface && dockWindowPreviewSurface.previewVisible) {
            hoverPresentation.scheduleDismissal()
        }
        updateHoverEffect()
    }

    function setPreviewHovered(hovered) {
        previewHovered = hovered
        DockController.setPointerInside(pointerInside || previewHovered
            || (dockWindowPreviewSurface && dockWindowPreviewSurface.previewVisible))
        if (hovered) {
            hoverPresentation.cancelDismissal()
        } else if (!pointerInside && dockWindowPreviewSurface
                   && dockWindowPreviewSurface.previewVisible) {
            hoverPresentation.scheduleDismissal()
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
        const interactive = pointerRegion.contains(Qt.point(x, y))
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

    function scheduleInputRegionUpdate() {
        if (inputRegionBridge)
            Qt.callLater(root.updateInputRegion)
    }

    function updateInputRegion() {
        pointerRegion.publish()
    }

    function refreshTooltipAnchor(taskKey) {
        if (taskKey !== pointerTargetTaskKey)
            return
        hoverPresentation.refresh()
    }

    function presentTooltipForCurrentTarget() {
        hoverPresentation.present()
    }

    function tooltipOutputRegion(panelRect) {
        return dockSurfaceGeometry.outputLocalDelegateRect(
            outputWidth, outputHeight, surfaceWidth, surfaceHeight,
            DockController.position, DockController.layerShellEdgeMargin,
            pointerRegion.windowRect(panelRect))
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
        const layout = DockLayout.hoverLayout(count, root.hoverItemAt, root.delegateRestingCenterInPanel, {
            vertical: vertical,
            pointerInside: pointerInside,
            pointer: pointerX,
            halfExtent: primaryExtent() / 2,
            magnificationActive: magnificationActive,
            liftActive: liftActive,
            liftScale: liftScale,
            radius: Math.max(1, DockController.magnificationRadius) * slotPitch,
            maximumScale: Math.max(1, DockController.magnificationScale),
            iconSize: DockController.iconSize
        })

        magnificationScales = layout.scales
        magnificationExtraPrimary = externalDropIndex >= 0 ? slotPitch
            : magnificationActive ? layout.totalExtra : 0
        const targetIndex = magnificationActive ? layout.closestIndex : layout.hoveredIndex
        const targetItem = targetIndex >= 0 ? hoverItemAt(targetIndex) : null
        pointerTargetTaskKey = hoverItemKey(targetItem)
        const liftedItem = liftActive && layout.hoveredIndex >= 0
            ? hoverItemAt(layout.hoveredIndex) : null
        updateDelegateTransforms(layout.totalExtra, slotPitch,
                                 liftedItem ? (liftedItem.hoverKey || liftedItem.objectName) : "",
                                 layout.scales, layout.extras, layout.prefixes)
        scheduleInputRegionUpdate()
        hoverPresentation.refresh()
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
                pointerRegion.windowRect(Qt.rect(0, 0, 1, 1)))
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

    function previewIndexFor(originalIndex) {
        return DockLayout.slotPreviewIndex(originalIndex, draggedSourceIndex, dragTargetIndex)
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
                    tileOffset += (DockLayout.slotPreviewIndex(m, minimizedDragSourceIndex,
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

    function minimizedItemForWindow(windowId) {
        const index = minimizedIndexForWindow(windowId)
        return index >= 0 ? minimizedRepeater.itemAt(index) : null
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
        tearOut.setGrip(sourceItem.windowTile, sceneX, sceneY)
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
        const away = tearOut.awayDistance()
        if (!minimizedTearOut && away > tearOut.tearOutThreshold)
            tearOut.begin(minimizedRepeater.itemAt(minimizedDragSourceIndex), windowId)
        else if (minimizedTearOut && away < tearOut.tearOutThreshold / 2)
            tearOut.end(windowId)
        if (minimizedTearOut) {
            // Torn out, the window no longer belongs to a slot.
            minimizedDragTargetIndex = minimizedDragSourceIndex
            tearOut.moveGhost()
        }
        updateHoverEffect()
    }

    // Dock window coordinates translate into output-local ones by a constant.
    function windowToOutputOffset() {
        const mapped = dockSurfaceGeometry.outputLocalDelegateRect(
            outputWidth, outputHeight, surfaceWidth, surfaceHeight,
            DockController.position, DockController.layerShellEdgeMargin,
            Qt.rect(0, 0, 100, 100))
        return Qt.point(mapped.x, mapped.y)
    }

    function finishMinimizedReorder(windowId) {
        if (windowId !== minimizedDragWindowId)
            return
        if (minimizedTearOut) {
            const index = minimizedIndexForWindow(windowId)
            tearOut.drop(windowId, index >= 0 ? minimizedEntries[index] : null)
            minimizedDragTargetIndex = minimizedDragSourceIndex
        }
        // Let the drag handler finish releasing its grab before moving the tile.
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
        tearOut.cancel(windowId)
        clearMinimizedReorder()
    }

    function clearMinimizedReorder() {
        minimizedDragWindowId = ""
        minimizedDragSourceIndex = -1
        minimizedDragTargetIndex = -1
        minimizedDragPointerOriginPrimary = 0
        minimizedDragOriginCenterRelativeX = 0
        minimizedDragCenterRelativeX = 0
        tearOut.active = false
        updateHoverEffect()
    }

    DockMinimizedTearOut {
        id: tearOut
        controller: DockController
        previewService: root.dockWindowPreviewService
        previewSurface: root.dockWindowPreviewSurface
        tooltipSurface: root.dockTooltipSurface
        geometryAvailable: !!root.dockSurfaceGeometry
        outputWidth: root.outputWidth
        outputHeight: root.outputHeight
        outputOriginX: root.outputOriginX
        outputOriginY: root.outputOriginY
        scenePosition: root.minimizedDragScenePosition
        pointerOrigin: root.minimizedDragPointerOriginScene
        windowToOutputOffset: root.windowToOutputOffset
        animationDuration: root.animationDuration
        itemForWindow: root.minimizedItemForWindow
    }

    // --- Minimize slots -------------------------------------------------------
    DockMinimizedSlots {
        id: slotLayout
        entries: root.minimizedEntries
        animationDuration: root.animationDuration
        genieRestoreMs: root.genieRestoreMs
    }

    readonly property bool runtimeKnownNow: DockController.runtimeKnown
    onTilesEnabledChanged: slotLayout.reconcileSlots(minimizedEntries, tilesEnabled)
    // Windows already minimized when the Dock starts, reconnects or switches
    // tile mode appear in place; only later arrivals animate.
    onRuntimeKnownNowChanged: {
        slotLayout.armArrivals()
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
                    || !slotLayout.arrivalsArmed || !root.animationsOn())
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

    onMinimizedEntriesChanged: {
        if (DockLayout.windowRowsMatch(minimizedRows, minimizedEntries))
            return
        slotLayout.reconcileSlots(minimizedEntries, tilesEnabled)
        DockLayout.updateWindowRows(minimizedRows, minimizedEntries)
        if (minimizedRestoringWindowId.length > 0
                && minimizedIndexForWindow(minimizedRestoringWindowId) < 0) {
            tearOut.clearRestoringWindow()
        }
    }

    Component.onCompleted: {
        root.noteAbsorbedWindows()
        slotLayout.reconcileSlots(minimizedEntries, tilesEnabled)
        DockLayout.updateWindowRows(minimizedRows, minimizedEntries)
        slotLayout.armArrivals()
        Qt.callLater(function() {
            if (root)
                root.appsPopulated = true
        })
        updateHoverEffect()
        scheduleInputRegionUpdate()
        hoverPresentation.reconcileCache()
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
