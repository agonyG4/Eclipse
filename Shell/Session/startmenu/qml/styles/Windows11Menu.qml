pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared
import "../components"
import "../components/StartFormat.js" as Format

// "W11": a centred acrylic panel over the taskbar. Search on top, a paged
// grid of pinned apps, Recommended (recently opened), the account and power
// row at the bottom. "All apps" swaps the grid for the alphabetical list; a
// query swaps both for Best match and the result list.
Item {
    id: root

    Shared.ShellMaterialTheme { id: shellMaterial; typographySurface: "spotlight" }

    readonly property Item blurItem: blurFrame
    readonly property real blurRadius: panel.radius

    readonly property bool dark: !shellMaterial.isLight
    readonly property string fontFamily: shellMaterial.fontFamily
    readonly property color accent: dark ? "#4cc2ff" : "#005fb8"
    readonly property color textMain: dark ? "#ffffff" : "#1b1b1b"
    readonly property color textSecondary: dark ? Qt.rgba(1, 1, 1, 0.66) : Qt.rgba(0, 0, 0, 0.62)
    readonly property color hoverFill: dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.04)
    readonly property color pressFill: dark ? Qt.rgba(1, 1, 1, 0.04) : Qt.rgba(0, 0, 0, 0.03)
    readonly property color strokeColor: dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.08)

    WindowsMenuPlacement {
        id: placement
        viewport: root
        menuPanel: panel
        centered: true
        exitToScreenEdge: panel.useScreenTravel
    }

    readonly property bool showRecommended: !placement.hasDock || DockController.startMenuShowRecommended
    readonly property var footerActions: ({
        documents: {glyph: "document", label: tr("shell.startmenu.documents", "Documents")},
        home: {glyph: "folder", label: tr("shell.startmenu.files", "Files")},
        settings: {glyph: "settings", label: tr("shell.startmenu.settings", "Settings")},
        power: {glyph: "power", label: tr("shell.startmenu.power", "Power")}
    })

    readonly property bool openForReorder: StartMenuController.open && !searching && page === "home"
    property string query: ""
    property string page: "home"
    property int selectedIndex: 0
    readonly property bool searching: query.trim().length > 0
    readonly property var results: searching ? StartMenuController.search(query) : []
    readonly property var bestMatch: results.length > 0
        ? results[Math.max(0, Math.min(selectedIndex, results.length - 1))] : null

    function tr(key, fallback) {
        return typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.tr
            ? AstreaI18n.tr(key, fallback) : fallback
    }

    function focusSearch() {
        searchInput.forceActiveFocus()
    }

    function appMenu(app, x, y, pinnedContext) {
        ContextMenuController.presentStartApp(app.id, Math.round(x), Math.round(y), Screen.name,
                                              !!pinnedContext)
    }

    function runAction(action, id) {
        switch (action) {
        case "open": StartMenuController.launch(id); break
        case "pin": StartMenuController.setPinned(id, true); break
        case "unpin": StartMenuController.setPinned(id, false); break
        case "taskbar": DockController.setPinned(id, true); break
        case "untaskbar": DockController.setPinned(id, false); break
        case "front": StartMenuController.movePin(id, 0); break
        case "lock": case "sleep": case "restart": case "shutdown": case "logout":
            StartMenuController.power(action); break
        }
    }

    onQueryChanged: selectedIndex = 0

    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (!StartMenuController.open) {
                panel.useScreenTravel = placement.hasDock && DockController.startMenuExitToScreenEdge
                return
            }
            root.query = ""
            searchInput.text = ""
            root.page = "home"
            pinnedPages.positionViewAtBeginning()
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

        width: Math.min(650, root.width - 24)
        height: Math.min(720, root.height - placement.bottomGap - 24)
        x: placement.x
        // Use progress so geometry can change during a transition without
        // restarting the animation.
        property real slide: StartMenuController.open ? 1 : 0
        property bool useScreenTravel: false
        onSlideChanged: if (slide === 1) useScreenTravel = false
        property real fade: placement.tuck || useScreenTravel || StartMenuController.open ? 1 : 0
        y: placement.y + (1 - slide) * placement.travel
        opacity: fade
        radius: 8
        color: root.dark ? Qt.rgba(0.125, 0.125, 0.125, 0.86) : Qt.rgba(0.953, 0.953, 0.953, 0.88)
        border.color: root.strokeColor
        border.width: 1
        clip: true

        Behavior on slide { NumberAnimation { duration: StartMenuController.open ? 260 : 200; easing.type: StartMenuController.open ? Easing.OutCubic : Easing.InCubic } }
        Behavior on fade { NumberAnimation { duration: StartMenuController.open ? 120 : 140 } }

        // Clicks on the panel never reach the close catcher.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }

        Shared.ShellSearchField {
            id: searchInput
            material: shellMaterial
            x: 32
            y: 32
            width: parent.width - 64
            height: 40
            placeholderText: root.tr("shell.startmenu.search_w11", "Search for apps, settings, and documents")
            onTextChanged: root.query = text
            Keys.onEscapePressed: {
                if (text.length > 0)
                    text = ""
                else if (root.page !== "home")
                    root.page = "home"
                else
                    StartMenuController.close()
            }
            Keys.onReturnPressed: if (root.bestMatch) StartMenuController.launch(root.bestMatch.id)
            Keys.onEnterPressed: if (root.bestMatch) StartMenuController.launch(root.bestMatch.id)
            Keys.onDownPressed: if (root.searching) root.selectedIndex = Math.min(root.results.length - 1, root.selectedIndex + 1)
            Keys.onUpPressed: if (root.searching) root.selectedIndex = Math.max(0, root.selectedIndex - 1)
        }

        // Home: Pinned + Recommended.
        Item {
            id: home
            x: 32
            y: searchInput.y + searchInput.height + 28
            width: parent.width - 64
            height: footer.y - y - 12
            visible: !root.searching && root.page === "home"

            Text {
                id: pinnedTitle
                text: root.tr("shell.startmenu.pinned", "Pinned")
                x: 20
                color: root.textMain
                font.family: root.fontFamily
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            W11PillButton {
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: pinnedTitle.verticalCenter
                text: root.tr("shell.startmenu.all_apps", "All apps")
                glyph: "chevron-right"
                onClicked: root.page = "all"
            }

            ListView {
                id: pinnedPages
                readonly property int columns: 6
                readonly property int rows: Math.max(1, Math.min(root.showRecommended ? 3 : 6,
                    Math.floor((home.height - y) / 84)))
                readonly property int pageSize: columns * rows
                readonly property var pins: StartMenuController.pinned
                y: pinnedTitle.height + 14
                width: parent.width - 16
                height: rows * 84
                clip: true
                orientation: ListView.Vertical
                snapMode: ListView.SnapOneItem
                highlightRangeMode: ListView.StrictlyEnforceRange
                // No creeping resize animation on the internal range highlight.
                highlightResizeDuration: 0
                highlightResizeVelocity: -1
                boundsBehavior: Flickable.StopAtBounds
                model: Math.max(1, Math.ceil(pins.length / pageSize))

                delegate: Grid {
                    id: pinnedPage
                    required property int index
                    width: pinnedPages.width
                    height: pinnedPages.height
                    columns: pinnedPages.columns

                    Repeater {
                        model: pinnedPages.pins.slice(pinnedPage.index * pinnedPages.pageSize,
                                                      (pinnedPage.index + 1) * pinnedPages.pageSize)
                        delegate: W11Tile {
                            id: pinTile
                            required property var modelData
                            required property int index
                            app: modelData
                            z: pinDrag.active ? 1 : 0
                            transform: Translate {
                                x: pinDrag.active ? pinDrag.activeTranslation.x : 0
                                y: pinDrag.active ? pinDrag.activeTranslation.y : 0
                            }

                            DragHandler {
                                id: pinDrag
                                target: null
                                acceptedButtons: Qt.LeftButton
                                onGrabChanged: (transition, eventPoint) => {
                                    if (transition !== PointerDevice.UngrabExclusive || !root.openForReorder)
                                        return
                                    const point = pinnedPage.mapFromItem(null,
                                        eventPoint.scenePosition.x, eventPoint.scenePosition.y)
                                    const column = Math.max(0, Math.min(pinnedPages.columns - 1,
                                        Math.floor(point.x / pinTile.width)))
                                    const row = Math.max(0, Math.min(pinnedPages.rows - 1,
                                        Math.floor(point.y / pinTile.height)))
                                    const index = Math.min(pinnedPages.pins.length - 1,
                                        pinnedPage.index * pinnedPages.pageSize + row * pinnedPages.columns + column)
                                    const targetPin = pinnedPages.pins[index]
                                    if (targetPin)
                                        StartMenuController.placePin(pinTile.app.id, targetPin.id)
                                }
                            }
                            width: pinnedPages.width / pinnedPages.columns
                            height: 84
                            onActivated: StartMenuController.launch(modelData.id)
                            onContextRequested: (x, y) => {
                                const p = mapToItem(root, x, y)
                                root.appMenu(modelData, p.x, p.y, true)
                            }
                        }
                    }
                }

                Text {
                    visible: pinnedPages.pins.length === 0
                    anchors.centerIn: parent
                    text: root.tr("shell.startmenu.no_pins", "Right-click an app in All apps to pin it here.")
                    color: root.textSecondary
                    font.family: root.fontFamily
                    font.pixelSize: 13
                }
            }

            // Page dots, like the Windows 11 pinned pager.
            Column {
                anchors.left: pinnedPages.right
                anchors.leftMargin: 4
                anchors.verticalCenter: pinnedPages.verticalCenter
                spacing: 6
                visible: pinnedPages.count > 1
                Repeater {
                    model: pinnedPages.count
                    delegate: Rectangle {
                        required property int index
                        width: 6
                        height: pinnedPages.currentIndex === index ? 12 : 6
                        radius: 3
                        color: pinnedPages.currentIndex === index ? root.textMain : root.textSecondary
                        opacity: pinnedPages.currentIndex === index ? 0.9 : 0.5
                        Behavior on height { NumberAnimation { duration: 120 } }
                        MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: pinnedPages.currentIndex = parent.index }
                    }
                }
            }

            Text {
                id: recommendedTitle
                objectName: "recommendedTitle"
                visible: root.showRecommended
                y: pinnedPages.y + pinnedPages.height + 24
                x: 20
                text: root.tr("shell.startmenu.recommended", "Recommended")
                color: root.textMain
                font.family: root.fontFamily
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            W11PillButton {
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: recommendedTitle.verticalCenter
                visible: root.showRecommended && StartMenuController.recent.length > 0
                text: root.tr("shell.startmenu.clear", "Clear")
                onClicked: StartMenuController.clearRecent()
            }

            Grid {
                id: recommendedGrid
                visible: root.showRecommended
                y: recommendedTitle.y + recommendedTitle.height + 12
                width: parent.width
                columns: 2
                Repeater {
                    model: root.showRecommended ? StartMenuController.recent.slice(0, 6) : []
                    delegate: W11Row {
                        required property var modelData
                        app: modelData
                        width: recommendedGrid.width / 2
                        height: 56
                        iconSize: 32
                        subtitle: Format.relativeTime(modelData.secondsAgo, modelData.launchedAt, root.tr)
                        onActivated: StartMenuController.launch(modelData.id)
                        onContextRequested: (x, y) => {
                            const p = mapToItem(root, x, y)
                            root.appMenu(modelData, p.x, p.y, false)
                        }
                    }
                }
            }

            Text {
                visible: root.showRecommended && StartMenuController.recent.length === 0
                y: recommendedTitle.y + recommendedTitle.height + 28
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: root.tr("shell.startmenu.recommended_empty", "The apps you open will show up here.")
                color: root.textSecondary
                font.family: root.fontFamily
                font.pixelSize: 13
            }
        }

        // All apps: the alphabetical list with a letter index.
        Item {
            id: allApps
            x: 32
            y: searchInput.y + searchInput.height + 28
            width: parent.width - 64
            height: footer.y - y
            visible: !root.searching && root.page === "all"

            readonly property var index: Format.letters(StartMenuController.apps)

            Text {
                id: allTitle
                x: 20
                text: root.tr("shell.startmenu.all_apps", "All apps")
                color: root.textMain
                font.family: root.fontFamily
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            W11PillButton {
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: allTitle.verticalCenter
                text: root.tr("shell.startmenu.back", "Back")
                glyph: "chevron-left"
                glyphFirst: true
                onClicked: root.page = "home"
            }

            ListView {
                id: appList
                y: allTitle.height + 14
                width: parent.width
                height: parent.height - y
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: StartMenuController.apps
                section.property: "letter"
                section.delegate: Item {
                    id: sectionHeader
                    required property string section
                    width: appList.width
                    height: 40
                    Rectangle {
                        x: 16
                        width: 32
                        height: 32
                        anchors.verticalCenter: parent.verticalCenter
                        radius: 4
                        color: letterArea.containsMouse ? root.hoverFill : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: sectionHeader.section
                            color: root.textMain
                            font.family: root.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        MouseArea {
                            id: letterArea
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: letterGrid.visible = true
                        }
                    }
                }
                delegate: W11Row {
                    required property var modelData
                    app: modelData
                    width: appList.width
                    height: 40
                    iconSize: 24
                    leftInset: 16
                    onActivated: StartMenuController.launch(modelData.id)
                    onContextRequested: (x, y) => {
                        const p = mapToItem(root, x, y)
                        root.appMenu(modelData, p.x, p.y, false)
                    }
                }
            }

            // Letter index: jump to a section.
            Rectangle {
                id: letterGrid
                anchors.fill: appList
                visible: false
                color: root.dark ? Qt.rgba(0.125, 0.125, 0.125, 0.97) : Qt.rgba(0.953, 0.953, 0.953, 0.97)
                onVisibleChanged: if (!visible) root.focusSearch()

                MouseArea { anchors.fill: parent; onClicked: letterGrid.visible = false }

                Grid {
                    anchors.centerIn: parent
                    columns: 4
                    spacing: 8
                    Repeater {
                        model: ["#", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
                                "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z"]
                        delegate: Rectangle {
                            id: letterCell
                            required property string modelData
                            readonly property bool available: allApps.index.firstIndex[modelData] !== undefined
                            width: 64
                            height: 48
                            radius: 4
                            color: cellArea.containsMouse && available ? root.hoverFill : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: letterCell.modelData
                                color: root.textMain
                                opacity: letterCell.available ? 1 : 0.3
                                font.family: root.fontFamily
                                font.pixelSize: 18
                                font.weight: Font.DemiBold
                            }
                            MouseArea {
                                id: cellArea
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: letterCell.available
                                onClicked: {
                                    appList.positionViewAtIndex(allApps.index.firstIndex[letterCell.modelData],
                                                                ListView.Beginning)
                                    letterGrid.visible = false
                                }
                            }
                        }
                    }
                }
            }
        }

        // Search: Best match on the left, its card on the right.
        Item {
            id: searchPage
            x: 32
            y: searchInput.y + searchInput.height + 24
            width: parent.width - 64
            height: footer.y - y - 16
            visible: root.searching

            ListView {
                id: resultList
                width: Math.round(parent.width * 0.48)
                height: parent.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.results
                currentIndex: root.selectedIndex
                header: Text {
                    width: resultList.width
                    height: 30
                    text: root.tr("shell.startmenu.best_match", "Best match")
                    color: root.textMain
                    font.family: root.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                delegate: W11Row {
                    required property var modelData
                    required property int index
                    app: modelData
                    width: resultList.width
                    height: index === 0 ? 64 : 44
                    iconSize: index === 0 ? 32 : 24
                    subtitle: index === 0 ? root.tr("shell.startmenu.app", "App") : ""
                    selected: index === root.selectedIndex
                    accent: root.accent
                    onHoveredChanged: if (hovered) root.selectedIndex = index
                    onActivated: StartMenuController.launch(modelData.id)
                    onContextRequested: (x, y) => {
                        const p = mapToItem(root, x, y)
                        root.appMenu(modelData, p.x, p.y, false)
                    }
                }

                Text {
                    visible: root.results.length === 0
                    y: 40
                    width: searchPage.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.tr("shell.startmenu.no_results", "No results for \"%1\"").replace("%1", root.query.trim())
                    color: root.textSecondary
                    font.family: root.fontFamily
                    font.pixelSize: 13
                }
            }

            Rectangle {
                visible: !!root.bestMatch
                anchors.left: resultList.right
                anchors.leftMargin: 12
                anchors.right: parent.right
                height: parent.height
                radius: 8
                color: root.dark ? Qt.rgba(1, 1, 1, 0.035) : Qt.rgba(1, 1, 1, 0.6)
                border.color: root.strokeColor

                Column {
                    width: parent.width
                    y: 32
                    spacing: 6

                    StartAppIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        app: root.bestMatch
                        size: 64
                    }
                    Item { width: 1; height: 6 }
                    Text {
                        width: parent.width - 24
                        anchors.horizontalCenter: parent.horizontalCenter
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: root.bestMatch ? root.bestMatch.name : ""
                        color: root.textMain
                        font.family: root.fontFamily
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.tr("shell.startmenu.app", "App")
                        color: root.textSecondary
                        font.family: root.fontFamily
                        font.pixelSize: 12
                    }
                    Item { width: 1; height: 14 }
                    Rectangle { width: parent.width - 32; x: 16; height: 1; color: root.strokeColor }
                    Item { width: 1; height: 6 }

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
                            id: actionRow
                            required property var modelData
                            x: 12
                            width: parent.width - 24
                            height: 36
                            radius: 4
                            color: actionArea.containsMouse ? root.hoverFill : "transparent"
                            StartGlyph {
                                x: 12
                                anchors.verticalCenter: parent.verticalCenter
                                name: actionRow.modelData.glyph
                                size: 16
                                color: root.accent
                            }
                            Text {
                                x: 40
                                anchors.verticalCenter: parent.verticalCenter
                                text: actionRow.modelData.text
                                color: root.textMain
                                font.family: root.fontFamily
                                font.pixelSize: 13
                            }
                            MouseArea {
                                id: actionArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: root.runAction(actionRow.modelData.action, root.bestMatch.id)
                            }
                        }
                    }
                }
            }
        }

        // Account and power.
        Rectangle {
            id: footer
            y: parent.height - height
            width: parent.width
            height: 64
            color: root.dark ? Qt.rgba(0, 0, 0, 0.16) : Qt.rgba(0, 0, 0, 0.03)

            Rectangle { width: parent.width; height: 1; color: root.strokeColor }

            Rectangle {
                id: userButton
                x: 52
                anchors.verticalCenter: parent.verticalCenter
                width: userRow.width + 24
                height: 40
                radius: 4
                color: userArea.containsMouse ? root.hoverFill : "transparent"
                Row {
                    id: userRow
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 12
                    StartAvatar {
                        anchors.verticalCenter: parent.verticalCenter
                        source: StartMenuController.userAvatar
                        size: 32
                        glyphColor: root.textMain
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: StartMenuController.userName
                        color: root.textMain
                        font.family: root.fontFamily
                        font.pixelSize: 13
                    }
                }
                MouseArea {
                    id: userArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        const p = userButton.mapToItem(root, 0, 0)
                        popup.target = ""
                        popup.popup(p.x, p.y - 96, [
                            { text: root.tr("shell.startmenu.lock", "Lock"), glyph: "lock", action: "lock" },
                            { text: root.tr("shell.startmenu.sign_out", "Sign out"), glyph: "logout", action: "logout" }
                        ])
                    }
                }
            }

            Row {
                id: footerRow
                anchors.right: parent.right
                anchors.rightMargin: 52
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                Repeater {
                    model: StartMenuController.footerShortcuts
                    delegate: W11IconButton {
                        id: shortcut
                        objectName: "footerShortcut-" + modelData
                        required property string modelData
                        glyph: root.footerActions[modelData].glyph
                        tooltip: root.footerActions[modelData].label
                        z: shortcutDrag.active ? 1 : 0
                        transform: Translate { x: shortcutDrag.active ? shortcutDrag.activeTranslation.x : 0 }

                        DragHandler {
                            id: shortcutDrag
                            target: null
                            acceptedButtons: Qt.LeftButton
                            xAxis.enabled: true
                            yAxis.enabled: false
                            onGrabChanged: (transition, eventPoint) => {
                                if (transition !== PointerDevice.UngrabExclusive || !StartMenuController.open)
                                    return
                                const point = footerRow.mapFromItem(null,
                                    eventPoint.scenePosition.x, eventPoint.scenePosition.y)
                                const target = Math.max(0, Math.min(StartMenuController.footerShortcuts.length - 1,
                                    Math.floor(point.x / (shortcut.width + footerRow.spacing))))
                                StartMenuController.moveFooterShortcut(shortcut.modelData, target)
                            }
                        }

                        onClicked: {
                            switch (modelData) {
                            case "documents":
                            case "home":
                                StartMenuController.openFolder(modelData)
                                break
                            case "settings":
                                StartMenuController.openSettings()
                                break
                            case "power": {
                                const p = mapToItem(root, 0, 0)
                                popup.target = ""
                                popup.popup(p.x - 100, p.y - 170, [
                                    { text: root.tr("shell.startmenu.sleep", "Sleep"), glyph: "sleep", action: "sleep" },
                                    { text: root.tr("shell.startmenu.shutdown", "Shut down"), glyph: "power", action: "shutdown" },
                                    { text: root.tr("shell.startmenu.restart", "Restart"), glyph: "restart", action: "restart" },
                                    {},
                                    { text: root.tr("shell.startmenu.lock", "Lock"), glyph: "lock", action: "lock" }
                                ])
                                break
                            }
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
        dark: root.dark
        fontFamily: root.fontFamily
        onTriggered: action => root.runAction(action, popup.target)
    }

    // ---- Local components -------------------------------------------------

    component W11PillButton: Rectangle {
        id: pill
        property string text: ""
        property string glyph: ""
        property bool glyphFirst: false
        signal clicked()
        width: pillRow.width + 20
        height: 24
        radius: 4
        color: pillArea.pressed ? root.pressFill : pillArea.containsMouse ? root.hoverFill
            : (root.dark ? Qt.rgba(1, 1, 1, 0.045) : Qt.rgba(1, 1, 1, 0.7))
        border.color: root.strokeColor
        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: 6
            layoutDirection: pill.glyphFirst ? Qt.LeftToRight : Qt.RightToLeft
            StartGlyph {
                visible: pill.glyph !== ""
                anchors.verticalCenter: parent.verticalCenter
                name: pill.glyph
                size: 12
                color: root.textMain
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: pill.text
                color: root.textMain
                font.family: root.fontFamily
                font.pixelSize: 12
            }
        }
        MouseArea { id: pillArea; anchors.fill: parent; hoverEnabled: true; onClicked: pill.clicked() }
    }

    component W11IconButton: Rectangle {
        id: iconButton
        property string glyph: ""
        property string tooltip: ""
        signal clicked()
        width: 40
        height: 40
        radius: 4
        color: iconArea.pressed ? root.pressFill : iconArea.containsMouse ? root.hoverFill : "transparent"
        StartGlyph {
            anchors.centerIn: parent
            name: iconButton.glyph
            size: 16
            color: root.textMain
        }
        MouseArea { id: iconArea; anchors.fill: parent; hoverEnabled: true; onClicked: iconButton.clicked() }
    }

    component W11Tile: Item {
        id: tile
        property var app: null
        signal activated()
        signal contextRequested(real x, real y)
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: 4
            color: tileArea.pressed ? root.pressFill : tileArea.containsMouse ? root.hoverFill : "transparent"
        }
        StartAppIcon {
            y: 14
            anchors.horizontalCenter: parent.horizontalCenter
            app: tile.app
            size: 32
            scale: tileArea.pressed ? 0.9 : 1
            Behavior on scale { NumberAnimation { duration: 90 } }
        }
        Text {
            y: 54
            width: parent.width - 8
            anchors.horizontalCenter: parent.horizontalCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: tile.app ? tile.app.name : ""
            color: root.textMain
            font.family: root.fontFamily
            font.pixelSize: 12
        }
        MouseArea {
            id: tileArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => mouse.button === Qt.RightButton
                ? tile.contextRequested(mouse.x, mouse.y) : tile.activated()
        }
    }

    component W11Row: Item {
        id: row
        property var app: null
        property int iconSize: 24
        property int leftInset: 12
        property string subtitle: ""
        property bool selected: false
        property color accent: root.accent
        readonly property bool hovered: rowArea.containsMouse
        signal activated()
        signal contextRequested(real x, real y)
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: 4
            color: row.selected ? (root.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05))
                : rowArea.pressed ? root.pressFill : rowArea.containsMouse ? root.hoverFill : "transparent"
            Rectangle {
                visible: row.selected
                width: 3
                height: 16
                radius: 1.5
                anchors.verticalCenter: parent.verticalCenter
                color: row.accent
            }
        }
        StartAppIcon {
            id: rowIcon
            x: row.leftInset
            anchors.verticalCenter: parent.verticalCenter
            app: row.app
            size: row.iconSize
        }
        Column {
            anchors.left: rowIcon.right
            anchors.leftMargin: 12
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: row.app ? row.app.name : ""
                color: root.textMain
                font.family: root.fontFamily
                font.pixelSize: 13
            }
            Text {
                visible: row.subtitle !== ""
                width: parent.width
                elide: Text.ElideRight
                text: row.subtitle
                color: root.textSecondary
                font.family: root.fontFamily
                font.pixelSize: 12
            }
        }
        MouseArea {
            id: rowArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => mouse.button === Qt.RightButton
                ? row.contextRequested(mouse.x, mouse.y) : row.activated()
        }
    }
}
