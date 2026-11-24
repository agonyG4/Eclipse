pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared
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
    readonly property real blurRadius: 0

    readonly property bool dark: !shellMaterial.isLight
    readonly property string fontFamily: shellMaterial.fontFamily
    readonly property color accent: "#0078d7"
    readonly property color textMain: dark ? "#ffffff" : "#000000"
    readonly property color textSecondary: dark ? Qt.rgba(1, 1, 1, 0.6) : Qt.rgba(0, 0, 0, 0.6)
    readonly property color hoverFill: dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.08)
    readonly property color pressFill: dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.14)

    readonly property bool taskbarStyle: typeof DockController !== "undefined" && DockController
        && DockController.taskbar
    readonly property int bottomGap: taskbarStyle ? DockController.taskbarHeight : 96
    // Top edge of the taskbar: the panel slides out below it, behind the bar.
    readonly property real tuckBottom: taskbarStyle ? height - DockController.taskbarHeight : height

    property string query: ""
    property bool railExpanded: false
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

    function appMenu(app, x, y) {
        const pinned = StartMenuController.isPinned(app.id)
        const onTaskbar = DockController.isPinned(app.id)
        popup.target = app.id
        popup.popup(x, y, [
            { text: tr("shell.startmenu.open", "Open"), glyph: "open", action: "open" },
            {},
            pinned
                ? { text: tr("shell.startmenu.unpin_start", "Unpin from Start"), glyph: "unpin", action: "unpin" }
                : { text: tr("shell.startmenu.pin_start", "Pin to Start"), glyph: "pin", action: "pin" },
            onTaskbar
                ? { text: tr("shell.startmenu.unpin_taskbar", "Unpin from taskbar"), glyph: "taskbar", action: "untaskbar" }
                : { text: tr("shell.startmenu.pin_taskbar", "Pin to taskbar"), glyph: "taskbar", action: "taskbar" }
        ])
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
            if (!StartMenuController.open)
                return
            searchInput.text = ""
            root.railExpanded = false
            letterGrid.visible = false
            appList.positionViewAtBeginning()
        }
    }

    // Everything below the taskbar is cut off, so the panel enters and leaves
    // from behind the bar instead of in front of it.
    Item {
        id: panelClip
        width: root.width
        height: root.tuckBottom
        clip: true
    }

    // The blur follows the visible part of the panel only.
    Item {
        id: blurFrame
        x: panel.x
        y: panel.y
        width: panel.width
        height: Math.max(0, Math.min(panel.height, root.tuckBottom - panel.y))
        visible: height > 0
    }

    Rectangle {
        id: panel
        parent: panelClip

        readonly property real restY: root.height - root.bottomGap - height

        width: Math.min(680, root.width)
        height: Math.min(660, root.height - root.bottomGap)
        x: 0
        // The slide and fade are progress values, so a change of the window
        // height (the first map, a new output size) moves the panel to its
        // rest position without animating it down from the top.
        property real slide: StartMenuController.open ? 1 : 0
        property real fade: root.taskbarStyle || StartMenuController.open ? 1 : 0
        readonly property real travel: root.taskbarStyle
            ? height + root.bottomGap - DockController.taskbarHeight + 2 : 40
        y: restY + (1 - slide) * travel
        opacity: fade
        color: root.dark ? Qt.rgba(0.12, 0.12, 0.12, 0.88) : Qt.rgba(0.9, 0.9, 0.9, 0.9)
        clip: true

        Behavior on slide { NumberAnimation { duration: StartMenuController.open ? 260 : 200; easing.type: StartMenuController.open ? Easing.OutCubic : Easing.InCubic } }
        Behavior on fade { NumberAnimation { duration: StartMenuController.open ? 140 : 120 } }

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
                color: root.dark ? Qt.rgba(0.12, 0.12, 0.12, 0.98) : Qt.rgba(0.9, 0.9, 0.9, 0.98)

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
                            color: cellArea.containsMouse && available ? root.hoverFill : "transparent"
                            border.color: cellArea.containsMouse && available ? Qt.rgba(1, 1, 1, 0.35) : "transparent"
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

                Flow {
                    width: tiles.width
                    spacing: 4
                    Repeater {
                        model: StartMenuController.pinned
                        delegate: W10Tile {
                            required property var modelData
                            required property int index
                            app: modelData
                            // Windows 10 groups lead with a wide tile.
                            wide: index === 0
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

            ListView {
                id: resultList
                width: Math.round(parent.width * 0.5)
                height: parent.height
                topMargin: 8
                clip: true
                model: root.results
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
                    visible: root.results.length === 0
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
                color: root.dark ? Qt.rgba(1, 1, 1, 0.05) : Qt.rgba(1, 1, 1, 0.5)

                Column {
                    width: parent.width
                    y: 36
                    spacing: 8
                    StartAppIcon {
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
                    Rectangle { x: 12; width: parent.width - 24; height: 1; color: Qt.rgba(1, 1, 1, 0.12) }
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
                            width: parent.width
                            height: 36
                            color: actionArea.containsMouse ? root.hoverFill : "transparent"
                            StartGlyph {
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
            Keys.onEscapePressed: {
                if (text.length > 0)
                    text = ""
                else if (letterGrid.visible)
                    letterGrid.visible = false
                else
                    StartMenuController.close()
            }
            Keys.onReturnPressed: if (root.bestMatch) StartMenuController.launch(root.bestMatch.id)
            Keys.onEnterPressed: if (root.bestMatch) StartMenuController.launch(root.bestMatch.id)
            Keys.onDownPressed: if (root.searching) root.selectedIndex = Math.min(root.results.length - 1, root.selectedIndex + 1)
            Keys.onUpPressed: if (root.searching) root.selectedIndex = Math.max(0, root.selectedIndex - 1)
        }

        // The rail: collapsed icons, expanded with labels over the list.
        Rectangle {
            id: rail
            width: root.railExpanded ? 256 : 48
            height: parent.height
            color: root.railExpanded
                ? (root.dark ? Qt.rgba(0.16, 0.16, 0.16, 0.98) : Qt.rgba(0.95, 0.95, 0.95, 0.98))
                : "transparent"
            clip: true
            z: 5

            Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

            Column {
                width: parent.width
                W10RailButton {
                    glyph: "menu"
                    label: root.tr("shell.startmenu.start", "START")
                    bold: true
                    onClicked: root.railExpanded = !root.railExpanded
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
                    onClicked: {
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
                    onClicked: StartMenuController.openFolder("documents")
                }
                W10RailButton {
                    glyph: "pictures"
                    label: root.tr("shell.startmenu.pictures", "Pictures")
                    onClicked: StartMenuController.openFolder("pictures")
                }
                W10RailButton {
                    glyph: "settings"
                    label: root.tr("shell.startmenu.settings", "Settings")
                    onClicked: StartMenuController.openSettings()
                }
                W10RailButton {
                    id: powerButton
                    glyph: "power"
                    label: root.tr("shell.startmenu.power", "Power")
                    onClicked: {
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

    StartPopupMenu {
        id: popup
        property string target: ""
        dark: root.dark
        menuRadius: 0
        fontFamily: root.fontFamily
        onTriggered: action => root.runAction(action, popup.target)
    }

    // ---- Local components -------------------------------------------------

    component W10RailButton: Rectangle {
        id: railButton
        property string glyph: ""
        property string label: ""
        property bool avatar: false
        property bool bold: false
        signal clicked()
        width: parent ? parent.width : 48
        height: 48
        color: railArea.pressed ? root.pressFill : railArea.containsMouse ? root.hoverFill : "transparent"
        StartGlyph {
            visible: !railButton.avatar
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            name: railButton.glyph
            size: 16
            color: root.textMain
        }
        StartAvatar {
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
            Behavior on opacity { NumberAnimation { duration: 120 } }
        }
        MouseArea { id: railArea; anchors.fill: parent; hoverEnabled: true; onClicked: railButton.clicked() }
    }

    component W10AppRow: Rectangle {
        id: row
        property var app: null
        property int iconSize: 24
        property string subtitle: ""
        property bool selected: false
        readonly property bool hovered: rowArea.containsMouse
        height: 40
        color: row.selected ? root.pressFill : rowArea.pressed ? root.pressFill
            : rowArea.containsMouse ? root.hoverFill : "transparent"
        // Windows 10 sets small icons on an accent plate.
        Rectangle {
            id: plate
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            width: row.iconSize + 8
            height: row.iconSize + 8
            color: Qt.rgba(0, 0.47, 0.84, 0.85)
            StartAppIcon {
                anchors.centerIn: parent
                app: row.app
                size: row.iconSize
            }
        }
        Column {
            anchors.left: plate.right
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
                font.pixelSize: 14
            }
            Text {
                visible: row.subtitle !== ""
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
            onClicked: mouse => {
                if (mouse.button === Qt.RightButton) {
                    const p = mapToItem(root, mouse.x, mouse.y)
                    root.appMenu(row.app, p.x, p.y)
                } else {
                    StartMenuController.launch(row.app.id)
                }
            }
        }
    }

    component W10Tile: Rectangle {
        id: tile
        property var app: null
        property bool wide: false
        readonly property int unit: Math.floor((tiles.width - 8) / 3)
        width: wide ? unit * 2 + 4 : unit
        height: unit
        color: tileArea.pressed ? Qt.rgba(0, 0.47, 0.84, 0.65) : Qt.rgba(0, 0.47, 0.84, 0.80)
        border.color: tileArea.containsMouse ? Qt.rgba(1, 1, 1, 0.45) : "transparent"
        border.width: 2
        scale: tileArea.pressed ? 0.97 : 1
        Behavior on scale { NumberAnimation { duration: 80 } }
        StartAppIcon {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -8
            app: tile.app
            size: Math.round(tile.unit * 0.36)
        }
        Text {
            x: 8
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 6
            width: parent.width - 16
            elide: Text.ElideRight
            text: tile.app ? tile.app.name : ""
            color: "white"
            font.family: root.fontFamily
            font.pixelSize: 12
        }
        MouseArea {
            id: tileArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => {
                if (mouse.button === Qt.RightButton) {
                    const p = mapToItem(root, mouse.x, mouse.y)
                    root.appMenu(tile.app, p.x, p.y)
                } else {
                    StartMenuController.launch(tile.app.id)
                }
            }
        }
    }
}
