pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Effects
import Astrea.Shared as Shared

// Full-width bottom taskbar (Dock style "taskbar"): a Start button and the
// app buttons centred, the clock on the right. It shares DockController's
// app model, launching, pinning and context menus with the Dock.
Item {
    id: root

    Shared.ShellMaterialTheme {
        id: shellMaterial
        typographySurface: "dock"
    }

    property var contextMenuController: null
    property var dockSurfaceGeometry: null
    property var inputRegionBridge: null
    property var dockTooltipSurface: null
    property var dockWindowPreviewSurface: null
    property var dockWindowPreviewService: null
    property string outputKey: ""
    property int outputWidth: 1
    property int outputHeight: 1
    property int outputOriginX: 0
    property int outputOriginY: 0
    // The output's top-bar popup controller, for the status icons.
    property var barPopupController: null
    readonly property bool barEditing: typeof BarController !== "undefined" && BarController
        && BarController.menuBarEditing

    readonly property int barHeight: DockController.taskbarHeight
    // Icon size and bar height are set apart; an icon never outgrows its bar.
    readonly property int iconSize: Math.min(DockController.taskbarIconSize, barHeight - 12)
    readonly property int buttonSize: Math.min(barHeight - 4, iconSize + 16)
    property string previousAlignment: ""
    readonly property int buttonSpacing: 4
    readonly property int surfaceWidth: Math.max(1, outputWidth)
    readonly property int surfaceHeight: barHeight
    // A hidden taskbar slides below the screen edge.
    readonly property real revealOffset: DockController.revealed ? 0 : barHeight
    readonly property bool lightMaterial: shellMaterial.isLight
    readonly property color plateHover: lightMaterial ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.07)
    readonly property color plateActive: lightMaterial ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.10)
    readonly property color plateBorder: lightMaterial ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color accent: shellMaterial.iconAccent

    width: surfaceWidth
    height: surfaceHeight

    function translated(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    function animationDuration(base) {
        if (!DockController.animationsEnabled)
            return 0
        return Math.round(base / Math.max(0.25, DockController.animationSpeed))
    }

    property string draggedTaskKey: ""
    property int dragSourceIndex: -1
    property int dragTargetIndex: -1
    property real dragTranslation: 0
    // After a committed drop the dragged button starts from where it was let
    // go and glides into its slot; every other button is already in place.
    property string settleKey: ""
    property real settleOffset: 0
    property bool cancelling: false

    function beginReorder(button) {
        if (root.draggedTaskKey !== "")
            return
        root.dismissHover()
        root.hoveredButton = null
        root.draggedTaskKey = button.taskKey
        root.dragSourceIndex = button.index
        root.dragTargetIndex = button.index
        root.dragTranslation = 0
    }

    function updateReorder(translation) {
        root.dragTranslation = translation
        const slot = root.dragSourceIndex + Math.round(translation / (root.buttonSize + root.buttonSpacing))
        const last = root.dragSourceIndex < DockController.appModel.pinnedRowCount
            ? DockController.appModel.pinnedRowCount - 1 : appRepeater.count - 1
        root.dragTargetIndex = Math.max(0, Math.min(last, slot))
    }

    function reorderOffset(index) {
        if (root.draggedTaskKey === "")
            return 0
        if (index === root.dragSourceIndex)
            return root.dragTranslation
        const pitch = root.buttonSize + root.buttonSpacing
        if (index > root.dragSourceIndex && index <= root.dragTargetIndex)
            return -pitch
        if (index < root.dragSourceIndex && index >= root.dragTargetIndex)
            return pitch
        return 0
    }

    function dragStillValid() {
        const item = appRepeater.itemAt(root.dragSourceIndex)
        return !!item && item.taskKey === root.draggedTaskKey
    }

    function finishReorder(commit) {
        const key = root.draggedTaskKey
        const target = root.dragTargetIndex
        const source = root.dragSourceIndex
        const pitch = root.buttonSize + root.buttonSpacing
        const translation = root.dragTranslation
        root.draggedTaskKey = ""
        root.dragSourceIndex = -1
        root.dragTargetIndex = -1
        root.dragTranslation = 0
        if (commit && key !== "" && source !== target) {
            root.settleKey = key
            root.settleOffset = translation - (target - source) * pitch
            DockController.moveTask(key, target)
            Qt.callLater(function() { root.settleOffset = 0 })
            settleTimer.restart()
        } else if (key !== "") {
            // Cancelled or dropped in place: everything glides back.
            root.cancelling = true
            settleTimer.restart()
        }
    }

    Timer {
        id: settleTimer
        interval: 300
        onTriggered: {
            root.settleKey = ""
            root.cancelling = false
        }
    }

    function openBarMenu(anchorX) {
        if (!root.barPopupController)
            return
        root.dismissHover()
        root.barPopupController.setBottomInset(root.barHeight)
        root.barPopupController.openBarContextMenu(Math.round(anchorX))
    }

    // Output-local rect of an item, for context menus.
    function startButtonRect() { return outputRect(startButton) }
    readonly property rect startBarRect: Qt.rect(0, outputHeight - barHeight, outputWidth, barHeight)

    function outputRect(item) {
        const topLeft = item.mapToItem(root, 0, 0)
        return Qt.rect(Math.round(topLeft.x),
                       Math.round(root.outputHeight - root.height + topLeft.y),
                       Math.round(item.width), Math.round(item.height))
    }

    function publishMinimizeAnchors() {
        if (root.outputKey === "")
            return
        for (var i = 0; i < appRepeater.count; ++i) {
            const item = appRepeater.itemAt(i)
            if (!item)
                continue
            const local = root.outputRect(item.iconItem)
            DockController.setMinimizeAnchor(item.taskKey,
                Qt.rect(local.x + root.outputOriginX, local.y + root.outputOriginY,
                        local.width, local.height))
        }
    }

    // Hover: a running app shows its window thumbnails, anything else a
    // tooltip with its name. hoveredButton is the button under the pointer.
    property Item hoveredButton: null
    property bool previewHovered: false
    property string previewTaskKey: ""

    function setButtonHovered(button, hovered) {
        if (root.draggedTaskKey !== "")
            return
        if (hovered) {
            root.hoveredButton = button
            previewDismissDelay.stop()
            // Moving between buttons swaps the popup at once, like Windows.
            const popupOpen = (root.dockTooltipSurface && root.dockTooltipSurface.tooltipVisible)
                || (root.dockWindowPreviewSurface && root.dockWindowPreviewSurface.previewVisible)
            if (popupOpen)
                root.presentHover()
            else
                hoverDelay.restart()
        } else if (root.hoveredButton === button) {
            root.hoveredButton = null
            hoverDelay.stop()
            if (root.dockTooltipSurface)
                root.dockTooltipSurface.hideTooltip()
            previewDismissDelay.restart()
        }
    }

    function dismissHover() {
        hoverDelay.stop()
        previewDismissDelay.stop()
        if (root.dockTooltipSurface)
            root.dockTooltipSurface.hideTooltip()
        if (root.dockWindowPreviewSurface)
            root.dockWindowPreviewSurface.hidePreview()
        root.previewTaskKey = ""
    }

    function presentHover() {
        const button = root.hoveredButton
        if (!button || !DockController.revealed) {
            root.dismissHover()
            return
        }
        const rect = root.outputRect(button)
        const windows = button.taskKey ? DockController.windowPreviewEntries(button.taskKey) : []
        if (DockController.windowPreviewsEnabled && windows.length >= 1
                && root.dockWindowPreviewSurface) {
            if (root.dockTooltipSurface)
                root.dockTooltipSurface.hideTooltip()
            root.previewTaskKey = button.taskKey
            root.dockWindowPreviewSurface.showPreview(button.taskKey, windows, rect, "bottom",
                root.outputWidth, root.outputHeight, root.outputOriginX, root.outputOriginY)
            return
        }
        if (root.dockWindowPreviewSurface)
            root.dockWindowPreviewSurface.hidePreview()
        root.previewTaskKey = ""
        if (root.dockTooltipSurface && button.tooltipText)
            root.dockTooltipSurface.showTooltip(button.tooltipText, rect, "bottom")
    }

    // Called by the preview surface while the pointer is over the thumbnails.
    function setPreviewHovered(hovered) {
        root.previewHovered = hovered
        DockController.setPointerInside(barHover.hovered || hovered)
        if (hovered)
            previewDismissDelay.stop()
        else if (!root.hoveredButton)
            previewDismissDelay.restart()
    }

    function reconcileWindowPreviewCache() {
        if (!root.dockWindowPreviewService)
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
        root.dockWindowPreviewService.reconcileLiveWindowIds(ids)
        if (root.previewTaskKey !== "" && root.dockWindowPreviewSurface
                && root.dockWindowPreviewSurface.previewVisible) {
            const live = DockController.windowPreviewEntries(root.previewTaskKey)
            if (!DockController.windowPreviewsEnabled || live.length < 1)
                root.dismissHover()
            else
                root.dockWindowPreviewSurface.showPreview(root.previewTaskKey, live,
                    root.dockWindowPreviewSurface.anchorRect, "bottom", root.outputWidth,
                    root.outputHeight, root.outputOriginX, root.outputOriginY)
        }
    }

    Timer {
        id: hoverDelay
        interval: 400
        onTriggered: root.presentHover()
    }

    Timer {
        id: previewDismissDelay
        interval: 220
        onTriggered: {
            if (root.hoveredButton || root.previewHovered)
                return
            root.dismissHover()
            DockController.setPointerInside(barHover.hovered)
        }
    }

    Component.onDestruction: dismissHover()

    function scheduleRefresh() {
        Qt.callLater(root.syncStatusArea)
        Qt.callLater(root.updateInputRegion)
        Qt.callLater(root.publishMinimizeAnchors)
    }

    function updateInputRegion() {
        if (!inputRegionBridge)
            return
        if (!DockController.revealed) {
            // A thin strip on the edge brings an auto-hidden taskbar back.
            inputRegionBridge.update(DockController.physicalEdgeReveal
                                     ? Qt.rect(0, root.height - 4, root.width, 4) : Qt.rect(),
                                     [], 0)
            return
        }
        inputRegionBridge.update(Qt.rect(0, 0, root.width, root.height), [], 0)
    }

    onWidthChanged: scheduleRefresh()
    onHeightChanged: scheduleRefresh()
    onOutputKeyChanged: scheduleRefresh()
    Component.onCompleted: {
        previousAlignment = DockController.taskbarAlignment
        scheduleRefresh()
    }

    Connections {
        target: root.inputRegionBridge
        function onWindowReady() { root.scheduleRefresh() }
    }

    Connections {
        target: DockController
        function onConfigChanged() {
            if (root.previousAlignment !== DockController.taskbarAlignment && layoutLoader.item) {
                layoutLoader.item.alignApplications(DockController.taskbarAlignment)
                root.previousAlignment = DockController.taskbarAlignment
            }
            root.scheduleRefresh()
        }
        function onModelChanged() {
            // Runtime updates (titles, focus, launching) fire this often; only
            // a structural change under the dragged button ends the drag.
            if (root.draggedTaskKey !== "" && !root.dragStillValid())
                root.finishReorder(false)
            root.scheduleRefresh()
            Qt.callLater(root.reconcileWindowPreviewCache)
        }
        function onRevealedChanged() {
            root.scheduleRefresh()
            if (!DockController.revealed)
                root.dismissHover()
        }
        function onSurfacePlacementChanged() { root.scheduleRefresh() }
    }

    HoverHandler {
        id: barHover
        onHoveredChanged: DockController.setPointerInside(hovered || root.previewHovered)
    }

    BackdropEffectRegions {
        anchors.fill: parent
        enabled: shellMaterial.isFrosted

        BackdropRegion {
            item: bar
            enabled: DockController.revealed
            radius: 0
        }
    }

    Rectangle {
        id: bar
        objectName: "taskbarChrome"
        width: root.width
        height: root.barHeight
        y: root.revealOffset
        color: shellMaterial.background
        Behavior on y {
            NumberAnimation { duration: root.animationDuration(200); easing.type: Easing.OutCubic }
        }

        MouseArea {
            objectName: "taskbarContextArea"
            anchors.fill: parent
            acceptedButtons: Qt.RightButton
            onClicked: mouse => root.openBarMenu(mouse.x)
        }

        // Hairline along the top edge.
        Rectangle {
            width: parent.width
            height: 1
            color: shellMaterial.border
        }

        Row {
            id: centerRow
            // Centred like Windows 11, or packed to the left edge.
            x: 0
            anchors.verticalCenter: parent.verticalCenter
            spacing: root.buttonSpacing
            onXChanged: root.scheduleRefresh()
            onWidthChanged: root.scheduleRefresh()

            // Start: opens the app launcher.
            TaskbarButton {
                id: startButton
                objectName: "taskbarStartButton"
                tooltipText: root.translated("shell.taskbar.start", "Start")
                onClicked: DockController.requestLauncher()
                onContextRequested: {
                    root.dismissHover()
                    if (!root.barPopupController)
                        return
                    root.barPopupController.setBottomInset(root.barHeight)
                    const rect = root.outputRect(startButton)
                    root.barPopupController.toggleAstreaMenu(Math.round(rect.x + rect.width / 2))
                }

                Image {
                    objectName: "taskbarAstreaLogo"
                    anchors.centerIn: parent
                    source: "qrc:/qt/qml/Astrea/Shell/Bar/assets/astrea.png"
                    sourceSize.width: root.iconSize
                    sourceSize.height: root.iconSize
                    width: root.iconSize
                    height: root.iconSize
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }
            }

            Loader {
                id: workspaceLoader
                objectName: "taskbarWorkspaceLoader"
                // No vertical anchor: the layout slot reparents this item and centres it itself,
                // and a stale anchor to the old Row pushed the dots below the bar.
                active: DockController.taskbarShowWorkspaces
                visible: active
                width: item ? item.implicitWidth : 0
                height: item ? item.implicitHeight : 0
                source: "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/WorkspaceStrip.qml"
            }

            Repeater {
                id: appRepeater
                model: DockController.appModel
                onCountChanged: root.scheduleRefresh()
                onItemAdded: Qt.callLater(root.reconcileWindowPreviewCache)
                onItemRemoved: function(index, item) {
                    if (item && item.taskKey === root.draggedTaskKey)
                        root.finishReorder(false)
                    if (root.hoveredButton === item)
                        root.hoveredButton = null
                    if (item && item.taskKey)
                        DockController.clearMinimizeAnchor(item.taskKey)
                    root.scheduleRefresh()
                }

                delegate: TaskbarButton {
                    id: appButton
                    required property int index
                    required property string taskKey
                    required property string desktopFileName
                    required property string displayName
                    required property string iconName
                    required property string iconPath
                    required property string iconUrl
                    required property bool running
                    required property bool active
                    required property bool launching
                    readonly property bool dragging: root.draggedTaskKey === taskKey
                    readonly property bool settling: root.settleKey === taskKey
                    property real reorderOffset: root.reorderOffset(index)
                        + (settling ? root.settleOffset : 0)
                    transform: Translate { x: appButton.reorderOffset }
                    z: dragging || settling ? 10 : 0
                    scale: dragging ? 1.06 : 1
                    Behavior on scale { NumberAnimation { duration: root.animationDuration(120); easing.type: Easing.OutCubic } }
                    // Neighbours only glide while a drag previews the swap or is
                    // cancelled; after a drop the model already moved them.
                    Behavior on reorderOffset {
                        enabled: root.draggedTaskKey !== "" || appButton.settling || root.cancelling
                        NumberAnimation {
                            duration: appButton.dragging || (appButton.settling && root.settleOffset !== 0)
                                ? 0 : root.animationDuration(180)
                            easing.type: Easing.OutCubic
                        }
                    }
                    readonly property alias iconItem: appIcon
                    objectName: "taskbarApp-" + taskKey
                    selected: active
                    tooltipText: displayName
                    // Icon lift for the click and launch animations.
                    property real hop: 0
                    readonly property bool animate: DockController.animationsEnabled
                    readonly property bool launchBounce: animate && launching
                        && DockController.taskbarLaunchAnimation === "bounce"
                    readonly property bool launchPulse: animate && launching
                        && DockController.taskbarLaunchAnimation === "pulse"
                    onLaunchBounceChanged: if (!launchBounce && !clickHop.running) hop = 0
                    onClicked: {
                        if (animate && DockController.taskbarClickAnimation === "bounce"
                                && !launchBounce)
                            clickHop.restart()
                        DockController.activateOrLaunchTask(taskKey)
                    }
                    onMiddleClicked: if (desktopFileName !== "")
                        DockController.launchNewWindow(desktopFileName)
                    onContextRequested: {
                        root.dismissHover()
                        if (!root.contextMenuController)
                            return
                        const rect = root.outputRect(appButton)
                        root.contextMenuController.presentDock(taskKey, rect.x, rect.y,
                            rect.width, rect.height, root.outputKey)
                    }

                    DragHandler {
                        target: null
                        acceptedButtons: Qt.LeftButton
                        dragThreshold: 8
                        enabled: !root.barEditing && (root.draggedTaskKey === "" || appButton.dragging)
                        onGrabChanged: (transition, point) => {
                            if (transition === PointerDevice.GrabExclusive) {
                                root.beginReorder(appButton)
                                root.updateReorder(point.scenePosition.x - point.scenePressPosition.x)
                            } else if (transition === PointerDevice.UngrabExclusive && appButton.dragging) {
                                root.updateReorder(point.scenePosition.x - point.scenePressPosition.x)
                                root.finishReorder(true)
                            } else if (transition === PointerDevice.CancelGrabExclusive && appButton.dragging) {
                                root.finishReorder(false)
                            }
                        }
                        onCentroidChanged: if (active && appButton.dragging)
                            root.updateReorder(centroid.scenePosition.x - centroid.scenePressPosition.x)
                    }

                    Shared.AstreaAppIcon {
                        id: appIcon
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: -1
                        width: root.iconSize
                        height: root.iconSize
                        iconName: appButton.iconName
                        iconPath: appButton.iconPath
                        iconUrl: appButton.iconUrl
                        appName: appButton.displayName
                        retainWhileLoading: true
                        iconSize: root.iconSize
                        maximumPresentationScale: 1
                        iconRadius: 4
                        fallbackRadius: 4
                        transform: Translate { y: -appButton.hop }
                        scale: !appButton.pressed ? 1
                            : DockController.taskbarClickAnimation === "shrink" ? 0.86
                            : DockController.taskbarClickAnimation === "bounce" ? 0.94 : 1
                        opacity: appButton.launchPulse ? appIcon.pulseOpacity
                            : appButton.launching && !appButton.launchBounce ? 0.6 : 1
                        property real pulseOpacity: 1
                        Behavior on scale {
                            NumberAnimation { duration: root.animationDuration(120); easing.type: Easing.OutCubic }
                        }

                        SequentialAnimation on pulseOpacity {
                            running: appButton.launchPulse
                            loops: Animation.Infinite
                            alwaysRunToEnd: true
                            NumberAnimation { to: 0.35; duration: root.animationDuration(450); easing.type: Easing.InOutSine }
                            NumberAnimation { to: 1; duration: root.animationDuration(450); easing.type: Easing.InOutSine }
                        }
                    }

                    // Click: one short hop that settles with a bounce.
                    SequentialAnimation {
                        id: clickHop
                        NumberAnimation {
                            target: appButton; property: "hop"
                            to: Math.round(root.iconSize * 0.2)
                            duration: root.animationDuration(90); easing.type: Easing.OutQuad
                        }
                        NumberAnimation {
                            target: appButton; property: "hop"; to: 0
                            duration: root.animationDuration(260); easing.type: Easing.OutBounce
                        }
                    }

                    // Launch: the icon keeps hopping until the app is up.
                    SequentialAnimation {
                        running: appButton.launchBounce
                        loops: Animation.Infinite
                        alwaysRunToEnd: true
                        NumberAnimation {
                            target: appButton; property: "hop"
                            to: Math.round(root.iconSize * 0.25)
                            duration: root.animationDuration(200); easing.type: Easing.OutQuad
                        }
                        NumberAnimation {
                            target: appButton; property: "hop"; to: 0
                            duration: root.animationDuration(320); easing.type: Easing.OutBounce
                        }
                        PauseAnimation { duration: root.animationDuration(180) }
                    }

                    // Running pill: short and grey, long and accent-coloured
                    // for the focused app.
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 1
                        height: 3
                        radius: 1.5
                        width: appButton.active ? Math.round(root.iconSize * 0.6) : 6
                        visible: appButton.running || appButton.launching
                        color: appButton.active ? root.accent : shellMaterial.textSecondary
                        Behavior on width {
                            NumberAnimation { duration: root.animationDuration(180); easing.type: Easing.OutCubic }
                        }
                    }
                }
            }
        }

        Loader {
            id: layoutLoader
            objectName: "taskbarLayoutLoader"
            anchors.fill: parent
            source: "TaskbarLayout.qml"
            onLoaded: {
                item.panel = root
                item.startItem = startButton
                item.appsItem = centerRow
                item.workspaceItem = workspaceLoader
                item.clockItem = clockButton
            }
        }

        // Source objects are reparented into the editor's selected zones.
        Row {
            id: trailingRow
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            TaskbarButton {
                id: clockButton
                objectName: "taskbarClock"
                onContextRequested: {
                    const rect = root.outputRect(clockButton)
                    root.openBarMenu(rect.x + rect.width / 2)
                }
                visible: DockController.taskbarShowClock
                anchors.verticalCenter: parent.verticalCenter
                width: clockColumn.implicitWidth + 20
                tooltipText: Qt.formatDate(clockButton.now, Qt.locale().dateFormat(Locale.LongFormat))

                property date now: new Date()
                Timer {
                    interval: 1000
                    running: clockButton.visible
                    repeat: true
                    triggeredOnStart: true
                    onTriggered: clockButton.now = new Date()
                }

                Column {
                    id: clockColumn
                    anchors.centerIn: parent
                    spacing: 0
                    Text {
                        anchors.right: parent.right
                        text: Qt.formatTime(clockButton.now, Qt.locale().timeFormat(Locale.ShortFormat))
                        color: shellMaterial.textMain
                        font.family: shellMaterial.fontFamily
                        font.pixelSize: Math.round(12 * root.textScale)
                    }
                    Text {
                        visible: DockController.taskbarShowDate
                        anchors.right: parent.right
                        text: Qt.formatDate(clockButton.now, Qt.locale().dateFormat(Locale.ShortFormat))
                        color: shellMaterial.textMain
                        font.family: shellMaterial.fontFamily
                        font.pixelSize: Math.round(12 * root.textScale)
                    }
                }
            }
        }
    }

    // Text, SVG status icons and tray cells follow the taskbar's height.
    readonly property real textScale: barHeight / 48

    function syncStatusArea() {
        if (layoutLoader.item)
            layoutLoader.item.syncGeometry()
    }

    onBarPopupControllerChanged: syncStatusArea()
    onOutputHeightChanged: syncStatusArea()
    onBarHeightChanged: syncStatusArea()
    Connections {
        target: DockController
        function onConfigChanged() { Qt.callLater(root.syncStatusArea) }
    }
    Connections {
        target: workspaceLoader.item
        function onWorkspaceActivated(workspaceId) {
            if (typeof BarController !== "undefined" && BarController.workspaceController)
                BarController.workspaceController.activateWorkspace(workspaceId)
        }
    }
    Binding {
        target: workspaceLoader.item
        property: "workspaceModel"
        value: typeof WorkspaceModel === "undefined" ? null : WorkspaceModel
        when: !!workspaceLoader.item
    }
    Binding {
        target: workspaceLoader.item
        property: "activationAvailable"
        value: !root.barEditing && typeof BarController !== "undefined" && !!BarController.workspaceController
            && BarController.workspaceController.activationAvailable
        when: !!workspaceLoader.item
    }
    component TaskbarButton: Item {
        id: button
        property bool selected: false
        property string tooltipText: ""
        readonly property bool hovered: hover.hovered
        readonly property bool pressed: tap.pressed
        signal clicked()
        signal middleClicked()
        signal contextRequested()

        width: root.buttonSize
        height: root.buttonSize

        Rectangle {
            anchors.fill: parent
            radius: 4
            color: button.pressed || button.selected ? root.plateActive
                 : button.hovered ? root.plateHover : "transparent"
            border.width: button.selected || button.hovered ? 1 : 0
            border.color: root.plateBorder
            Behavior on color {
                ColorAnimation { duration: root.animationDuration(100) }
            }
        }

        HoverHandler {
            id: hover
            onHoveredChanged: root.setButtonHovered(button, hovered)
        }
        TapHandler {
            id: tap
            enabled: !root.barEditing
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: function(eventPoint, button_) {
                if (button_ !== Qt.RightButton)
                    root.dismissHover()
                if (button_ === Qt.RightButton)
                    button.contextRequested()
                else if (button_ === Qt.MiddleButton)
                    button.middleClicked()
                else
                    button.clicked()
            }
        }
    }
}
