pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared
import "../components"

// "Launcher", after the macOS 27 Apps window in Spotlight: a centred glass
// panel over the desktop. The header holds the Apps glyph, the search field
// (filtered by the category chips below it) and the More button (Grid
// or List). Categories sit along the top; the grid keeps the user's order
// (shared with Launchpad) and can be rearranged by dragging.
Item {
    id: root

    Shared.ShellMaterialTheme { id: shellMaterial; typographySurface: "spotlight" }

    readonly property Item blurItem: blurProxy
    readonly property real blurRadius: panel.radius * blurProxy.blurScale

    readonly property string fontFamily: shellMaterial.fontFamily
    readonly property color textMain: shellMaterial.textMain
    readonly property color textSecondary: shellMaterial.textSecondary

    // "grid" or "list".
    property string mode: "grid"
    property string category: ""
    property string query: ""
    property int selectedIndex: 0
    // The selection ring shows once the keyboard is used, or while searching.
    property bool keyboardSelection: false
    readonly property bool searching: query.trim().length > 0
    readonly property bool showSelection: keyboardSelection || searching
    // Edit mode: icons wiggle and carry a remove (hide) badge, as in Launchpad.
    property bool editing: false
    // The apps the user hid, each with a badge that shows it again.
    property bool showHidden: false
    readonly property var visibleApps: {
        if (showHidden)
            return StartMenuController.hiddenApps
        let apps = searching ? StartMenuController.search(query)
            : category === "" && mode === "grid" ? StartMenuController.launchpadApps
            : StartMenuController.apps
        if (category !== "")
            apps = apps.filter(app => app.category === category)
        return apps
    }

    // Recently opened apps above the grid ("" category, grid, not searching).
    readonly property var recentApps: StartMenuController.recent.slice(0, 7)
    readonly property bool showRecents: mode === "grid" && !searching && category === ""
        && !editing && !showHidden && recentApps.length > 0

    // While searching: shell actions and files below the apps.
    readonly property var systemActions: [
        { key: "settings", glyph: "settings", text: tr("shell.startmenu.settings", "Settings"), words: "settings preferences control" },
        { key: "lock", glyph: "lock", text: tr("shell.startmenu.lock", "Lock"), words: "lock screen" },
        { key: "sleep", glyph: "sleep", text: tr("shell.startmenu.sleep", "Sleep"), words: "sleep suspend" },
        { key: "restart", glyph: "restart", text: tr("shell.startmenu.restart", "Restart"), words: "restart reboot" },
        { key: "shutdown", glyph: "power", text: tr("shell.startmenu.shutdown", "Shut down"), words: "shut down power off poweroff" },
        { key: "logout", glyph: "logout", text: tr("shell.startmenu.sign_out", "Sign out"), words: "sign out log out logout" },
        { key: "home", glyph: "folder", text: tr("shell.startmenu.home", "Home"), words: "home folder" },
        { key: "documents", glyph: "document", text: tr("shell.startmenu.documents", "Documents"), words: "documents folder" },
        { key: "downloads", glyph: "download", text: tr("shell.startmenu.downloads", "Downloads"), words: "downloads folder" },
        { key: "pictures", glyph: "pictures", text: tr("shell.startmenu.pictures", "Pictures"), words: "pictures images photos folder" },
        { key: "music", glyph: "music", text: tr("shell.startmenu.music", "Music"), words: "music audio folder" },
        { key: "videos", glyph: "videos", text: tr("shell.startmenu.videos", "Videos"), words: "videos movies folder" }
    ]
    function folded(text) {
        return String(text).toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "")
    }
    readonly property var actionResults: {
        if (!searching || showHidden)
            return []
        const needle = folded(query.trim())
        return systemActions.filter(action => {
            const words = folded(action.text + " " + action.words).split(/\s+/)
            return words.some(word => word.startsWith(needle)) || folded(action.text).startsWith(needle)
        }).slice(0, 4)
    }
    readonly property var fileResults: {
        StartMenuController.fileIndexRevision
        return searching && !showHidden && category === "" ? StartMenuController.searchFiles(query, 6) : []
    }
    // Apps first, then actions, then files: one list for the keyboard.
    readonly property int extrasCount: actionResults.length + fileResults.length

    function runAction(key) {
        switch (key) {
        case "settings": StartMenuController.openSettings(); break
        case "lock": case "sleep": case "restart": case "shutdown": case "logout":
            StartMenuController.power(key); break
        default: StartMenuController.openFolder(key)
        }
    }

    // The freedesktop main categories (StartMenuController files each app).
    readonly property var categoryOrder: ["utilities", "development", "education", "games", "graphics", "internet", "multimedia", "office", "science", "settings", "system", "other"]
    readonly property var categories: {
        const present = {}
        const apps = StartMenuController.apps
        for (let i = 0; i < apps.length; ++i)
            present[apps[i].category] = true
        return categoryOrder.filter(key => present[key])
    }

    // Leave the taskbar (or the Dock) uncovered at the bottom.
    readonly property int bottomReserve: typeof DockController !== "undefined" && DockController
        && DockController.taskbar ? DockController.taskbarHeight : 0

    function tr(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    function categoryName(key) {
        switch (key) {
        case "utilities": return tr("shell.startmenu.category.utilities", "Utilities")
        case "development": return tr("shell.startmenu.category.development", "Development")
        case "education": return tr("shell.startmenu.category.education", "Education")
        case "games": return tr("shell.startmenu.category.games", "Games")
        case "graphics": return tr("shell.startmenu.category.graphics", "Graphics")
        case "internet": return tr("shell.startmenu.category.internet", "Internet")
        case "multimedia": return tr("shell.startmenu.category.multimedia", "Multimedia")
        case "office": return tr("shell.startmenu.category.office", "Office")
        case "science": return tr("shell.startmenu.category.science", "Science")
        case "settings": return tr("shell.startmenu.category.settings", "Settings")
        case "system": return tr("shell.startmenu.category.system", "System")
        default: return tr("shell.startmenu.category.other", "Other")
        }
    }

    Keys.onEscapePressed: root.handleEscape()

    function handleEscape() {
        if (moreMenu.visible)
            moreMenu.dismiss()
        else if (root.editing || root.showHidden)
            root.finishEditing()
        else if (searchInput.text.length > 0)
            searchInput.text = ""
        else if (root.category !== "")
            root.category = ""
        else
            StartMenuController.close()
    }

    function focusSearch() {
        searchInput.forceActiveFocus()
    }

    function moveSelection(step) {
        const count = root.visibleApps.length
        if (count === 0)
            return
        root.selectedIndex = root.keyboardSelection || root.searching
            ? Math.max(0, Math.min(count - 1, root.selectedIndex + step)) : 0
        root.keyboardSelection = true
        if (root.mode === "list")
            list.positionViewAtIndex(root.selectedIndex, ListView.Contain)
        else
            grid.positionViewAtIndex(root.selectedIndex, GridView.Contain)
    }

    function launchSelected() {
        const apps = root.visibleApps
        if (root.editing || root.showHidden)
            return
        if (apps.length > 0)
            StartMenuController.launch(apps[Math.max(0, Math.min(root.selectedIndex, apps.length - 1))].id)
        else if (root.actionResults.length > 0)
            root.runAction(root.actionResults[0].key)
        else if (root.fileResults.length > 0)
            StartMenuController.openFile(root.fileResults[0].path)
    }

    function finishEditing() {
        root.editing = false
        root.showHidden = false
        root.focusSearch()
    }

    function appMenu(app, x, y) {
        ContextMenuController.presentStartApp(app.id, Math.round(x), Math.round(y), Screen.name, false)
    }

    function showCategory(key) {
        root.category = key
        grid.positionViewAtBeginning()
        list.positionViewAtBeginning()
    }

    onQueryChanged: selectedIndex = 0
    onCategoryChanged: selectedIndex = 0
    onModeChanged: selectedIndex = 0

    function resetView() {
        root.editing = false
        root.showHidden = false
        searchInput.text = ""
        moreMenu.dismiss()
        root.category = ""
        root.selectedIndex = 0
        root.keyboardSelection = false
        grid.cancelFlick()
        grid.positionViewAtBeginning()
        list.cancelFlick()
        list.positionViewAtBeginning()
        categoryStrip.positionViewAtBeginning()
    }

    Shared.ShellReorderModel {
        id: appReorder
        viewport: root
        enabled: StartMenuController.open && !root.searching && !root.showHidden
            && root.category === "" && root.mode === "grid"
        indexAt: function(point) {
            const local = grid.mapFromItem(root, point.x, point.y)
            if (local.x < 0 || local.x >= grid.width || local.y < 0 || local.y >= grid.height)
                return -1
            const column = Math.min(grid.columns - 1, Math.floor(local.x / grid.cellWidth))
            // Items start at content y 0; the Recent header sits above it.
            const row = Math.max(0, Math.floor((local.y + grid.contentY) / grid.cellHeight))
            return Math.min(root.visibleApps.length - 1, row * grid.columns + column)
        }
        // Dragging out of the menu pins to the Dock (not the taskbar).
        externalTarget: typeof DockController !== "undefined" && DockController
            && DockController.enabled && !DockController.taskbar ? DockController : null
        onExternalDropped: StartMenuController.close()
        onMoveRequested: (id, target) => StartMenuController.moveLaunchpadApp(id, target)
    }

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            appReorder.cancel()
            if (StartMenuController.open)
                root.resetView()
        }
    }

    // Typhon's blur is all-or-nothing, so it cannot fade with the panel.
    // It follows the panel at once on open; on close its region collapses
    // toward the panel's centre and reaches zero with the fade.
    Item {
        id: blurProxy
        readonly property real blurScale: StartMenuController.open ? panel.scale : panel.scale * panel.opacity
        width: panel.width * blurScale
        height: panel.height * blurScale
        x: panel.x + (panel.width - width) / 2
        y: panel.y + (panel.height - height) / 2
        visible: width >= 1 && height >= 1
    }

    Shared.ShellCard {
        id: panel
        objectName: "launcherPanel"
        material: shellMaterial
        cardRadius: shellMaterial.tokens.value("spotlightRadius", 24)
        clip: true

        width: Math.min(860, root.width - 48)
        height: Math.min(600, root.height - root.bottomReserve - 96)
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - root.bottomReserve - height) * 0.45)

        opacity: StartMenuController.open ? 1 : 0
        scale: StartMenuController.open ? 1 : Shared.Motion.number("startMenu.launcher.close", "scale")
        Behavior on opacity { NumberAnimation { duration: StartMenuController.open ? Shared.Motion.duration("startMenu.launcher.fadeOpen") : Shared.Motion.duration("startMenu.launcher.fadeClose"); easing: StartMenuController.open ? Shared.Motion.curve("startMenu.launcher.fadeOpen") : Shared.Motion.curve("startMenu.launcher.fadeClose") } }
        Behavior on scale { NumberAnimation { duration: StartMenuController.open ? Shared.Motion.duration("startMenu.launcher.open") : Shared.Motion.duration("startMenu.launcher.close"); easing: StartMenuController.open ? Shared.Motion.curve("startMenu.launcher.open") : Shared.Motion.curve("startMenu.launcher.close") } }

        // Clicks on the panel never reach the close catcher.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }

        // Header: Apps glyph, search, More.
        Item {
            id: header
            width: parent.width
            height: 56

            Shared.ShellActionGlyph {
                id: appsGlyph
                x: 22
                anchors.verticalCenter: parent.verticalCenter
                name: "apps"
                size: 20
                color: shellMaterial.iconMain
            }

            TextInput {
                id: searchInput
                objectName: "launcherSearchInput"
                x: appsGlyph.x + appsGlyph.width + 14
                anchors.verticalCenter: parent.verticalCenter
                width: (doneButton.visible ? doneButton.x : moreButton.x) - x - 12
                readOnly: root.showHidden
                height: 32
                clip: true
                focus: true
                verticalAlignment: TextInput.AlignVCenter
                renderType: TextInput.NativeRendering
                font: shellMaterial.typography.font("title")
                color: root.textMain
                selectionColor: shellMaterial.tokens.value("accent", shellMaterial.iconAccent)
                selectedTextColor: shellMaterial.tokens.value("accentForeground", "white")
                onTextChanged: root.query = text

                Text {
                    anchors.fill: parent
                    verticalAlignment: Text.AlignVCenter
                    visible: searchInput.text.length === 0
                    text: root.showHidden ? root.tr("shell.startmenu.hidden_apps", "Hidden Apps")
                        : root.category === "" ? root.tr("shell.startmenu.search_apps", "Search Apps")
                        : root.tr("shell.startmenu.search_in", "Search in %1").replace("%1", root.categoryName(root.category))
                    color: root.textSecondary
                    font: searchInput.font
                    renderType: Text.NativeRendering
                }

                Keys.onEscapePressed: root.handleEscape()
                Keys.onReturnPressed: root.launchSelected()
                Keys.onEnterPressed: root.launchSelected()
                Keys.onDownPressed: root.moveSelection(root.mode === "list" ? 1 : grid.columns)
                Keys.onUpPressed: root.moveSelection(root.mode === "list" ? -1 : -grid.columns)
                Keys.onRightPressed: event => {
                    if (cursorPosition < text.length) { event.accepted = false; return }
                    root.moveSelection(1)
                }
                Keys.onLeftPressed: event => {
                    if (cursorPosition > 0) { event.accepted = false; return }
                    root.moveSelection(-1)
                }
            }

            Shared.ShellActionItem {
                id: doneButton
                objectName: "launcherDoneButton"
                visible: root.editing || root.showHidden
                accessibleName: doneText.text
                anchors.right: moreButton.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                width: doneText.implicitWidth + 28
                height: 30
                radius: 15
                color: pressed ? Qt.darker(shellMaterial.iconAccent, 1.15) : shellMaterial.iconAccent
                Text {
                    id: doneText
                    anchors.centerIn: parent
                    text: root.tr("shell.startmenu.done", "Done")
                    color: shellMaterial.tokens.value("accentForeground", "white")
                    font.family: shellMaterial.typography.font("caption").family
                    font.pixelSize: shellMaterial.typography.font("caption").pixelSize
                    font.weight: Font.DemiBold
                }
                onActivated: root.finishEditing()
            }

            Shared.ShellActionItem {
                id: moreButton
                objectName: "launcherMoreButton"
                accessibleName: root.tr("shell.startmenu.more", "More")
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                width: 32
                height: 32
                radius: 16
                color: pressed ? shellMaterial.pressed : (hovered || moreMenu.visible) ? shellMaterial.hover : "transparent"
                Shared.ShellActionGlyph {
                    anchors.centerIn: parent
                    name: "more"
                    size: 18
                    strokeWidth: 2.6
                    color: shellMaterial.iconMain
                }
                onActivated: {
                    const p = moreButton.mapToItem(root, moreButton.width, moreButton.height + 6)
                    const hidden = StartMenuController.hiddenApps.length
                    const items = [
                        { text: root.tr("shell.startmenu.view_grid", "Grid"),
                          glyph: root.mode === "grid" ? "check" : "", action: "grid" },
                        { text: root.tr("shell.startmenu.view_list", "List"),
                          glyph: root.mode === "list" ? "check" : "", action: "list" },
                        {},
                        { text: root.tr("shell.startmenu.edit_apps", "Edit Apps"),
                          glyph: root.editing ? "check" : "minus", action: "edit" }
                    ]
                    if (hidden > 0)
                        items.push({ text: root.tr("shell.startmenu.show_hidden", "Hidden Apps (%1)").replace("%1", hidden),
                                     glyph: root.showHidden ? "check" : "eye", action: "hidden" })
                    moreMenu.popup(p.x - moreMenu.menuWidth, p.y, items)
                }
            }

            Rectangle {
                x: 16
                width: parent.width - 32
                height: 1
                anchors.bottom: parent.bottom
                color: shellMaterial.separator
            }
        }

        // Categories along the top of the window.
        ListView {
            id: categoryStrip
            visible: !root.searching && !root.showHidden
            x: 16
            y: header.height + 10
            width: parent.width - 32
            height: visible ? 30 : 0
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            // "" is All apps.
            model: [""].concat(root.categories)
            delegate: Shared.ShellActionItem {
                id: chip
                required property string modelData
                readonly property bool selected: root.category === modelData
                accessibleName: chipText.text
                width: chipText.implicitWidth + 24
                height: 30
                radius: 15
                color: selected ? shellMaterial.active : pressed ? shellMaterial.pressed
                    : hovered ? shellMaterial.hover : shellMaterial.surface
                border.width: selected ? 1 : 0
                border.color: shellMaterial.borderHover
                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: chip.modelData === "" ? root.tr("shell.startmenu.category.all", "All")
                        : root.categoryName(chip.modelData)
                    color: root.textMain
                    font.family: shellMaterial.typography.font("caption").family
                    font.pixelSize: shellMaterial.typography.font("caption").pixelSize
                    font.weight: chip.selected ? Font.DemiBold : Font.Normal
                }
                // Clicking the selected category goes back to All.
                onActivated: root.showCategory(chip.selected ? "" : chip.modelData)
            }
        }

        Item {
            id: body
            x: 16
            y: categoryStrip.visible ? categoryStrip.y + categoryStrip.height + 8 : header.height + 8
            width: parent.width - 32
            height: parent.height - y - 12

            GridView {
                id: grid
                objectName: "launcherGrid"
                readonly property int columns: 7
                readonly property int iconSize: 60
                visible: root.mode === "grid"
                anchors.fill: parent
                cellWidth: Math.floor(width / columns)
                cellHeight: iconSize + 46
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: !appReorder.active
                model: root.visibleApps
                currentIndex: root.selectedIndex
                highlightFollowsCurrentItem: false
                header: root.showRecents ? recentsHeader : null
                // The header sits above item 0: show it whenever it comes back.
                onHeaderItemChanged: Qt.callLater(grid.positionViewAtBeginning)
                footer: root.extrasCount > 0 ? extrasFooter : null

                delegate: Item {
                    id: cell
                    required property var modelData
                    required property int index
                    readonly property bool selected: root.showSelection && index === root.selectedIndex
                    width: grid.cellWidth
                    height: grid.cellHeight
                    z: cellDrag.active ? 2 : 1

                    // While an icon is dragged the others slide toward the
                    // slot it would land in.
                    readonly property int slot: appReorder.slot(index)
                    property real slotX: (slot % grid.columns - index % grid.columns) * grid.cellWidth
                    property real slotY: (Math.floor(slot / grid.columns) - Math.floor(index / grid.columns)) * grid.cellHeight
                    Behavior on slotX {
                        enabled: appReorder.active
                        NumberAnimation { duration: Shared.Motion.duration("startMenu.launchpad.reorder"); easing: Shared.Motion.curve("startMenu.launchpad.reorder") }
                    }
                    Behavior on slotY {
                        enabled: appReorder.active
                        NumberAnimation { duration: Shared.Motion.duration("startMenu.launchpad.reorder"); easing: Shared.Motion.curve("startMenu.launchpad.reorder") }
                    }
                    transform: Translate {
                        x: cell.slotX
                        y: cell.slotY
                    }
                    // The ghost carries the dragged app; its slot stays empty.
                    opacity: cellDrag.active ? 0 : 1

                    // Edit mode wiggle, out of phase from icon to icon.
                    readonly property bool wiggling: root.editing || root.showHidden
                    rotation: 0
                    SequentialAnimation on rotation {
                        running: cell.wiggling && !cellDrag.active
                        loops: Animation.Infinite
                        onRunningChanged: if (!running) cell.rotation = 0
                        PauseAnimation { duration: (cell.index * 37) % 90 }
                        NumberAnimation { from: 0; to: -1.6; duration: 70; easing.type: Easing.InOutSine }
                        NumberAnimation { from: -1.6; to: 1.6; duration: 140; easing.type: Easing.InOutSine }
                        NumberAnimation { from: 1.6; to: 0; duration: 70; easing.type: Easing.InOutSine }
                    }

                    Rectangle {
                        anchors.centerIn: icon
                        width: grid.iconSize + 16
                        height: grid.iconSize + 16
                        radius: 18
                        color: cell.selected ? shellMaterial.active
                            : cellAction.hovered && !appReorder.active ? shellMaterial.hover : "transparent"
                    }

                    Shared.ShellAppEntryIcon {
                        id: icon
                        y: 12
                        anchors.horizontalCenter: parent.horizontalCenter
                        app: cell.modelData
                        size: grid.iconSize
                        scale: cellAction.pressed ? Shared.Motion.number("startMenu.launcher.tile", "pressScale") : 1
                        Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("startMenu.launcher.tile"); easing: Shared.Motion.curve("startMenu.launcher.tile") } }
                    }

                    Text {
                        anchors.top: icon.bottom
                        anchors.topMargin: 8
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: parent.width - 10
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: cell.modelData.name
                        color: root.textMain
                        font: shellMaterial.typography.font("caption")
                    }

                    Shared.ShellActionItem {
                        id: cellAction
                        anchors.fill: parent
                        acceptsContextMenu: true
                        accessibleName: cell.modelData.name
                        onActivated: {
                            if (root.showHidden)
                                StartMenuController.setHidden(cell.modelData.id, false)
                            else if (!root.editing)
                                StartMenuController.launch(cell.modelData.id)
                        }
                        onContextRequested: (x, y) => {
                            const p = cellAction.mapToItem(root, x, y)
                            root.appMenu(cell.modelData, p.x, p.y)
                        }

                        Shared.ShellReorderDrag {
                            id: cellDrag
                            reorderModel: appReorder
                            itemIndex: cell.index
                            itemId: cell.modelData ? cell.modelData.id : ""
                        }
                    }

                    // Remove (hide) in edit mode, show again among hidden apps.
                    Shared.ShellActionItem {
                        id: badge
                        visible: cell.wiggling
                        accessibleName: root.showHidden ? root.tr("shell.startmenu.unhide_app", "Show in Start")
                            : root.tr("shell.startmenu.hide_app", "Hide from Start")
                        x: icon.x - 7
                        y: icon.y - 7
                        width: 22
                        height: 22
                        radius: 11
                        color: pressed ? shellMaterial.pressed : shellMaterial.surfaceElevated
                        border.width: 1
                        border.color: shellMaterial.border
                        scale: visible ? 1 : 0.4
                        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutBack } }
                        Shared.ShellActionGlyph {
                            anchors.centerIn: parent
                            name: root.showHidden ? "plus" : "minus"
                            size: 12
                            strokeWidth: 2.4
                            color: shellMaterial.textMain
                        }
                        onActivated: StartMenuController.setHidden(cell.modelData.id, !root.showHidden)
                    }
                }
            }

            ListView {
                id: list
                objectName: "launcherList"
                visible: root.mode === "list"
                anchors.fill: parent
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.visibleApps
                currentIndex: root.selectedIndex
                footer: root.extrasCount > 0 ? extrasFooter : null

                delegate: Shared.ShellActionItem {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool selected: root.showSelection && index === root.selectedIndex
                    width: list.width
                    height: 44
                    radius: shellMaterial.controlRadius
                    acceptsContextMenu: true
                    accessibleName: modelData.name
                    color: selected ? shellMaterial.active : (hovered || activeFocus) ? shellMaterial.hover : "transparent"

                    Shared.ShellAppEntryIcon {
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                        app: row.modelData
                        size: 30
                    }
                    Text {
                        x: 52
                        anchors.verticalCenter: parent.verticalCenter
                        width: categoryLabel.x - x - 12
                        elide: Text.ElideRight
                        text: row.modelData.name
                        color: root.textMain
                        font: shellMaterial.typography.font("body")
                    }
                    Text {
                        id: categoryLabel
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.categoryName(row.modelData.category)
                        color: root.textSecondary
                        font: shellMaterial.typography.font("caption")
                    }
                    onActivated: root.showHidden ? StartMenuController.setHidden(row.modelData.id, false)
                        : StartMenuController.launch(row.modelData.id)
                    onContextRequested: (x, y) => {
                        const p = row.mapToItem(root, x, y)
                        root.appMenu(row.modelData, p.x, p.y)
                    }
                }
            }

            Text {
                visible: root.searching && root.visibleApps.length === 0 && root.extrasCount === 0
                anchors.horizontalCenter: parent.horizontalCenter
                y: 48
                text: root.tr("shell.startmenu.no_results", "No results for \"%1\"").replace("%1", root.query.trim())
                color: root.textSecondary
                font: shellMaterial.typography.font("body")
            }
        }
    }

    // "Recent" row above the grid.
    Component {
        id: recentsHeader
        Item {
            width: grid.width
            height: 32 + grid.cellHeight + 6
            Text {
                x: 8
                y: 6
                text: root.tr("shell.startmenu.recent", "Recent")
                color: root.textSecondary
                font.family: shellMaterial.typography.font("caption").family
                font.pixelSize: shellMaterial.typography.font("caption").pixelSize
                font.weight: Font.DemiBold
            }
            Row {
                y: 32
                Repeater {
                    model: root.recentApps
                    delegate: Shared.ShellActionItem {
                        id: recentCell
                        required property var modelData
                        width: grid.cellWidth
                        height: grid.cellHeight
                        acceptsContextMenu: true
                        accessibleName: modelData.name
                        color: "transparent"
                        Rectangle {
                            anchors.centerIn: recentIcon
                            width: grid.iconSize + 16
                            height: grid.iconSize + 16
                            radius: 18
                            color: recentCell.hovered ? shellMaterial.hover : "transparent"
                        }
                        Shared.ShellAppEntryIcon {
                            id: recentIcon
                            y: 12
                            anchors.horizontalCenter: parent.horizontalCenter
                            app: recentCell.modelData
                            size: grid.iconSize
                        }
                        Text {
                            anchors.top: recentIcon.bottom
                            anchors.topMargin: 8
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: parent.width - 10
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: recentCell.modelData.name
                            color: root.textMain
                            font: shellMaterial.typography.font("caption")
                        }
                        onActivated: StartMenuController.launch(recentCell.modelData.id)
                        onContextRequested: (x, y) => {
                            const p = recentCell.mapToItem(root, x, y)
                            root.appMenu(recentCell.modelData, p.x, p.y)
                        }
                    }
                }
            }
            Rectangle {
                x: 8
                width: parent.width - 16
                height: 1
                anchors.bottom: parent.bottom
                color: shellMaterial.separator
            }
        }
    }

    // Actions and files under the app results.
    Component {
        id: extrasFooter
        Column {
            width: root.mode === "list" ? list.width : grid.width
            topPadding: 6
            spacing: 2
            Repeater {
                model: [
                    { title: root.tr("shell.startmenu.actions", "Actions"), items: root.actionResults, files: false },
                    { title: root.tr("shell.startmenu.files", "Files"), items: root.fileResults, files: true }
                ]
                delegate: Column {
                    id: section
                    required property var modelData
                    width: parent.width
                    visible: modelData.items.length > 0
                    spacing: 2
                    Text {
                        x: 8
                        height: 28
                        verticalAlignment: Text.AlignBottom
                        text: section.modelData.title
                        color: root.textSecondary
                        font.family: shellMaterial.typography.font("caption").family
                        font.pixelSize: shellMaterial.typography.font("caption").pixelSize
                        font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: section.modelData.items
                        delegate: Shared.ShellActionItem {
                            id: extra
                            required property var modelData
                            width: section.width
                            height: 40
                            radius: shellMaterial.controlRadius
                            accessibleName: section.modelData.files ? modelData.name : modelData.text
                            color: pressed ? shellMaterial.pressed : hovered ? shellMaterial.hover : "transparent"
                            Shared.ShellActionGlyph {
                                visible: !section.modelData.files
                                x: 14
                                anchors.verticalCenter: parent.verticalCenter
                                name: section.modelData.files ? "" : extra.modelData.glyph
                                size: 18
                                color: shellMaterial.iconMain
                            }
                            Shared.ShellAppEntryIcon {
                                visible: section.modelData.files
                                x: 9
                                anchors.verticalCenter: parent.verticalCenter
                                app: section.modelData.files ? ({ name: extra.modelData.name, icon: extra.modelData.icon }) : null
                                size: 28
                            }
                            Text {
                                id: extraName
                                x: 48
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, parent.width - x - 16)
                                elide: Text.ElideMiddle
                                text: section.modelData.files ? extra.modelData.name : extra.modelData.text
                                color: root.textMain
                                font: shellMaterial.typography.font("body")
                            }
                            Text {
                                visible: section.modelData.files
                                anchors.left: extraName.right
                                anchors.leftMargin: 10
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideMiddle
                                text: section.modelData.files ? extra.modelData.folder : ""
                                color: root.textSecondary
                                font: shellMaterial.typography.font("caption")
                            }
                            onActivated: section.modelData.files ? StartMenuController.openFile(extra.modelData.path)
                                : root.runAction(extra.modelData.key)
                        }
                    }
                }
            }
        }
    }

    Shared.ShellActionPopup {
        id: moreMenu
        dark: !shellMaterial.isLight
        menuWidth: 180
        menuRadius: shellMaterial.radiusLarge
        menuColor: shellMaterial.surfaceElevated
        strokeColor: shellMaterial.border
        hoverColor: shellMaterial.hover
        glyphColor: shellMaterial.iconActive
        textColor: shellMaterial.textMain
        fontFamily: root.fontFamily
        onTriggered: action => {
            if (action === "edit") {
                root.showHidden = false
                root.editing = !root.editing
            } else if (action === "hidden") {
                root.editing = false
                root.showHidden = !root.showHidden
                searchInput.text = ""
            } else {
                root.mode = action
            }
            grid.positionViewAtBeginning()
            list.positionViewAtBeginning()
            root.focusSearch()
        }
    }

    Shared.ShellReorderGhost {
        reorderModel: appReorder
        app: appReorder.active ? (root.visibleApps)[appReorder.dragIndex] : null
        size: grid.iconSize
    }
}
