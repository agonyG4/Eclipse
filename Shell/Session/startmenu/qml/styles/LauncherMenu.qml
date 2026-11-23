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

    Shared.ShellMaterialTheme { id: material; typographySurface: "spotlight" }

    readonly property Item blurItem: backdrop
    readonly property real blurRadius: 0

    readonly property string fontFamily: material.fontFamily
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
        const apps = StartMenuController.apps
        return category === "" ? apps : apps.filter(app => app.category === category)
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

    function focusSearch() {
        searchInput.forceActiveFocus()
    }

    function launchSelected() {
        const apps = root.visibleApps
        if (apps.length > 0)
            StartMenuController.launch(apps[Math.max(0, Math.min(root.selectedIndex, apps.length - 1))].id)
    }

    function appMenu(app, x, y) {
        const inDock = DockController.isPinned(app.id)
        const pinned = StartMenuController.isPinned(app.id)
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

    onQueryChanged: selectedIndex = 0
    onModeChanged: category = ""

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (!StartMenuController.open)
                return
            searchInput.text = ""
            root.category = ""
            root.selectedIndex = 0
            grid.positionViewAtBeginning()
        }
    }

    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: Qt.rgba(0.04, 0.05, 0.08, 0.30)
        opacity: StartMenuController.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
    }

    Item {
        id: content
        anchors.fill: parent
        opacity: StartMenuController.open ? 1 : 0
        scale: StartMenuController.open ? 1 : 0.96
        Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 280; easing.type: Easing.OutBack; easing.overshoot: 0.8 } }

        // Search capsule and the view switcher.
        Row {
            id: topBar
            anchors.horizontalCenter: parent.horizontalCenter
            y: 56
            spacing: 12

            Glass {
                id: searchCapsule
                width: Math.min(560, root.width * 0.42)
                height: 46
                radius: 23

                StartGlyph {
                    x: 18
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    size: 17
                    color: root.textSecondary
                }

                TextInput {
                    id: searchInput
                    x: 46
                    width: parent.width - 64
                    anchors.verticalCenter: parent.verticalCenter
                    color: root.textMain
                    selectionColor: Qt.rgba(1, 1, 1, 0.3)
                    font.family: root.fontFamily
                    font.pixelSize: 17
                    clip: true
                    onTextChanged: root.query = text
                    Keys.onEscapePressed: {
                        if (text.length > 0)
                            text = ""
                        else if (root.category !== "")
                            root.category = ""
                        else
                            StartMenuController.close()
                    }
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

                    Text {
                        visible: searchInput.text.length === 0
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.tr("shell.startmenu.search_apps", "Search Apps")
                        color: root.textSecondary
                        font: searchInput.font
                    }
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
                            Behavior on color { ColorAnimation { duration: 120 } }
                            StartGlyph {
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
                StartGlyph {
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
            model: root.visibleApps
            currentIndex: root.selectedIndex
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, GridView.Contain)

            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                width: grid.cellWidth
                height: grid.cellHeight

                Rectangle {
                    anchors.centerIn: icon
                    width: 96
                    height: 96
                    radius: 26
                    color: Qt.rgba(1, 1, 1, 0.16)
                    visible: root.searching && cell.index === root.selectedIndex
                }

                StartAppIcon {
                    id: icon
                    y: 14
                    anchors.horizontalCenter: parent.horizontalCenter
                    app: cell.modelData
                    size: 76
                    scale: cellArea.pressed ? 0.92 : cellArea.containsMouse ? 1.04 : 1
                    Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }

                ShadowText {
                    anchors.top: icon.bottom
                    anchors.topMargin: 10
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 12
                    text: cell.modelData.name
                }

                MouseArea {
                    id: cellArea
                    anchors.fill: icon
                    anchors.margins: -8
                    hoverEnabled: true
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
                                    delegate: StartAppIcon {
                                        id: big
                                        required property var modelData
                                        app: modelData
                                        size: 80
                                        scale: bigArea.pressed ? 0.92 : 1
                                        Behavior on scale { NumberAnimation { duration: 120 } }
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
                                            delegate: StartAppIcon {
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
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: list.width
                    height: 52
                    radius: 14
                    color: row.index === root.selectedIndex && root.searching ? Qt.rgba(1, 1, 1, 0.16)
                        : rowArea.containsMouse ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                    StartAppIcon {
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
                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) {
                                const p = mapToItem(root, mouse.x, mouse.y)
                                root.appMenu(row.modelData, p.x, p.y)
                            } else {
                                StartMenuController.launch(row.modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }

    StartPopupMenu {
        id: popup
        property string target: ""
        dark: true
        menuRadius: 12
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
