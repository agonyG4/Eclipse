pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Astrea.Shared as Shared
import "../components"

// "Launcher", after the macOS Apps launcher that replaced Launchpad: a glass
// search capsule over the blurred desktop and three ways to browse — every
// app in one scrolling grid, App Library-style category cards, or a list.
// Typing searches across all of them.
Item {
    id: root

    Shared.ShellMaterialTheme { id: shellMaterial; typographySurface: "spotlight" }

    readonly property Item blurItem: backdrop
    readonly property real blurRadius: 0

    readonly property string fontFamily: shellMaterial.fontFamily
    readonly property color glassFill: Qt.rgba(1, 1, 1, 0.10)
    readonly property color glassStroke: Qt.rgba(1, 1, 1, 0.20)
    readonly property color textMain: "white"
    readonly property color textSecondary: Qt.rgba(1, 1, 1, 0.62)

    // "grid", "categories" or "list".
    property string mode: "grid"
    property string category: ""
    property string query: ""
    property int selectedIndex: 0
    readonly property bool searching: query.trim().length > 0
    readonly property var visibleApps: {
        if (searching)
            return StartMenuController.search(query)
        // The full grid keeps the user's order, shared with Launchpad.
        if (category === "" && mode === "grid")
            return StartMenuController.launchpadApps
        const apps = StartMenuController.apps
        return category === "" ? apps : apps.filter(app => app.category === category)
    }

    StartReorder {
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
        onMoveRequested: (id, target) => StartMenuController.moveLaunchpadApp(id, target)
    }

    readonly property var categoryOrder: ["productivity", "creativity", "social", "entertainment",
        "information", "utilities", "developer", "education", "games", "other"]
    readonly property var categories: {
        const groups = {}
        const apps = StartMenuController.apps
        for (let i = 0; i < apps.length; ++i) {
            const key = apps[i].category
            if (!groups[key])
                groups[key] = []
            groups[key].push(apps[i])
        }
        const result = []
        if (StartMenuController.recent.length > 0)
            result.push({ key: "recent", apps: StartMenuController.recent })
        for (let i = 0; i < categoryOrder.length; ++i) {
            const key = categoryOrder[i]
            if (groups[key])
                result.push({ key: key, apps: groups[key] })
        }
        return result
    }

    readonly property real contentWidth: Math.min(width * 0.74, 1240)
    // Leave the taskbar (or the Dock) uncovered at the bottom.
    readonly property int bottomReserve: typeof DockController !== "undefined" && DockController
        && DockController.taskbar ? DockController.taskbarHeight + 16 : 24

    function tr(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    function categoryName(key) {
        switch (key) {
        case "recent": return tr("shell.startmenu.category.recent", "Recents")
        case "productivity": return tr("shell.startmenu.category.productivity", "Productivity & Finance")
        case "creativity": return tr("shell.startmenu.category.creativity", "Creativity")
        case "social": return tr("shell.startmenu.category.social", "Social")
        case "entertainment": return tr("shell.startmenu.category.entertainment", "Entertainment")
        case "information": return tr("shell.startmenu.category.information", "Information & Reading")
        case "utilities": return tr("shell.startmenu.category.utilities", "Utilities")
        case "developer": return tr("shell.startmenu.category.developer", "Developer Tools")
        case "education": return tr("shell.startmenu.category.education", "Education")
        case "games": return tr("shell.startmenu.category.games", "Games")
        default: return tr("shell.startmenu.category.other", "Other")
        }
    }

    Keys.onEscapePressed: root.handleEscape()

    function handleEscape() {
        if (searchInput.text.length > 0)
            searchInput.text = ""
        else if (root.category !== "")
            root.category = ""
        else
            StartMenuController.close()
    }

    function focusSearch() {
        searchInput.forceActiveFocus()
    }

    function launchSelected() {
        const apps = root.visibleApps
        if (apps.length > 0)
            StartMenuController.launch(apps[Math.max(0, Math.min(root.selectedIndex, apps.length - 1))].id)
    }

    function appMenu(app, x, y) {
        ContextMenuController.presentStartApp(app.id, Math.round(x), Math.round(y), Screen.name, false)
    }

    onQueryChanged: selectedIndex = 0
    onModeChanged: category = ""

    function resetView() {
        searchInput.text = ""
        root.mode = "grid"
        root.category = ""
        root.selectedIndex = 0
        grid.cancelFlick()
        grid.positionViewAtBeginning()
        list.cancelFlick()
        list.positionViewAtBeginning()
        libraryView.cancelFlick()
        libraryView.contentY = libraryView.originY
    }

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            appReorder.cancel()
            if (StartMenuController.open)
                root.resetView()
        }
    }

    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: Qt.rgba(0.04, 0.05, 0.08, 0.30)
        opacity: StartMenuController.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: StartMenuController.open ? Shared.Motion.duration("startMenu.launcher.fadeOpen") : Shared.Motion.duration("startMenu.launcher.fadeClose"); easing: StartMenuController.open ? Shared.Motion.curve("startMenu.launcher.fadeOpen") : Shared.Motion.curve("startMenu.launcher.fadeClose") } }
    }

    Item {
        id: content
        anchors.fill: parent
        opacity: StartMenuController.open ? 1 : 0
        scale: StartMenuController.open ? 1 : Shared.Motion.number("startMenu.launcher.close", "scale")
        Behavior on opacity { NumberAnimation { duration: StartMenuController.open ? Shared.Motion.duration("startMenu.launcher.fadeOpen") : Shared.Motion.duration("startMenu.launcher.fadeClose"); easing: StartMenuController.open ? Shared.Motion.curve("startMenu.launcher.fadeOpen") : Shared.Motion.curve("startMenu.launcher.fadeClose") } }
        Behavior on scale { NumberAnimation { duration: StartMenuController.open ? Shared.Motion.duration("startMenu.launcher.open") : Shared.Motion.duration("startMenu.launcher.close"); easing: StartMenuController.open ? Shared.Motion.curve("startMenu.launcher.open") : Shared.Motion.curve("startMenu.launcher.close") } }

        // Search capsule and the view switcher.
        Row {
            id: topBar
            anchors.horizontalCenter: parent.horizontalCenter
            y: 56
            spacing: 12

            Shared.ShellSearchField {
                id: searchInput
                material: shellMaterial
                width: Math.min(560, root.width * 0.42)
                height: 46
                placeholderText: root.tr("shell.startmenu.search_apps", "Search Apps")
                onTextChanged: root.query = text
                Keys.onEscapePressed: root.handleEscape()
                Keys.onReturnPressed: root.launchSelected()
                Keys.onEnterPressed: root.launchSelected()
                Keys.onDownPressed: root.selectedIndex = Math.min(root.visibleApps.length - 1,
                    root.selectedIndex + (root.mode === "list" ? 1 : grid.columns))
                Keys.onUpPressed: root.selectedIndex = Math.max(0,
                    root.selectedIndex - (root.mode === "list" ? 1 : grid.columns))
                Keys.onRightPressed: event => {
                    if (cursorPosition < text.length) { event.accepted = false; return }
                    root.selectedIndex = Math.min(root.visibleApps.length - 1, root.selectedIndex + 1)
                }
                Keys.onLeftPressed: event => {
                    if (cursorPosition > 0) { event.accepted = false; return }
                    root.selectedIndex = Math.max(0, root.selectedIndex - 1)
                }
            }

            Glass {
                width: switcher.width + 8
                height: 46
                radius: 23

                Row {
                    id: switcher
                    x: 4
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Repeater {
                        model: [{ key: "grid", glyph: "grid" }, { key: "categories", glyph: "library" },
                                { key: "list", glyph: "list" }]
                        delegate: Rectangle {
                            id: modeButton
                            required property var modelData
                            readonly property bool active: root.mode === modelData.key
                            width: 46
                            height: 38
                            radius: 19
                            color: active ? Qt.rgba(1, 1, 1, 0.22)
                                : modeArea.containsMouse ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                            Behavior on color { ColorAnimation { duration: Shared.Motion.duration("startMenu.launcher.hoverColor"); easing: Shared.Motion.curve("startMenu.launcher.hoverColor") } }
                            Shared.ShellActionGlyph {
                                anchors.centerIn: parent
                                name: modeButton.modelData.glyph
                                size: 17
                                color: modeButton.active ? root.textMain : root.textSecondary
                            }
                            MouseArea {
                                id: modeArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    root.mode = modeButton.modelData.key
                                    root.focusSearch()
                                }
                            }
                        }
                    }
                }
            }
        }

        // A category opened from its card.
        Row {
            id: categoryHeader
            visible: root.category !== "" && !root.searching
            x: Math.round((parent.width - root.contentWidth) / 2) + 8
            y: topBar.y + topBar.height + 28
            spacing: 10
            height: visible ? 32 : 0

            Glass {
                width: 32
                height: 32
                radius: 16
                Shared.ShellActionGlyph {
                    anchors.centerIn: parent
                    name: "chevron-left"
                    size: 16
                    color: root.textMain
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { root.category = ""; root.mode = "categories" }
                }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.categoryName(root.category)
                color: root.textMain
                font.family: root.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
        }

        // Every app (or a category, or the search) in one grid.
        GridView {
            id: grid
            readonly property int columns: Math.max(4, Math.floor(root.contentWidth / 150))
            visible: root.searching ? root.mode !== "list" : (root.mode === "grid" || root.category !== "")
            x: Math.round((parent.width - root.contentWidth) / 2)
            y: categoryHeader.visible ? categoryHeader.y + categoryHeader.height + 20
                                      : topBar.y + topBar.height + 40
            width: root.contentWidth
            height: parent.height - y - root.bottomReserve
            cellWidth: width / columns
            cellHeight: 140
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: !appReorder.active
            model: root.visibleApps
            currentIndex: root.selectedIndex
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, GridView.Contain)

            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                width: grid.cellWidth
                height: grid.cellHeight
                z: cellDrag.active ? 2 : 1

                // While an icon is dragged the others slide toward the slot
                // it would land in (the view keeps laying them out by index).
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
                    x: cell.slotX + (cellDrag.active ? cellDrag.translation.x : 0)
                    y: cell.slotY + (cellDrag.active ? cellDrag.translation.y : 0)
                }

                Rectangle {
                    anchors.centerIn: icon
                    width: 96
                    height: 96
                    radius: 26
                    color: Qt.rgba(1, 1, 1, 0.16)
                    visible: cellAction.activeFocus || (root.searching && cell.index === root.selectedIndex)
                }

                Shared.ShellAppEntryIcon {
                    id: icon
                    y: 14
                    anchors.horizontalCenter: parent.horizontalCenter
                    app: cell.modelData
                    size: 76
                    scale: cellAction.pressed ? Shared.Motion.number("startMenu.launcher.tile", "pressScale") : cellAction.hovered ? Shared.Motion.number("startMenu.launcher.tile", "hoverScale") : 1
                    Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("startMenu.launcher.tile"); easing: Shared.Motion.curve("startMenu.launcher.tile") } }
                }

                ShadowText {
                    anchors.top: icon.bottom
                    anchors.topMargin: 10
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 12
                    text: cell.modelData.name
                }

                Shared.ShellActionItem {
                    id: cellAction
                    anchors.fill: icon
                    anchors.margins: -8
                    acceptsContextMenu: true
                    accessibleName: cell.modelData.name
                    onActivated: StartMenuController.launch(cell.modelData.id)

                    StartReorderDrag {
                        id: cellDrag
                        reorder: appReorder
                        itemIndex: cell.index
                        itemId: cell.modelData ? cell.modelData.id : ""
                    }
                    onContextRequested: (x, y) => {
                        const p = cellAction.mapToItem(root, x, y)
                        root.appMenu(cell.modelData, p.x, p.y)
                    }
                }
            }

            Text {
                visible: root.searching && root.visibleApps.length === 0
                anchors.horizontalCenter: parent.horizontalCenter
                y: 60
                text: root.tr("shell.startmenu.no_results", "No results for \"%1\"").replace("%1", root.query.trim())
                color: root.textSecondary
                font.family: root.fontFamily
                font.pixelSize: 18
            }
        }

        // App Library-style category cards.
        Flickable {
            id: libraryView
            visible: root.mode === "categories" && root.category === "" && !root.searching
            x: Math.round((parent.width - root.contentWidth) / 2)
            y: topBar.y + topBar.height + 40
            width: root.contentWidth
            height: parent.height - y - root.bottomReserve
            clip: true
            contentHeight: library.height + 24
            boundsBehavior: Flickable.StopAtBounds

            readonly property int columns: Math.max(2, Math.floor((width + 28) / (cardSize + 28)))
            readonly property real cardSize: 232

            Flow {
                id: library
                x: Math.max(0, (libraryView.width - (libraryView.columns * (libraryView.cardSize + 28) - 28)) / 2)
                width: libraryView.columns * (libraryView.cardSize + 28) - 28
                spacing: 28

                Repeater {
                    model: root.categories
                    delegate: Column {
                        id: card
                        required property var modelData
                        readonly property var apps: modelData.apps
                        // Up to four apps all show big; more fold into the corner.
                        readonly property int bigCount: apps.length <= 4 ? 4 : 3
                        spacing: 10

                        Glass {
                            width: libraryView.cardSize
                            height: libraryView.cardSize
                            radius: 34

                            Grid {
                                anchors.centerIn: parent
                                columns: 2
                                spacing: 18

                                // Three apps open straight from the card…
                                Repeater {
                                    model: card.apps.slice(0, card.bigCount)
                                    delegate: Shared.ShellAppEntryIcon {
                                        id: big
                                        required property var modelData
                                        app: modelData
                                        size: 80
                                        scale: bigArea.pressed ? Shared.Motion.number("startMenu.launcher.bigTile", "scale") : 1
                                        Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("startMenu.launcher.bigTile"); easing: Shared.Motion.curve("startMenu.launcher.bigTile") } }
                                        MouseArea {
                                            id: bigArea
                                            anchors.fill: parent
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                                            onClicked: mouse => {
                                                if (mouse.button === Qt.RightButton) {
                                                    const p = mapToItem(root, mouse.x, mouse.y)
                                                    root.appMenu(big.modelData, p.x, p.y)
                                                } else {
                                                    StartMenuController.launch(big.modelData.id)
                                                }
                                            }
                                        }
                                    }
                                }

                                // …the fourth corner opens the whole category.
                                Item {
                                    width: 80
                                    height: 80
                                    visible: card.apps.length > 4
                                    Grid {
                                        anchors.centerIn: parent
                                        columns: 2
                                        spacing: 6
                                        Repeater {
                                            model: card.apps.slice(3, 7)
                                            delegate: Shared.ShellAppEntryIcon {
                                                required property var modelData
                                                app: modelData
                                                size: 34
                                            }
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        enabled: card.modelData.key !== "recent"
                                        onClicked: root.category = card.modelData.key
                                    }
                                }
                            }
                        }

                        ShadowText {
                            width: libraryView.cardSize
                            text: root.categoryName(card.modelData.key)
                            font.pixelSize: 14
                            font.weight: Font.Medium
                            MouseArea {
                                anchors.fill: parent
                                enabled: card.modelData.key !== "recent"
                                onClicked: root.category = card.modelData.key
                            }
                        }
                    }
                }
            }
        }

        // The list.
        Glass {
            id: listPanel
            visible: root.mode === "list" && root.category === ""
            anchors.horizontalCenter: parent.horizontalCenter
            y: topBar.y + topBar.height + 32
            width: Math.min(760, root.contentWidth)
            height: parent.height - y - root.bottomReserve - 24
            radius: 26

            ListView {
                id: list
                anchors.fill: parent
                anchors.margins: 10
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.visibleApps
                currentIndex: root.selectedIndex
                onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                section.property: root.searching ? "" : "letter"
                section.delegate: Item {
                    id: sectionItem
                    required property string section
                    width: list.width
                    height: 34
                    Text {
                        x: 16
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 4
                        text: sectionItem.section
                        color: root.textSecondary
                        font.family: root.fontFamily
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                }
                delegate: Shared.ShellActionItem {
                    id: row
                    required property var modelData
                    required property int index
                    width: list.width
                    height: 52
                    radius: 14
                    acceptsContextMenu: true
                    accessibleName: modelData.name
                    color: row.index === root.selectedIndex && root.searching ? Qt.rgba(1, 1, 1, 0.16)
                        : (row.hovered || row.activeFocus) ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                    Shared.ShellAppEntryIcon {
                        id: rowIcon
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        app: row.modelData
                        size: 34
                    }
                    Text {
                        anchors.left: rowIcon.right
                        anchors.leftMargin: 14
                        anchors.right: categoryLabel.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: row.modelData.name
                        color: root.textMain
                        font.family: root.fontFamily
                        font.pixelSize: 15
                    }
                    Text {
                        id: categoryLabel
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.categoryName(row.modelData.category)
                        color: root.textSecondary
                        font.family: root.fontFamily
                        font.pixelSize: 13
                    }
                    onActivated: StartMenuController.launch(row.modelData.id)
                    onContextRequested: (x, y) => {
                        const p = row.mapToItem(root, x, y)
                        root.appMenu(row.modelData, p.x, p.y)
                    }
                }
            }
        }
    }

    // ---- Local components -------------------------------------------------

    // Liquid-glass plate: a light fill, a hairline and a brighter top edge.
    // It swallows clicks so they never reach the close catcher.
    component Glass: Rectangle {
        color: root.glassFill
        border.color: root.glassStroke
        border.width: 1
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: Math.max(0, parent.radius - 1)
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.10) }
                GradientStop { position: 0.35; color: Qt.rgba(1, 1, 1, 0.0) }
            }
        }
        MouseArea {
            anchors.fill: parent
            z: -1
            acceptedButtons: Qt.AllButtons
        }
    }

    component ShadowText: Text {
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        color: root.textMain
        font.family: root.fontFamily
        font.pixelSize: 13
        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Qt.rgba(0, 0, 0, 0.5)
            shadowBlur: 0.3
            shadowVerticalOffset: 1
        }
    }
}
