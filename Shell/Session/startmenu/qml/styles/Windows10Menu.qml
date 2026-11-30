pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared
import Astrea.System as System
import "../components"
import "../components/StartFormat.js" as Format

// "W10": the square acrylic menu at the taskbar's left end. A narrow rail
// (account, folders, settings, power) that expands with its labels, the
// alphabetical app list with letter headers, and pinned apps as tiles.
// Typing anywhere searches.
Item {
    id: root

    Shared.ShellMaterialTheme { id: shellMaterial; typographySurface: "spotlight" }

    readonly property Item blurItem: blurFrame
    readonly property real blurRadius: panel.radius

    readonly property bool dark: !shellMaterial.isLight
    readonly property string fontFamily: shellMaterial.fontFamily
    StartMenuPalette { id: palette; material: shellMaterial; variant: "windows10" }
    readonly property color accent: palette.accent
    readonly property color textMain: palette.textMain
    readonly property color textSecondary: palette.textSecondary
    readonly property color hoverFill: palette.hoverFill
    readonly property color pressFill: palette.pressFill

    WindowsMenuPlacement {
        id: placement
        viewport: root
        menuPanel: panel
        centered: false
        floating: palette.floating
        exitToScreenEdge: panel.useScreenTravel
    }

    Shared.ShellReorderModel {
        id: tileReorder
        viewport: root
        enabled: StartMenuController.open && !root.searching
        indexAt: function(point) { return tileGrid.indexAt(point) }
        // Dragging out of the menu pins to the Dock (not the taskbar).
        externalTarget: typeof DockController !== "undefined" && DockController
            && DockController.enabled && !DockController.taskbar ? DockController : null
        onExternalDropped: StartMenuController.close()
        onMoveRequested: (id, target) => StartMenuController.movePin(id, target)
    }

    property string query: ""
    property bool railExpanded: false
    property int selectedIndex: 0
    readonly property bool searching: query.trim().length > 0
    readonly property var results: searching ? StartMenuController.search(query) : []
    // Shell actions and files under the app results.
    readonly property var actionResults: searching ? Shared.SystemActions.matchActions(query, root.tr, 3) : []
    System.FileQuery {
        id: fileQuery
        text: root.query
        limit: 5
        active: root.searching
    }
    readonly property var fileResults: fileQuery.active ? fileQuery.results : []
    function activateFirstResult() {
        if (root.bestMatch)
            StartMenuController.launch(root.bestMatch.id)
        else if (root.actionResults.length > 0)
            Format.runSystemAction(StartMenuController, root.actionResults[0].key)
        else if (root.fileResults.length > 0)
            StartMenuController.openFile(root.fileResults[0].path)
    }
    readonly property var bestMatch: results.length > 0
        ? results[Math.max(0, Math.min(selectedIndex, results.length - 1))] : null

    function tr(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    Keys.onEscapePressed: root.handleEscape()

    function handleEscape() {
        if (searchInput.text.length > 0)
            searchInput.text = ""
        else if (letterGrid.visible)
            letterGrid.visible = false
        else
            StartMenuController.close()
    }

    function focusSearch() {
        searchInput.forceActiveFocus()
    }

    function appMenu(app, x, y) {
        if (!app)
            return
        ContextMenuController.presentStartApp(app.id, Math.round(x), Math.round(y), Screen.name, false)
    }

    function runAction(action, id) {
        switch (action) {
        case "open": StartMenuController.launch(id); break
        case "pin": StartMenuController.setPinned(id, true); break
        case "unpin": StartMenuController.setPinned(id, false); break
        case "taskbar": DockController.setPinned(id, true); break
        case "untaskbar": DockController.setPinned(id, false); break
        case "lock": case "sleep": case "restart": case "shutdown": case "logout":
            StartMenuController.power(action); break
        }
    }

    onQueryChanged: selectedIndex = 0

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (!StartMenuController.open) {
                tileReorder.cancel()
                panel.useScreenTravel = placement.hasDock && DockController.startMenuExitToScreenEdge
                return
            }
            searchInput.text = ""
            root.railExpanded = false
            letterGrid.visible = false
            appList.cancelFlick()
            appList.positionViewAtBeginning()
            tiles.cancelFlick()
            tiles.contentY = tiles.originY
        }
    }

    // Everything below the taskbar is cut off, so the panel enters and leaves
    // from behind the bar instead of in front of it.
    Item {
        id: panelClip
        width: root.width
        height: placement.clipBottom
        clip: true
    }

    // The blur follows the visible part of the panel only.
    Item {
        id: blurFrame
        x: panel.x
        y: panel.y
        width: panel.width
        height: Math.max(0, Math.min(panel.height, placement.clipBottom - panel.y))
        visible: height > 0
    }

    Rectangle {
        id: panel
        objectName: "windowsStartPanel"
        parent: panelClip

        width: Math.min(680, root.width - 2 * placement.edgeInset)
        height: Math.min(660, root.height - placement.bottomGap - placement.edgeInset)
        x: placement.x
        // Use progress so geometry can change during a transition without
        // restarting the animation.
        property real slide: StartMenuController.open ? 1 : 0
        property bool useScreenTravel: false
        onSlideChanged: if (slide === 1) useScreenTravel = false
        property real fade: placement.tuck || useScreenTravel || StartMenuController.open ? 1 : 0
        y: placement.y + (1 - slide) * placement.travel
        opacity: fade
        radius: palette.panelRadius
        color: palette.panelColor
        border.color: palette.panelBorder
        border.width: palette.panelBorderWidth
        clip: true

        Behavior on slide { NumberAnimation { duration: StartMenuController.open ? Shared.Motion.duration("startMenu.windows10.open") : Shared.Motion.duration("startMenu.windows10.close"); easing: StartMenuController.open ? Shared.Motion.curve("startMenu.windows10.open") : Shared.Motion.curve("startMenu.windows10.close") } }
        Behavior on fade { NumberAnimation { duration: StartMenuController.open ? Shared.Motion.duration("startMenu.windows10.fadeOpen") : Shared.Motion.duration("startMenu.windows10.fadeClose"); easing: StartMenuController.open ? Shared.Motion.curve("startMenu.windows10.fadeOpen") : Shared.Motion.curve("startMenu.windows10.fadeClose") } }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: root.railExpanded = false
            onWheel: wheel => wheel.accepted = true
        }

        // App list.
        Item {
            id: listColumn
            x: 48
            width: 300
            height: parent.height
            visible: !root.searching

            readonly property var index: Format.letters(StartMenuController.apps)

            ListView {
                id: appList
                anchors.fill: parent
                anchors.topMargin: 8
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: StartMenuController.apps
                header: Column {
                    width: appList.width
                    visible: StartMenuController.recent.length > 0
                    height: visible ? implicitHeight + 8 : 0
                    Text {
                        x: 12
                        height: 36
                        verticalAlignment: Text.AlignVCenter
                        text: root.tr("shell.startmenu.recently_used", "Recently used")
                        color: root.textMain
                        font.family: root.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: StartMenuController.recent.slice(0, 3)
                        delegate: W10AppRow {
                            required property var modelData
                            app: modelData
                            width: appList.width
                        }
                    }
                }
                section.property: "letter"
                section.delegate: Item {
                    id: header
                    required property string section
                    width: appList.width
                    height: 40
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: palette.astrea ? 2 : 0
                        radius: palette.controlRadius
                        color: headerArea.containsMouse ? root.hoverFill : "transparent"
                    }
                    Text {
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: header.section
                        color: root.textMain
                        font.family: root.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    MouseArea {
                        id: headerArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: letterGrid.visible = true
                    }
                }
                delegate: W10AppRow {
                    required property var modelData
                    app: modelData
                    width: appList.width
                }
            }

            // Letter index: jump to a section.
            Rectangle {
                id: letterGrid
                anchors.fill: parent
                visible: false
                color: palette.overlayColor

                MouseArea { anchors.fill: parent; onClicked: letterGrid.visible = false }

                Grid {
                    anchors.centerIn: parent
                    columns: 4
                    spacing: 2
                    Repeater {
                        model: ["#", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
                                "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z"]
                        delegate: Rectangle {
                            id: cell
                            required property string modelData
                            readonly property bool available: listColumn.index.firstIndex[modelData] !== undefined
                            width: 60
                            height: 60
                            radius: palette.controlRadius
                            color: cellArea.containsMouse && available ? root.hoverFill : "transparent"
                            border.color: cellArea.containsMouse && available && !palette.astrea
                                ? Qt.rgba(1, 1, 1, 0.35) : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: cell.modelData
                                color: root.textMain
                                opacity: cell.available ? 1 : 0.3
                                font.family: root.fontFamily
                                font.pixelSize: 20
                            }
                            MouseArea {
                                id: cellArea
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: cell.available
                                onClicked: {
                                    appList.positionViewAtIndex(listColumn.index.firstIndex[cell.modelData],
                                                                ListView.Beginning)
                                    letterGrid.visible = false
                                }
                            }
                        }
                    }
                }
            }
        }

        // Tiles.
        Flickable {
            id: tiles
            anchors.left: listColumn.right
            anchors.leftMargin: 8
            anchors.right: parent.right
            anchors.rightMargin: 12
            height: parent.height
            visible: !root.searching
            clip: true
            contentHeight: tileColumn.height + 24
            boundsBehavior: Flickable.StopAtBounds
            interactive: !tileReorder.active

            Column {
                id: tileColumn
                width: tiles.width
                spacing: 6

                Text {
                    height: 44
                    verticalAlignment: Text.AlignBottom
                    bottomPadding: 6
                    text: root.tr("shell.startmenu.pinned", "Pinned")
                    color: root.textMain
                    font.family: root.fontFamily
                    font.pixelSize: 13
                }

                // Windows 10 groups lead with a wide tile, then rows of
                // three. Tiles sit at their reorder slot so they can slide
                // while one is dragged.
                Item {
                    id: tileGrid
                    readonly property int unit: Math.floor((tiles.width - 8) / 3)
                    readonly property real step: unit + 4
                    readonly property int count: StartMenuController.pinned.length
                    width: tiles.width
                    height: count === 0 ? 0 : (count <= 2 ? 1 : 1 + Math.ceil((count - 2) / 3)) * step - 4

                    function slotPosition(slot) {
                        if (slot <= 1)
                            return Qt.point(slot * 2 * step, 0)
                        return Qt.point((slot - 2) % 3 * step, (1 + Math.floor((slot - 2) / 3)) * step)
                    }

                    function indexAt(point) {
                        const local = tileGrid.mapFromItem(root, point.x, point.y)
                        if (local.x < 0 || local.x >= width || local.y < 0 || local.y >= height)
                            return -1
                        const row = Math.floor(local.y / step)
                        const column = Math.min(2, Math.floor(local.x / step))
                        const slot = row === 0 ? (column < 2 ? 0 : 1) : 2 + (row - 1) * 3 + column
                        return Math.min(count - 1, slot)
                    }

                    Repeater {
                        model: StartMenuController.pinned
                        delegate: W10Tile {
                            id: pinTile
                            required property var modelData
                            required property int index
                            readonly property int slot: tileReorder.slot(index)
                            readonly property point slotPosition: tileGrid.slotPosition(slot)
                            app: modelData
                            wide: slot === 0
                            x: slotPosition.x
                            y: slotPosition.y
                            z: pinDrag.active ? 2 : 1
                            Behavior on x {
                                enabled: tileReorder.active
                                NumberAnimation { duration: Shared.Motion.duration("startMenu.windows10.reorder"); easing: Shared.Motion.curve("startMenu.windows10.reorder") }
                            }
                            Behavior on y {
                                enabled: tileReorder.active
                                NumberAnimation { duration: Shared.Motion.duration("startMenu.windows10.reorder"); easing: Shared.Motion.curve("startMenu.windows10.reorder") }
                            }
                            Behavior on width {
                                enabled: tileReorder.active
                                NumberAnimation { duration: Shared.Motion.duration("startMenu.windows10.reorder"); easing: Shared.Motion.curve("startMenu.windows10.reorder") }
                            }
                            // The ghost carries the dragged app; its slot stays empty.
                            opacity: pinDrag.active ? 0 : 1

                            Shared.ShellReorderDrag {
                                id: pinDrag
                                reorderModel: tileReorder
                                itemIndex: pinTile.index
                                itemId: pinTile.app ? pinTile.app.id : ""
                            }
                        }
                    }
                }

                Text {
                    visible: StartMenuController.pinned.length === 0
                    width: tiles.width
                    wrapMode: Text.WordWrap
                    text: root.tr("shell.startmenu.no_pins", "Right-click an app in All apps to pin it here.")
                    color: root.textSecondary
                    font.family: root.fontFamily
                    font.pixelSize: 13
                }
            }
        }

        // Search results.
        Item {
            id: searchPage
            anchors.left: parent.left
            anchors.leftMargin: 48
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: searchInput.top
            visible: root.searching

            Component {
                id: searchExtras
                StartSearchExtras {
                    width: resultList.width
                    actions: root.actionResults
                    files: root.fileResults
                    tr: root.tr
                    fontFamily: root.fontFamily
                    textMain: root.textMain
                    textSecondary: root.textSecondary
                    glyphColor: root.accent
                    hoverFill: root.hoverFill
                    pressFill: root.pressFill
                    rowRadius: palette.controlRadius
                    bodySize: 13
                    onActionTriggered: key => Format.runSystemAction(StartMenuController, key)
                }
            }

            ListView {
                id: resultList
                width: Math.round(parent.width * 0.5)
                height: parent.height
                topMargin: 8
                clip: true
                model: root.results
                footer: root.actionResults.length + root.fileResults.length > 0 ? searchExtras : null
                header: Text {
                    x: 12
                    height: 36
                    verticalAlignment: Text.AlignVCenter
                    text: root.tr("shell.startmenu.best_match", "Best match")
                    color: root.textMain
                    font.family: root.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                delegate: W10AppRow {
                    required property var modelData
                    required property int index
                    app: modelData
                    width: resultList.width
                    height: index === 0 ? 60 : 40
                    iconSize: index === 0 ? 32 : 24
                    subtitle: index === 0 ? root.tr("shell.startmenu.app", "App") : ""
                    selected: index === root.selectedIndex
                    onHoveredChanged: if (hovered) root.selectedIndex = index
                }
                Text {
                    visible: root.results.length === 0 && root.actionResults.length + root.fileResults.length === 0
                    x: 12
                    y: 48
                    text: root.tr("shell.startmenu.no_results", "No results for \"%1\"").replace("%1", root.query.trim())
                    color: root.textSecondary
                    font.family: root.fontFamily
                    font.pixelSize: 13
                }
            }

            Rectangle {
                visible: !!root.bestMatch
                anchors.left: resultList.right
                anchors.right: parent.right
                height: parent.height
                radius: palette.cardRadius
                color: palette.cardColor

                Column {
                    width: parent.width
                    y: 36
                    spacing: 8
                    Shared.ShellAppEntryIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        app: root.bestMatch
                        size: 64
                    }
                    Text {
                        width: parent.width - 24
                        anchors.horizontalCenter: parent.horizontalCenter
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: root.bestMatch ? root.bestMatch.name : ""
                        color: root.textMain
                        font.family: root.fontFamily
                        font.pixelSize: 18
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.tr("shell.startmenu.app", "App")
                        color: root.textSecondary
                        font.family: root.fontFamily
                        font.pixelSize: 12
                    }
                    Item { width: 1; height: 8 }
                    Rectangle { x: 12; width: parent.width - 24; height: 1; color: palette.strokeColor }
                    Repeater {
                        model: root.bestMatch ? [
                            { text: root.tr("shell.startmenu.open", "Open"), glyph: "open", action: "open" },
                            StartMenuController.isPinned(root.bestMatch.id)
                                ? { text: root.tr("shell.startmenu.unpin_start", "Unpin from Start"), glyph: "unpin", action: "unpin" }
                                : { text: root.tr("shell.startmenu.pin_start", "Pin to Start"), glyph: "pin", action: "pin" },
                            DockController.isPinned(root.bestMatch.id)
                                ? { text: root.tr("shell.startmenu.unpin_taskbar", "Unpin from taskbar"), glyph: "taskbar", action: "untaskbar" }
                                : { text: root.tr("shell.startmenu.pin_taskbar", "Pin to taskbar"), glyph: "taskbar", action: "taskbar" }
                        ] : []
                        delegate: Rectangle {
                            id: action
                            required property var modelData
                            x: palette.astrea ? 8 : 0
                            width: parent.width - 2 * x
                            height: 36
                            radius: palette.controlRadius
                            color: actionArea.containsMouse ? root.hoverFill : "transparent"
                            Shared.ShellActionGlyph {
                                x: 20
                                anchors.verticalCenter: parent.verticalCenter
                                name: action.modelData.glyph
                                size: 16
                                color: root.textMain
                            }
                            Text {
                                x: 48
                                anchors.verticalCenter: parent.verticalCenter
                                text: action.modelData.text
                                color: root.textMain
                                font.family: root.fontFamily
                                font.pixelSize: 13
                            }
                            MouseArea {
                                id: actionArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: root.runAction(action.modelData.action, root.bestMatch.id)
                            }
                        }
                    }
                }
            }
        }

        // Keep keyboard focus while the field is hidden on the home page.
        Shared.ShellSearchField {
            id: searchInput
            material: shellMaterial
            anchors.left: parent.left
            anchors.leftMargin: 56
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.searching ? 8 : 0
            height: root.searching ? 44 : 0
            opacity: root.searching ? 1 : 0
            placeholderText: root.tr("shell.startmenu.search_apps", "Search Apps")
            onTextChanged: root.query = text
            Keys.onEscapePressed: root.handleEscape()
            Keys.onReturnPressed: root.activateFirstResult()
            Keys.onEnterPressed: root.activateFirstResult()
            Keys.onDownPressed: if (root.searching) root.selectedIndex = Math.min(root.results.length - 1, root.selectedIndex + 1)
            Keys.onUpPressed: if (root.searching) root.selectedIndex = Math.max(0, root.selectedIndex - 1)
        }

        // The rail: collapsed icons, expanded with labels over the list.
        Rectangle {
            id: rail
            width: root.railExpanded ? 256 : 48
            height: parent.height
            radius: palette.panelRadius
            color: root.railExpanded ? palette.railColor : "transparent"
            clip: true
            z: 5

            Behavior on width { NumberAnimation { duration: Shared.Motion.duration("startMenu.windows10.sidebarResize"); easing: Shared.Motion.curve("startMenu.windows10.sidebarResize") } }

            Column {
                width: parent.width
                W10RailButton {
                    glyph: "menu"
                    label: root.tr("shell.startmenu.start", "START")
                    bold: true
                    onActivated: root.railExpanded = !root.railExpanded
                }
            }

            Column {
                width: parent.width
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4

                W10RailButton {
                    id: accountButton
                    avatar: true
                    label: StartMenuController.userName
                    onActivated: {
                        const p = accountButton.mapToItem(root, 48, 0)
                        popup.target = ""
                        popup.popup(p.x, p.y - 60, [
                            { text: root.tr("shell.startmenu.lock", "Lock"), glyph: "lock", action: "lock" },
                            { text: root.tr("shell.startmenu.sign_out", "Sign out"), glyph: "logout", action: "logout" }
                        ])
                    }
                }
                W10RailButton {
                    glyph: "document"
                    label: root.tr("shell.startmenu.documents", "Documents")
                    onActivated: StartMenuController.openFolder("documents")
                }
                W10RailButton {
                    glyph: "pictures"
                    label: root.tr("shell.startmenu.pictures", "Pictures")
                    onActivated: StartMenuController.openFolder("pictures")
                }
                W10RailButton {
                    glyph: "settings"
                    label: root.tr("shell.startmenu.settings", "Settings")
                    onActivated: StartMenuController.openSettings()
                }
                W10RailButton {
                    id: powerButton
                    glyph: "power"
                    label: root.tr("shell.startmenu.power", "Power")
                    onActivated: {
                        const p = powerButton.mapToItem(root, 48, 0)
                        popup.target = ""
                        popup.popup(p.x, p.y - 100, [
                            { text: root.tr("shell.startmenu.sleep", "Sleep"), glyph: "sleep", action: "sleep" },
                            { text: root.tr("shell.startmenu.shutdown", "Shut down"), glyph: "power", action: "shutdown" },
                            { text: root.tr("shell.startmenu.restart", "Restart"), glyph: "restart", action: "restart" }
                        ])
                    }
                }
            }
        }
    }

    Shared.ShellActionPopup {
        id: popup
        property string target: ""
        dark: root.dark
        menuRadius: palette.menuRadius
        menuColor: palette.menuColor
        strokeColor: palette.menuStroke
        hoverColor: palette.menuHover
        glyphColor: palette.menuGlyph
        textColor: palette.menuText
        fontFamily: root.fontFamily
        onTriggered: action => root.runAction(action, popup.target)
    }

    // ---- Local components -------------------------------------------------

    component W10RailButton: Shared.ShellActionItem {
        id: railButton
        property string glyph: ""
        property string label: ""
        property bool avatar: false
        property bool bold: false
        accessibleName: label
        width: parent ? parent.width : 48
        height: 48
        radius: palette.astrea ? palette.controlRadius : 0
        color: pressed ? root.pressFill : (hovered || activeFocus) ? root.hoverFill : "transparent"
        Shared.ShellActionGlyph {
            visible: !railButton.avatar
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            name: railButton.glyph
            size: 16
            color: root.textMain
        }
        Shared.ShellAvatar {
            visible: railButton.avatar
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            source: StartMenuController.userAvatar
            size: 24
            glyphColor: root.textMain
        }
        Text {
            x: 56
            anchors.verticalCenter: parent.verticalCenter
            width: 190
            elide: Text.ElideRight
            text: railButton.label
            color: root.textMain
            opacity: root.railExpanded ? 1 : 0
            font.family: root.fontFamily
            font.pixelSize: 14
            font.weight: railButton.bold ? Font.DemiBold : Font.Normal
            Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("startMenu.windows10.itemFade"); easing: Shared.Motion.curve("startMenu.windows10.itemFade") } }
        }
    }

    component W10AppRow: Shared.ShellAppRow {
        id: row
        iconPadding: 4
        iconPlateColor: palette.iconPlate
        radius: palette.controlRadius
        backgroundInset: palette.astrea ? 2 : 0
        selectionColor: palette.selectionFill
        titleSize: 14
        elideSubtitle: false
        fontFamily: root.fontFamily
        textColor: root.textMain
        subtitleColor: root.textSecondary
        hoverColor: root.hoverFill
        pressColor: root.pressFill
        onActivated: {
            if (row.app)
                StartMenuController.launch(row.app.id)
        }
        onContextRequested: (x, y) => {
            const p = row.mapToItem(root, x, y)
            root.appMenu(row.app, p.x, p.y)
        }
    }

    component W10Tile: Shared.ShellAppTile {
        id: tile
        property bool wide: false
        readonly property int unit: tileGrid.unit
        width: wide ? unit * 2 + 4 : unit
        height: unit
        radius: palette.tileRadius
        fillColor: palette.tileFill
        hoverColor: palette.tileHover
        pressColor: palette.tilePress
        hoverBorderColor: palette.tileHoverBorder
        backgroundBorderWidth: palette.tileBorderWidth
        textColor: palette.astrea ? root.textMain : "white"
        scale: pressed ? Shared.Motion.number("startMenu.windows10.press", "scale") : 1
        Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("startMenu.windows10.press"); easing: Shared.Motion.curve("startMenu.windows10.press") } }
        iconSize: Math.round(unit * 0.36)
        iconY: Math.round((height - iconSize) / 2) - 8
        titleY: height - titleHeight - 6
        titleInset: 8
        titleAlignment: Text.AlignLeft
        fontFamily: root.fontFamily
        onActivated: {
            if (tile.app)
                StartMenuController.launch(tile.app.id)
        }
        onContextRequested: (x, y) => {
            const p = tile.mapToItem(root, x, y)
            root.appMenu(tile.app, p.x, p.y)
        }
    }

    Shared.ShellReorderGhost {
        reorderModel: tileReorder
        app: tileReorder.active ? (StartMenuController.pinned)[tileReorder.dragIndex] : null
        size: 56
    }
}
