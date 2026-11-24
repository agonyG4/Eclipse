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

    Shared.ShellMaterialTheme { id: material; typographySurface: "spotlight" }

    readonly property Item blurItem: backdrop
    readonly property real blurRadius: 0

    readonly property string fontFamily: material.fontFamily
    readonly property int columns: 7
    readonly property int rows: 5
    readonly property int pageSize: columns * rows

    property string query: ""
    property int selectedIndex: -1
    readonly property bool searching: query.trim().length > 0
    readonly property var source: searching ? StartMenuController.search(query) : StartMenuController.apps
    readonly property int pageCount: Math.max(1, Math.ceil(source.length / pageSize))

    // Grid geometry, after Launchpad: wide side margins, icons ~ 40% of a cell.
    readonly property real gridWidth: Math.min(width * 0.78, 1500)
    readonly property real gridHeight: Math.min(height - 260, gridWidth * 0.62)
    readonly property real cellWidth: gridWidth / columns
    readonly property real cellHeight: gridHeight / rows
    readonly property int iconSize: Math.round(Math.max(48, Math.min(112, Math.min(cellWidth * 0.62, cellHeight * 0.66))))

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
        const index = root.selectedIndex >= 0 ? root.selectedIndex : (root.searching ? 0 : -1)
        if (index >= 0 && index < root.source.length)
            StartMenuController.launch(root.source[index].id)
    }

    onQueryChanged: {
        selectedIndex = searching ? 0 : -1
        pages.currentIndex = 0
    }

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (!StartMenuController.open)
                return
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

    Item {
        id: content
        anchors.fill: parent
        clip: true

        WheelHandler { onWheel: event => root.wheelPage(event) }
        opacity: StartMenuController.open ? 1 : 0
        scale: StartMenuController.open ? 1 : 1.08
        Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

        // Search field.
        Rectangle {
            id: searchField
            anchors.horizontalCenter: parent.horizontalCenter
            y: 64
            width: 260
            height: 30
            radius: 8
            color: Qt.rgba(1, 1, 1, searchInput.activeFocus && root.searching ? 0.24 : 0.16)
            border.color: Qt.rgba(1, 1, 1, 0.22)
            border.width: 1

            MouseArea { anchors.fill: parent; onClicked: searchInput.forceActiveFocus() }

            Row {
                id: placeholder
                anchors.centerIn: parent
                spacing: 6
                visible: searchInput.text.length === 0
                StartGlyph {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    size: 14
                    color: Qt.rgba(1, 1, 1, 0.7)
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.tr("shell.startmenu.search", "Search")
                    color: Qt.rgba(1, 1, 1, 0.7)
                    font.family: root.fontFamily
                    font.pixelSize: 14
                }
            }

            StartGlyph {
                visible: searchInput.text.length > 0
                x: 9
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                size: 14
                color: Qt.rgba(1, 1, 1, 0.8)
            }

            TextInput {
                id: searchInput
                x: 30
                width: parent.width - 40
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                selectionColor: Qt.rgba(1, 1, 1, 0.35)
                font.family: root.fontFamily
                font.pixelSize: 14
                clip: true
                onTextChanged: root.query = text
                Keys.onEscapePressed: {
                    if (text.length > 0)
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
        }

        ListView {
            id: pages
            x: Math.round((parent.width - root.gridWidth) / 2)
            y: Math.round(searchField.y + searchField.height + Math.max(40, (parent.height - root.gridHeight - 200) / 2))
            width: root.gridWidth
            height: root.gridHeight
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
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
                visible: overlap > 0
                opacity: Math.min(1, Math.max(0, overlap / Math.max(1, pages.sideMargin)))

                // Empty page space closes Launchpad, like on macOS.
                MouseArea {
                    anchors.fill: parent
                    onClicked: StartMenuController.close()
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
                            width: root.cellWidth
                            height: root.cellHeight

                            Rectangle {
                                anchors.centerIn: icon
                                width: root.iconSize + 18
                                height: root.iconSize + 18
                                radius: 22
                                color: Qt.rgba(1, 1, 1, 0.18)
                                visible: cell.selected
                            }

                            StartAppIcon {
                                id: icon
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: Math.round((parent.height - root.iconSize - 24) / 2)
                                app: cell.modelData
                                size: root.iconSize
                                opacity: cellArea.pressed ? 0.6 : 1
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
                                onClicked: mouse => {
                                    if (mouse.button === Qt.RightButton) {
                                        const p = mapToItem(root, mouse.x, mouse.y)
                                        root.appMenu(cell.modelData, p.x, p.y)
                                    } else {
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
