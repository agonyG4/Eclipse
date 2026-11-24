pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared
import "../components"

// "Launchpad", as in macOS Sequoia: the blurred desktop fills the screen,
// a small search field sits at the top, and every app is a big icon on pages
// of 7 × 5 that swipe sideways, with page dots at the bottom. The grid zooms
// in from slightly larger as it opens. Clicking empty space closes it.
Item {
    id: root

    Shared.ShellMaterialTheme { id: shellMaterial; typographySurface: "spotlight" }

    readonly property Item blurItem: backdrop
    readonly property real blurRadius: 0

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
    property var draggedApp: null
    property Item dragSource: null
    property int dragPage: -1
    property point dragPoint: Qt.point(0, 0)
    property bool dockDrag: false
    readonly property int dropIndex: draggedApp && !searching ? appIndexAt(dragPoint) : -1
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

    function beginDrag(area, app, pageIndex) {
        dragSource = area
        dragPage = pageIndex
        draggedApp = app
        dockDrag = DockController.enabled && !DockController.taskbar && !DockController.externalDragActive
        if (dockDrag)
            DockController.beginExternalDrag(app.id)
    }

    function moveDrag(point) {
        dragPoint = point
        if (dockDrag)
            DockController.moveExternalDrag(point.x, point.y)
    }

    function clearDrag() {
        draggedApp = null
        dragSource = null
        dragPage = -1
        dockDrag = false
    }

    function cancelDrag() {
        if (dockDrag)
            DockController.cancelExternalDrag()
        clearDrag()
    }

    function stopReorganizing() {
        cancelDrag()
        reorganizing = false
    }

    function dismiss() {
        if (reorganizing)
            stopReorganizing()
        else
            StartMenuController.close()
    }

    function finishDrag(point) {
        moveDrag(point)
        const id = draggedApp.id
        const index = dropIndex
        const pinned = dockDrag && DockController.finishExternalDrag()
        clearDrag()
        if (pinned)
            StartMenuController.close()
        else if (index >= 0)
            StartMenuController.moveLaunchpadApp(id, index)
    }

    onSourceChanged: if (draggedApp) cancelDrag()

    NumberAnimation on editPhase {
        from: 0
        to: Math.PI * 2
        duration: 460
        loops: Animation.Infinite
        running: root.reorganizing
    }

    Component.onDestruction: if (dockDrag) DockController.cancelExternalDrag()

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
            StartMenuController.launch(root.source[index].id)
    }

    onQueryChanged: {
        if (reorganizing || draggedApp)
            stopReorganizing()
        selectedIndex = searching ? 0 : -1
        pages.currentIndex = 0
    }

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (!StartMenuController.open) {
                root.stopReorganizing()
                return
            }
            searchInput.text = ""
            root.selectedIndex = -1
            pages.positionViewAtBeginning()
            pages.currentIndex = 0
        }
    }

    // The blurred desktop with Launchpad's dark veil.
    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: Qt.rgba(0.06, 0.06, 0.09, 0.34)
        opacity: StartMenuController.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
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
        opacity: StartMenuController.open ? 1 : 0
        scale: StartMenuController.open ? 1 : 1.08
        Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

        Shared.ShellSearchField {
            id: searchInput
            material: shellMaterial
            anchors.horizontalCenter: parent.horizontalCenter
            y: 64
            width: Math.min(340, parent.width - 32)
            placeholderText: root.tr("shell.startmenu.search", "Search")
            onTextChanged: root.query = text
            Keys.onEscapePressed: {
                if (root.reorganizing)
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
            boundsBehavior: Flickable.DragOverBounds
            // Pages share the grid's stride. The full-screen parent clips
            // the slide so icons can travel through the side margins.
            readonly property real sideMargin: (parent.width - width) / 2
            model: root.pageCount
            // Keep every page alive: building 35 icons while a swipe is
            // already moving was the main stall. Pages are cheap once built.
            cacheBuffer: Math.max(0, root.pageCount * root.gridWidth)
            reuseItems: false

            WheelHandler { onWheel: event => root.wheelPage(event) }

            delegate: Item {
                id: page
                required property int index
                width: root.gridWidth
                height: root.gridHeight
                readonly property real overlap: Math.min(x + width, pages.contentX + pages.width)
                    - Math.max(x, pages.contentX)
                // A neighbour is hidden at rest, then fades into the side
                // margin as it enters the grid. The column stride stays fixed.
                // Keep the source page alive to retain the pointer grab
                // while the drag advances to another page.
                visible: overlap > 0 || root.dragPage === index
                opacity: Math.min(1, Math.max(0, overlap / Math.max(1, pages.sideMargin)))

                // Empty page space closes Launchpad, like on macOS.
                MouseArea {
                    anchors.fill: parent
                    onClicked: root.dismiss()
                }

                Grid {
                    columns: root.columns
                    Repeater {
                        model: root.source.slice(page.index * root.pageSize, (page.index + 1) * root.pageSize)
                        delegate: Item {
                            id: cell
                            required property var modelData
                            required property int index
                            readonly property int globalIndex: page.index * root.pageSize + index
                            readonly property bool selected: globalIndex === root.selectedIndex
                            readonly property bool receivingDrop: globalIndex === root.dropIndex
                                && root.dragSource !== cellArea
                            z: cellArea.containsMouse || cellArea.pressed ? 1 : 0
                            width: root.cellWidth
                            height: root.cellHeight

                            Rectangle {
                                anchors.centerIn: icon
                                width: root.iconSize + 18
                                height: root.iconSize + 18
                                radius: 22
                                color: Qt.rgba(1, 1, 1, 0.18)
                                border.width: cell.receivingDrop ? 2 : 0
                                border.color: shellMaterial.iconAccent
                                visible: cell.selected || cell.receivingDrop
                            }

                            StartAppIcon {
                                id: icon
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: Math.round((parent.height - root.iconSize - 24) / 2)
                                app: cell.modelData
                                size: root.iconSize
                                opacity: root.dragSource === cellArea ? 0.28 : 1
                                rotation: root.reorganizing && page.overlap > 0 && root.dragSource !== cellArea
                                    ? Math.sin(root.editPhase + cell.globalIndex * 2.4) * 1.4 : 0
                                transformOrigin: Item.Bottom
                                scale: root.dragSource === cellArea ? 1.20
                                    : (cellArea.pressedButtons & Qt.LeftButton) ? 1.13
                                    : cellArea.containsMouse && !root.draggedApp ? 1.08 : 1
                                Behavior on scale { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
                            }

                            Text {
                                id: label
                                anchors.top: icon.bottom
                                anchors.topMargin: 8
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: parent.width - 12
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: cell.modelData.name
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
                                pressAndHoldInterval: 220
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
                                    root.beginDrag(cellArea, cell.modelData, page.index)
                                    root.moveDrag(mapToItem(root, x, y))
                                }
                                onPositionChanged: mouse => {
                                    if (root.dragSource === cellArea) {
                                        root.moveDrag(mapToItem(root, mouse.x, mouse.y))
                                        return
                                    }
                                    if (!pressedForReorder || !root.reorganizing || root.draggedApp)
                                        return
                                    const dx = mouse.x - pressedAt.x
                                    const dy = mouse.y - pressedAt.y
                                    if (dx * dx + dy * dy >= 64)
                                        startDrag(mouse.x, mouse.y)
                                }
                                onReleased: mouse => {
                                    pressedForReorder = false
                                    if (root.dragSource === cellArea)
                                        root.finishDrag(mapToItem(root, mouse.x, mouse.y))
                                }
                                onCanceled: {
                                    pressedForReorder = false
                                    if (root.dragSource === cellArea)
                                        root.cancelDrag()
                                }
                                onClicked: mouse => {
                                    if (mouse.button === Qt.RightButton) {
                                        const p = mapToItem(root, mouse.x, mouse.y)
                                        root.appMenu(cell.modelData, p.x, p.y)
                                    } else if (!suppressClick && !root.reorganizing) {
                                        StartMenuController.launch(cell.modelData.id)
                                    }
                                }
                            }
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
                    Behavior on opacity { NumberAnimation { duration: 160 } }
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -6
                        onClicked: root.goToPage(parent.index)
                    }
                }
            }
        }
    }

    Loader {
        x: root.dragPoint.x - width / 2
        y: root.dragPoint.y - height / 2
        z: 100
        active: !!root.draggedApp
        sourceComponent: StartAppIcon {
            app: root.draggedApp
            size: root.iconSize
            scale: 1.18
        }
    }

    function appMenu(app, x, y) {
        const pinned = StartMenuController.isPinned(app.id)
        const inDock = DockController.isPinned(app.id)
        popup.target = app.id
        popup.popup(x, y, [
            { text: tr("shell.startmenu.open", "Open"), glyph: "open", action: "open" },
            {},
            inDock
                ? { text: tr("shell.startmenu.remove_dock", "Remove from Dock"), glyph: "taskbar", action: "untaskbar" }
                : { text: tr("shell.startmenu.keep_dock", "Keep in Dock"), glyph: "taskbar", action: "taskbar" },
            pinned
                ? { text: tr("shell.startmenu.unpin_start", "Unpin from Start"), glyph: "unpin", action: "unpin" }
                : { text: tr("shell.startmenu.pin_start", "Pin to Start"), glyph: "pin", action: "pin" }
        ])
    }

    StartPopupMenu {
        id: popup
        property string target: ""
        dark: true
        fontFamily: root.fontFamily
        onTriggered: action => {
            switch (action) {
            case "open": StartMenuController.launch(popup.target); break
            case "pin": StartMenuController.setPinned(popup.target, true); break
            case "unpin": StartMenuController.setPinned(popup.target, false); break
            case "taskbar": DockController.setPinned(popup.target, true); break
            case "untaskbar": DockController.setPinned(popup.target, false); break
            }
        }
    }
}
