pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared
import "../components"
import "../components/StartFormat.js" as Format

// "Launchpad", as in macOS Sequoia: the blurred desktop fills the screen,
// a small search field sits at the top, and every app is a big icon on pages
// of 7 × 5 that swipe sideways, with page dots at the bottom. The grid zooms
// in from slightly larger as it opens. Clicking empty space closes it.
Item {
    id: root

    Shared.ShellMaterialTheme { id: shellMaterial; typographySurface: "spotlight" }

    readonly property Item blurItem: blurArea
    readonly property real blurRadius: 0
    // Typhon fades the blur itself (coverage opacity), with the veil.
    readonly property real blurOpacity: backdropReveal

    readonly property string fontFamily: shellMaterial.fontFamily
    readonly property int columns: 7
    readonly property int rows: 5
    readonly property int pageSize: columns * rows

    property string query: ""
    property int selectedIndex: -1
    readonly property bool searching: query.trim().length > 0
    readonly property var source: searching ? StartMenuController.search(query) : StartMenuController.launchpadApps
    readonly property int pageCount: Math.max(1, Math.ceil(source.length / pageSize))

    // Grid geometry, after Launchpad: wide side margins, icons ~ 40% of a cell.
    readonly property real gridWidth: Math.min(width * 0.78, 1500)
    readonly property real gridHeight: Math.min(height - 260, gridWidth * 0.62)
    readonly property real cellWidth: gridWidth / columns
    readonly property real cellHeight: gridHeight / rows
    readonly property int iconSize: Math.round(Math.max(48, Math.min(112, Math.min(cellWidth * 0.62, cellHeight * 0.66))))

    property bool reorganizing: false
    property real editPhase: 0
    // The drag state lives in the SDK's reorder model; the cell that started
    // it keeps the pointer grab.
    property Item dragSource: null
    readonly property var draggedApp: launchReorder.active ? source[launchReorder.dragIndex] || null : null
    readonly property int dragIndex: launchReorder.dragIndex
    readonly property point dragPoint: launchReorder.dragPoint
    readonly property int dropIndex: launchReorder.dropIndex

    // The open folder ("" when none); its record follows the model.
    property string openFolderId: ""
    readonly property var openFolder: {
        if (openFolderId === "")
            return null
        const entries = StartMenuController.launchpadApps
        for (let i = 0; i < entries.length; ++i) {
            if (entries[i].id === openFolderId)
                return entries[i]
        }
        return null
    }
    onOpenFolderChanged: if (!openFolder) openFolderId = ""
    readonly property int edgeDirection: {
        if (!draggedApp || searching || dragPoint.y < pages.y
                || dragPoint.y >= pages.y + pages.height)
            return 0
        if (dragPoint.x < 44 && pages.currentIndex > 0)
            return -1
        if (dragPoint.x >= width - 44 && pages.currentIndex < pageCount - 1)
            return 1
        return 0
    }

    function appIndexAt(point) {
        const local = pages.mapFromItem(root, point.x, point.y)
        if (local.x < 0 || local.x >= pages.width)
            return -1
        const p = Qt.point(local.x + pages.contentX, local.y + pages.contentY)
        if (p.x < 0 || p.x >= pageCount * gridWidth || p.y < 0 || p.y >= gridHeight)
            return -1
        const page = Math.floor(p.x / gridWidth)
        const column = Math.floor((p.x - page * gridWidth) / cellWidth)
        const row = Math.floor(p.y / cellHeight)
        return Math.min(source.length - 1, page * pageSize + row * columns + column)
    }

    // Where the centre of the icon at grid slot s is, in grid coordinates.
    function mergeSlotAt(point) {
        const s = appIndexAt(point)
        if (s < 0)
            return -1
        const local = pages.mapFromItem(root, point.x, point.y)
        const p = Qt.point(local.x + pages.contentX, local.y + pages.contentY)
        const page = Math.floor(s / pageSize)
        const column = s % columns
        const row = Math.floor(s % pageSize / columns)
        const cx = page * gridWidth + (column + 0.5) * cellWidth
        const cy = row * cellHeight + Math.round((cellHeight - iconSize - 24) / 2) + iconSize / 2
        const reach = iconSize * 0.38
        return Math.abs(p.x - cx) <= reach && Math.abs(p.y - cy) <= reach ? s : -1
    }

    Shared.ShellReorderModel {
        id: launchReorder
        viewport: root
        indexAt: point => root.searching ? -1 : root.appIndexAt(point)
        reorderDelay: 180
        // Dragging out of Launchpad pins to the Dock (not the taskbar).
        externalTarget: DockController.enabled && !DockController.taskbar ? DockController : null
        externalAllowed: id => !id.startsWith("folder:")
        mergeAllowed: id => !root.searching && !id.startsWith("folder:")
        mergeSlotAt: point => root.searching ? -1 : root.mergeSlotAt(point)
        onActiveChanged: if (!active) root.dragSource = null
        onExternalDropped: StartMenuController.close()
        onMoveRequested: (id, target) => StartMenuController.moveLaunchpadApp(id, target)
        onMergeRequested: (id, target) => {
            const entry = root.source[target]
            if (!entry)
                return
            const folder = StartMenuController.createFolder(id, entry.id,
                entry.folder ? "" : Format.categoryName(entry.category, root.tr))
            if (folder !== "" && !entry.folder)
                root.openFolderId = folder
        }
    }

    function cancelDrag() {
        heldDrag.cancel()
        launchReorder.cancel()
        dragSource = null
    }

    function stopReorganizing() {
        cancelDrag()
        reorganizing = false
    }

    function dismiss() {
        if (openFolderId !== "")
            openFolderId = ""
        else if (reorganizing)
            stopReorganizing()
        else
            StartMenuController.close()
    }

    function activate(entry) {
        if (entry.folder)
            openFolderId = entry.id
        else
            StartMenuController.launch(entry.id)
    }

    onSourceChanged: if (draggedApp) cancelDrag()

    Shared.ShellReorderDrag {
        id: heldDrag
        pointerEnabled: false
        reorderModel: launchReorder
    }

    NumberAnimation on editPhase {
        from: 0
        to: Math.PI * 2
        duration: Shared.Motion.duration("startMenu.launchpad.wiggle")
        easing: Shared.Motion.curve("startMenu.launchpad.wiggle")
        loops: Animation.Infinite
        running: root.reorganizing && Shared.Motion.enabled && Shared.Motion.duration("startMenu.launchpad.wiggle") > 0
    }

    Component.onDestruction: launchReorder.cancel()

    onEdgeDirectionChanged: {
        if (edgeDirection !== 0)
            pageTurnTimer.restart()
        else
            pageTurnTimer.stop()
    }
    Timer {
        id: pageTurnTimer
        interval: 650
        onTriggered: root.goToPage(pages.currentIndex + root.edgeDirection)
    }

    function tr(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    function focusSearch() {
        searchInput.forceActiveFocus()
    }

    // A wheel or touchpad scroll anywhere turns one page at a time.
    property real wheelAccumulated: 0
    function wheelPage(event) {
        // One page per gesture: a touchpad keeps sending deltas after the turn.
        if (wheelCooldown.running) {
            wheelCooldown.restart()
            return
        }
        const delta = Math.abs(event.angleDelta.x) > Math.abs(event.angleDelta.y)
            ? -event.angleDelta.x : -event.angleDelta.y
        wheelAccumulated += delta
        if (Math.abs(wheelAccumulated) >= 90) {
            goToPage(pages.currentIndex + (wheelAccumulated > 0 ? 1 : -1))
            wheelAccumulated = 0
            wheelCooldown.restart()
        }
    }
    Timer { id: wheelCooldown; interval: 220; onTriggered: root.wheelAccumulated = 0 }

    function goToPage(page) {
        pages.currentIndex = Math.max(0, Math.min(root.pageCount - 1, page))
    }

    function launchSelected() {
        if (reorganizing)
            return
        const index = root.selectedIndex >= 0 ? root.selectedIndex : (root.searching ? 0 : -1)
        if (index >= 0 && index < root.source.length)
            root.activate(root.source[index])
    }

    onQueryChanged: {
        if (reorganizing || draggedApp)
            stopReorganizing()
        selectedIndex = searching ? 0 : -1
        pages.currentIndex = 0
    }

    function resetView() {
        root.openFolderId = ""
        searchInput.text = ""
        root.selectedIndex = -1
        wheelCooldown.stop()
        root.wheelAccumulated = 0
        pages.cancelFlick()
        pages.positionViewAtBeginning()
        pages.currentIndex = 0
    }

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (StartMenuController.open)
                root.resetView()
            else
                root.stopReorganizing()
        }
    }

    // The grid and veil share a transition, including on a quick reopen.
    property real reveal: StartMenuController.open ? 1 : 0
    Behavior on reveal {
        NumberAnimation {
            duration: StartMenuController.open ? Shared.Motion.duration("startMenu.launchpad.open") : Shared.Motion.duration("startMenu.launchpad.close")
            easing: StartMenuController.open ? Shared.Motion.curve("startMenu.launchpad.open") : Shared.Motion.curve("startMenu.launchpad.close")
        }
    }

    // The blurred desktop and its veil fade on their own, slightly slower
    // clock: the grid zooms away first and the desktop clears behind it, as
    // in macOS, instead of both vanishing in lockstep.
    property real backdropReveal: StartMenuController.open ? 1 : 0
    Behavior on backdropReveal {
        NumberAnimation {
            duration: StartMenuController.open ? Shared.Motion.duration("startMenu.launchpad.fadeOpen") : Shared.Motion.duration("startMenu.launchpad.fadeClose")
            easing: StartMenuController.open ? Shared.Motion.curve("startMenu.launchpad.fadeOpen") : Shared.Motion.curve("startMenu.launchpad.fadeClose")
        }
    }

    // The area Typhon blurs: the whole screen, faded through blurOpacity.
    Item {
        id: blurArea
        anchors.fill: parent
        visible: root.backdropReveal > 0
    }

    // Launchpad's dark veil over the blurred desktop.
    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: Qt.rgba(0.06, 0.06, 0.09, 0.28)
        opacity: root.backdropReveal
    }

    MouseArea {
        anchors.fill: parent
        enabled: StartMenuController.open
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        onClicked: root.dismiss()
    }

    Item {
        id: content
        anchors.fill: parent
        clip: true

        WheelHandler { onWheel: event => root.wheelPage(event) }
        opacity: root.reveal
        scale: 1 + (Shared.Motion.number("startMenu.launchpad.close", "scale") - 1) * (1 - root.reveal)

        Shared.ShellSearchField {
            id: searchInput
            material: shellMaterial
            anchors.horizontalCenter: parent.horizontalCenter
            y: 64
            width: Math.min(340, parent.width - 32)
            placeholderText: root.tr("shell.startmenu.search", "Search")
            onTextChanged: root.query = text
            Keys.onEscapePressed: {
                if (root.openFolderId !== "")
                    root.openFolderId = ""
                else if (root.reorganizing)
                    root.stopReorganizing()
                else if (root.draggedApp)
                    root.cancelDrag()
                else if (text.length > 0)
                    text = ""
                else
                    StartMenuController.close()
            }
            Keys.onReturnPressed: root.launchSelected()
            Keys.onEnterPressed: root.launchSelected()
            Keys.onLeftPressed: event => {
                if (root.selectedIndex < 0 && text.length === 0) {
                    root.goToPage(pages.currentIndex - 1)
                } else if (root.selectedIndex > 0) {
                    root.selectedIndex -= 1
                    root.goToPage(Math.floor(root.selectedIndex / root.pageSize))
                } else {
                    event.accepted = false
                }
            }
            Keys.onRightPressed: event => {
                if (root.selectedIndex < 0 && text.length === 0) {
                    root.goToPage(pages.currentIndex + 1)
                } else if (root.selectedIndex >= 0) {
                    root.selectedIndex = Math.min(root.source.length - 1, root.selectedIndex + 1)
                    root.goToPage(Math.floor(root.selectedIndex / root.pageSize))
                } else {
                    event.accepted = false
                }
            }
            Keys.onDownPressed: {
                if (root.selectedIndex < 0)
                    root.selectedIndex = pages.currentIndex * root.pageSize
                else
                    root.selectedIndex = Math.min(root.source.length - 1, root.selectedIndex + root.columns)
                root.goToPage(Math.floor(root.selectedIndex / root.pageSize))
            }
            Keys.onUpPressed: {
                if (root.selectedIndex >= root.columns)
                    root.selectedIndex -= root.columns
                root.goToPage(Math.floor(root.selectedIndex / root.pageSize))
            }
        }

        ListView {
            id: pages
            x: Math.round((parent.width - root.gridWidth) / 2)
            y: Math.round(searchInput.y + searchInput.height + Math.max(40, (parent.height - root.gridHeight - 200) / 2))
            width: root.gridWidth
            height: root.gridHeight
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
            interactive: !root.draggedApp
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: 360
            // The range mode keeps an internal highlight whose resize animation
            // creeps toward a new grid width for seconds, redrawing the whole
            // window every frame while nothing visible changes.
            highlightResizeDuration: 0
            highlightResizeVelocity: -1
            boundsBehavior: Flickable.DragOverBounds
            // Pages share the grid's stride. The full-screen parent clips
            // the slide so icons can travel through the side margins.
            model: root.pageCount
            // Keep every page alive: building 35 icons while a swipe is
            // already moving was the main stall. Pages are cheap once built.
            cacheBuffer: Math.max(0, root.pageCount * root.gridWidth)
            reuseItems: false

            WheelHandler { onWheel: event => root.wheelPage(event) }

            delegate: MouseArea {
                width: root.gridWidth
                height: root.gridHeight
                onClicked: root.dismiss()
            }
        }

        // Keep each delegate tied to its app while nearby apps slide into the
        // vacated slot. A slot can cross a page boundary without losing the grab.
        Repeater {
            parent: pages.contentItem
            model: root.source
            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                readonly property int slot: launchReorder.slot(index)
                readonly property bool isFolder: !!modelData.folder
                readonly property bool mergeTarget: launchReorder.mergeIndex === index
                readonly property real pageX: Math.floor(slot / root.pageSize) * root.gridWidth
                readonly property real overlap: Math.min(pageX + root.gridWidth, pages.contentX + pages.width)
                    - Math.max(pageX, pages.contentX)
                readonly property bool selected: index === root.selectedIndex
                visible: overlap > 0 || root.dragSource === cellArea
                opacity: root.dragSource === cellArea ? 0 : 1
                z: cellArea.containsMouse || cellArea.pressed ? 2 : 1
                width: root.cellWidth
                height: root.cellHeight
                x: pageX + slot % root.columns * width
                y: Math.floor(slot % root.pageSize / root.columns) * height
                // Opening and relayout place icons directly. Only the drag
                // preview animates moves between grid slots.
                Behavior on x {
                    enabled: root.dragIndex >= 0 && !root.searching
                    NumberAnimation { duration: Shared.Motion.duration("startMenu.launchpad.reorder"); easing: Shared.Motion.curve("startMenu.launchpad.reorder") }
                }
                Behavior on y {
                    enabled: root.dragIndex >= 0 && !root.searching
                    NumberAnimation { duration: Shared.Motion.duration("startMenu.launchpad.reorder"); easing: Shared.Motion.curve("startMenu.launchpad.reorder") }
                }

                Rectangle {
                    anchors.centerIn: icon
                    width: root.iconSize + 18
                    height: root.iconSize + 18
                    radius: 22
                    color: Qt.rgba(1, 1, 1, 0.18)
                    visible: cell.selected
                }

                Item {
                    id: icon
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Math.round((parent.height - root.iconSize - 24) / 2)
                    width: root.iconSize
                    height: root.iconSize
                    // An app held over another shows the folder it would make.
                    Rectangle {
                        visible: cell.mergeTarget && !cell.isFolder
                        anchors.centerIn: parent
                        width: parent.width + 16
                        height: parent.height + 16
                        radius: Math.round(width * 0.24)
                        color: Qt.rgba(1, 1, 1, 0.24)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.42)
                    }
                    Shared.ShellAppEntryIcon {
                        visible: !cell.isFolder
                        app: cell.isFolder ? null : cell.modelData
                        size: root.iconSize
                    }
                    Shared.ShellAppFolderIcon {
                        visible: cell.isFolder
                        apps: cell.isFolder ? cell.modelData.apps : []
                        size: root.iconSize
                        targeted: cell.mergeTarget
                    }
                    transform: Rotation {
                        origin.x: icon.width / 2
                        origin.y: icon.height / 2
                        angle: root.reorganizing && cell.overlap > 0
                            ? (Shared.Motion.enabled && Shared.Motion.duration("startMenu.launchpad.wiggle") > 0 ? Math.sin(root.editPhase + cell.index * 1.7) * Shared.Motion.number("startMenu.launchpad.wiggle", "amplitude") : 0) : 0
                    }
                    transformOrigin: Item.Bottom
                    scale: (cellArea.pressedButtons & Qt.LeftButton) ? Shared.Motion.number("startMenu.launchpad.tile", "pressScale")
                        : cell.mergeTarget && !cell.isFolder ? 1.12
                        : cellArea.containsMouse && !root.draggedApp ? 1.08 : 1
                    Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("startMenu.launchpad.tile"); easing: Shared.Motion.curve("startMenu.launchpad.tile") } }
                }

                Text {
                    id: label
                    anchors.top: icon.bottom
                    anchors.topMargin: 8
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 12
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: cell.isFolder ? (cell.modelData.name || root.tr("shell.startmenu.folder", "Folder"))
                        : cell.modelData.name
                    color: "white"
                    font.family: root.fontFamily
                    font.pixelSize: 13
                    // A plain 1 px drop shadow: a MultiEffect per
                    // label cost two render passes for each of the
                    // ~250 labels and made paging stutter.
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.45)
                    renderType: Text.QtRendering
                }

                MouseArea {
                    id: cellArea
                    anchors.fill: icon
                    anchors.margins: -6
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    hoverEnabled: true
                    pressAndHoldInterval: root.searching ? 220 : 145
                    preventStealing: root.dragSource === cellArea || pressedForReorder

                    property bool pressedForReorder: false
                    property bool suppressClick: false
                    property point pressedAt

                    onPressed: mouse => {
                        suppressClick = false
                        pressedForReorder = root.reorganizing && mouse.button === Qt.LeftButton
                        pressedAt = Qt.point(mouse.x, mouse.y)
                    }
                    onPressAndHold: mouse => {
                        if (mouse.button !== Qt.LeftButton || root.draggedApp)
                            return
                        if (!root.searching)
                            root.reorganizing = true
                        startDrag(mouse.x, mouse.y)
                    }
                    function startDrag(x, y) {
                        suppressClick = true
                        heldDrag.itemIndex = cell.index
                        heldDrag.itemId = cell.modelData.id
                        root.dragSource = cellArea
                        heldDrag.begin(mapToItem(null, x, y))
                    }
                    onPositionChanged: mouse => {
                        if (root.dragSource === cellArea) {
                            heldDrag.update(mapToItem(null, mouse.x, mouse.y))
                            return
                        }
                        if (!pressedForReorder || !root.reorganizing || root.draggedApp)
                            return
                        const dx = mouse.x - pressedAt.x
                        const dy = mouse.y - pressedAt.y
                        if (dx * dx + dy * dy >= heldDrag.dragThreshold * heldDrag.dragThreshold)
                            startDrag(mouse.x, mouse.y)
                    }
                    onReleased: mouse => {
                        pressedForReorder = false
                        if (root.dragSource === cellArea)
                            heldDrag.finish(mapToItem(null, mouse.x, mouse.y))
                    }
                    onCanceled: {
                        pressedForReorder = false
                        if (root.dragSource === cellArea)
                            heldDrag.cancel()
                    }
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton) {
                            if (!cell.isFolder) {
                                const p = mapToItem(root, mouse.x, mouse.y)
                                root.appMenu(cell.modelData, p.x, p.y)
                            }
                        } else if (!suppressClick && (!root.reorganizing || cell.isFolder)) {
                            root.activate(cell.modelData)
                        }
                    }
                }
            }
        }

        Text {
            visible: root.searching && root.source.length === 0
            anchors.centerIn: pages
            text: root.tr("shell.startmenu.no_results", "No results for \"%1\"").replace("%1", root.query.trim())
            color: Qt.rgba(1, 1, 1, 0.75)
            font.family: root.fontFamily
            font.pixelSize: 18
        }

        // Page dots.
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            y: pages.y + pages.height + 28
            spacing: 10
            visible: root.pageCount > 1
            Repeater {
                model: root.pageCount
                delegate: Rectangle {
                    required property int index
                    width: 8
                    height: 8
                    radius: 4
                    color: "white"
                    opacity: pages.currentIndex === index ? 0.95 : 0.35
                    Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("startMenu.launchpad.itemFade"); easing: Shared.Motion.curve("startMenu.launchpad.itemFade") } }
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -6
                        onClicked: root.goToPage(parent.index)
                    }
                }
            }
        }
    }

    // The open folder, over the grid.
    StartFolderPanel {
        id: folderPanel
        anchors.fill: parent
        z: 50
        material: shellMaterial
        dimRadius: 0
        iconSize: Math.min(root.iconSize, 72)
        folderEntry: root.openFolder
        fallbackName: root.tr("shell.startmenu.folder", "Folder")
        onCloseRequested: root.openFolderId = ""
        onAppContextRequested: (app, x, y) => {
            const p = folderPanel.mapToItem(root, x, y)
            root.appMenu(app, p.x, p.y)
        }
    }

    Shared.ShellReorderGhost {
        reorderModel: launchReorder
        app: root.draggedApp
        size: root.iconSize
        scale: 1.18
    }

    function appMenu(app, x, y) {
        ContextMenuController.presentStartApp(app.id, Math.round(x), Math.round(y), Screen.name, false)
    }
}
