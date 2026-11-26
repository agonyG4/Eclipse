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
    readonly property var visibleApps: {
        let apps = searching ? StartMenuController.search(query)
            : category === "" && mode === "grid" ? StartMenuController.launchpadApps
            : StartMenuController.apps
        if (category !== "")
            apps = apps.filter(app => app.category === category)
        return apps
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
        if (apps.length > 0)
            StartMenuController.launch(apps[Math.max(0, Math.min(root.selectedIndex, apps.length - 1))].id)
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
        enabled: StartMenuController.open && !root.searching && root.category === "" && root.mode === "grid"
        indexAt: function(point) {
            const local = grid.mapFromItem(root, point.x, point.y)
            if (local.x < 0 || local.x >= grid.width || local.y < 0 || local.y >= grid.height)
                return -1
            const column = Math.min(grid.columns - 1, Math.floor(local.x / grid.cellWidth))
            const row = Math.floor((local.y + grid.contentY - grid.originY) / grid.cellHeight)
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
                width: moreButton.x - x - 12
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
                    text: root.category === "" ? root.tr("shell.startmenu.search_apps", "Search Apps")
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
                    moreMenu.popup(p.x - moreMenu.menuWidth, p.y, [
                        { text: root.tr("shell.startmenu.view_grid", "Grid"),
                          glyph: root.mode === "grid" ? "check" : "", action: "grid" },
                        { text: root.tr("shell.startmenu.view_list", "List"),
                          glyph: root.mode === "list" ? "check" : "", action: "list" }
                    ])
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
            visible: !root.searching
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
                        onActivated: StartMenuController.launch(cell.modelData.id)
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
                    onActivated: StartMenuController.launch(row.modelData.id)
                    onContextRequested: (x, y) => {
                        const p = row.mapToItem(root, x, y)
                        root.appMenu(row.modelData, p.x, p.y)
                    }
                }
            }

            Text {
                visible: root.searching && root.visibleApps.length === 0
                anchors.horizontalCenter: parent.horizontalCenter
                y: 48
                text: root.tr("shell.startmenu.no_results", "No results for \"%1\"").replace("%1", root.query.trim())
                color: root.textSecondary
                font: shellMaterial.typography.font("body")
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
            root.mode = action
            root.focusSearch()
        }
    }

    Shared.ShellReorderGhost {
        reorderModel: appReorder
        app: appReorder.active ? (root.visibleApps)[appReorder.dragIndex] : null
        size: grid.iconSize
    }
}
