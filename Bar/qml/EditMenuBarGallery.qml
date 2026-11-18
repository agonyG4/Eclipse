import QtQuick
import "components"

// Shown below the bar while the menu bar is edited, like macOS "Edit
// Controls": every available item as a tile, filtered by a category sidebar
// and a search field. Hidden tiles can be clicked or dragged up into the bar.
PopupCard {
    id: root
    objectName: "editMenuBarGallery"

    ShellBarTheme { id: theme }

    property var barController: null
    property var popupController: null
    // The overlay's output key and a window-sized item the drag ghost floats in
    // (it must not be clipped or faded with the card).
    property string outputKey: ""
    property Item ghostHost: null
    property int maxHeight: 440
    readonly property var store: barController ? barController.statusOrderStore : null
    readonly property var allItems: store ? store.availableItems : []

    property string category: "all"
    property string searchText: ""
    readonly property var categories: [
        { id: "all", title: "All" },
        { id: "system", title: "System" },
        { id: "apps", title: "Apps" }
    ]
    readonly property var filteredItems: {
        const needle = root.searchText.trim().toLowerCase()
        return root.allItems.filter(item => {
            if (root.category !== "all" && item.category !== root.category)
                return false
            if (needle === "")
                return true
            return root.itemTitle(item).toLowerCase().indexOf(needle) >= 0
        })
    }

    // Drag-to-bar state (readable by tests).
    readonly property bool dragActive: ghost.active
    readonly property string dragKey: ghost.itemKey

    readonly property int tileWidth: 96
    readonly property int tileHeight: 100
    readonly property int sidebarWidth: 176

    implicitWidth: 720
    implicitHeight: Math.min(root.maxHeight, 440)
    cardPadding: 18
    focus: visible

    function itemTitle(item) {
        return item.title !== "" ? item.title : item.key
    }

    function finish() {
        if (root.store)
            root.store.clearDropProbe()
        if (root.barController)
            root.barController.menuBarEditing = false
        if (root.popupController)
            root.popupController.close()
    }

    onVisibleChanged: if (visible) forceActiveFocus()
    Keys.onEscapePressed: root.finish()

    Item {
        id: body
        width: parent.width
        height: root.implicitHeight - root.cardPadding * 2

        PopupHeader {
            id: header
            anchors.left: parent.left
            anchors.top: parent.top
            width: parent.width - doneButton.width - 12
            title: "Edit Menu Bar"
        }

        Rectangle {
            id: doneButton
            objectName: "editMenuBarDone"
            anchors.right: parent.right
            anchors.verticalCenter: header.verticalCenter
            width: Math.max(72, doneLabel.implicitWidth + 28)
            height: 30
            radius: height / 2
            color: doneMouse.pressed ? theme.shellPressed
                : doneMouse.containsMouse ? theme.shellHover : theme.shellSeparator
            Behavior on color { ColorAnimation { duration: theme.animationFast } }

            Text {
                id: doneLabel
                anchors.centerIn: parent
                text: "Done"
                color: theme.shellTextActive
                font: theme.typography.font("label")
                renderType: Text.NativeRendering
            }

            MouseArea {
                id: doneMouse
                objectName: "editMenuBarDoneMouse"
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.finish()
            }
        }

        Text {
            id: hint
            objectName: "editMenuBarHint"
            anchors.top: header.bottom
            anchors.topMargin: 2
            anchors.left: parent.left
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Drag items into the menu bar, or click one to add it. "
                + "Drag items in the bar to rearrange them, or pull one down to remove it."
            color: theme.shellTextSecondary
            font: theme.typography.font("caption")
            lineHeight: theme.typography.role("caption").lineHeight
            lineHeightMode: Text.ProportionalHeight
            renderType: Text.NativeRendering
        }

        Item {
            id: sidebar
            objectName: "editMenuBarSidebar"
            anchors.left: parent.left
            anchors.top: hint.bottom
            anchors.topMargin: 14
            anchors.bottom: parent.bottom
            width: root.sidebarWidth

            Rectangle {
                id: searchBox
                objectName: "editMenuBarSearchBox"
                width: parent.width
                height: 32
                radius: 10
                color: theme.shellSeparator
                border.width: searchInput.activeFocus ? 1 : 0
                border.color: theme.shellBorderHover

                Text {
                    id: searchGlyph
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: "󰍉"
                    color: theme.shellIconMuted
                    font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
                }

                TextInput {
                    id: searchInput
                    objectName: "editMenuBarSearch"
                    anchors.left: searchGlyph.right
                    anchors.leftMargin: 8
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    clip: true
                    color: theme.shellTextActive
                    selectionColor: theme.shellActive
                    selectedTextColor: theme.shellTextActive
                    font: theme.typography.font("label")
                    renderType: Text.NativeRendering
                    onTextChanged: root.searchText = text
                    Keys.onEscapePressed: {
                        if (text !== "")
                            text = ""
                        else
                            root.finish()
                    }

                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        visible: searchInput.text === "" && !searchInput.preeditText
                        text: "Search"
                        color: theme.shellTextDim
                        font: searchInput.font
                        renderType: Text.NativeRendering
                    }
                }
            }

            Column {
                anchors.top: searchBox.bottom
                anchors.topMargin: 12
                width: parent.width
                spacing: 2

                Repeater {
                    model: root.categories

                    delegate: Rectangle {
                        id: categoryRow
                        required property var modelData
                        objectName: "editMenuBarCategory"
                        readonly property string categoryId: modelData.id
                        readonly property bool selected: root.category === modelData.id
                        width: parent.width
                        height: 32
                        radius: theme.shellRadiusMedium
                        color: selected ? theme.shellHover
                            : categoryMouse.containsMouse ? theme.shellSeparator : "transparent"
                        Behavior on color { ColorAnimation { duration: theme.animationFast } }

                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: categoryRow.modelData.title
                            color: categoryRow.selected ? theme.shellTextActive
                                                        : theme.shellTextSecondary
                            font: theme.typography.font("label")
                            renderType: Text.NativeRendering
                        }

                        MouseArea {
                            id: categoryMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.category = categoryRow.categoryId
                        }
                    }
                }
            }

            Text {
                objectName: "editMenuBarReset"
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                text: "Reset to Default"
                color: resetMouse.containsMouse ? theme.shellTextActive : theme.shellTextSecondary
                font: theme.typography.font("label")
                renderType: Text.NativeRendering

                MouseArea {
                    id: resetMouse
                    anchors.fill: parent
                    anchors.margins: -6
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: if (root.store) root.store.resetToDefault()
                }
            }
        }

        Rectangle {
            id: divider
            anchors.left: sidebar.right
            anchors.leftMargin: 14
            anchors.top: sidebar.top
            anchors.bottom: sidebar.bottom
            width: 1
            color: theme.shellSeparator
        }

        Flickable {
            id: gridView
            objectName: "editMenuBarGrid"
            anchors.left: divider.right
            anchors.leftMargin: 14
            anchors.right: parent.right
            anchors.top: sidebar.top
            anchors.bottom: parent.bottom
            clip: true
            contentWidth: width
            contentHeight: tileFlow.height
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height && !ghost.active

            Flow {
                id: tileFlow
                width: gridView.width
                spacing: 6

                Repeater {
                    id: tileRepeater
                    model: root.filteredItems

                    delegate: Item {
                        id: tile
                        required property var modelData
                        objectName: "editMenuBarTile"
                        readonly property string itemKey: modelData.key
                        readonly property bool inBar: modelData.inBar
                        readonly property bool removable: modelData.removable
                        readonly property string title: root.itemTitle(modelData)
                        width: root.tileWidth
                        height: root.tileHeight

                        MouseArea {
                            id: tileMouse
                            objectName: "editMenuBarTileMouse"
                            anchors.fill: parent
                            hoverEnabled: true
                            preventStealing: !tile.inBar
                            cursorShape: tile.inBar ? Qt.ArrowCursor : Qt.PointingHandCursor
                            property point pressPoint
                            property bool dragged: false
                            // A drag that ends over the tile must not count as a click.
                            property bool wasDragged: false

                            function scenePoint(mouse) {
                                return tileMouse.mapToItem(null, mouse.x, mouse.y)
                            }

                            onPressed: mouse => {
                                pressPoint = Qt.point(mouse.x, mouse.y)
                                dragged = false
                                wasDragged = false
                            }
                            onPositionChanged: mouse => {
                                if (!pressed || tile.inBar || !root.store)
                                    return
                                if (!dragged) {
                                    if (Math.hypot(mouse.x - pressPoint.x, mouse.y - pressPoint.y) < 8)
                                        return
                                    dragged = true
                                    wasDragged = true
                                    ghost.begin(tile.modelData, tileMouse.mapToItem(root, square.x
                                        + square.width / 2, square.y + square.height / 2))
                                }
                                const scene = scenePoint(mouse)
                                ghost.moveToScene(scene.x, scene.y)
                                root.store.probeDrop(root.outputKey, scene.x, scene.y)
                            }
                            onReleased: mouse => {
                                if (!dragged)
                                    return
                                dragged = false
                                const scene = scenePoint(mouse)
                                const target = root.store.dropTarget(root.outputKey, scene.x, scene.y)
                                root.store.clearDropProbe()
                                if (target.inside) {
                                    // The model change destroys this delegate, so
                                    // finish with the ghost first.
                                    const key = tile.itemKey
                                    ghost.dropIn()
                                    root.store.showItemAt(key, target.before)
                                } else {
                                    ghost.flyBack()
                                }
                            }
                            onCanceled: {
                                if (dragged) {
                                    if (root.store)
                                        root.store.clearDropProbe()
                                    ghost.flyBack()
                                    dragged = false
                                }
                            }
                            onClicked: {
                                if (!wasDragged && !tile.inBar && root.store)
                                    root.store.setHidden(tile.itemKey, false)
                            }
                        }

                        Rectangle {
                            id: square
                            objectName: "editMenuBarTileSquare"
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top
                            anchors.topMargin: 4
                            width: 56
                            height: 56
                            radius: 14
                            color: tileMouse.pressed ? theme.shellPressed
                                : tileMouse.containsMouse ? theme.shellHover : theme.shellSeparator
                            opacity: tile.inBar ? 0.5 : 1
                            Behavior on color { ColorAnimation { duration: theme.animationFast } }

                            EditItemIcon {
                                anchors.centerIn: parent
                                icon: tile.modelData.icon
                                glyph: tile.modelData.glyph
                                size: 28
                                opacity: ghost.active && ghost.itemKey === tile.itemKey ? 0.35 : 1
                            }
                        }

                        // "In Menu Bar": a small checkmark on the dimmed square.
                        Rectangle {
                            objectName: "editMenuBarTileCheck"
                            visible: tile.inBar
                            anchors.right: square.right
                            anchors.rightMargin: -4
                            anchors.bottom: square.bottom
                            anchors.bottomMargin: -4
                            width: 18
                            height: 18
                            radius: 9
                            color: theme.shellIconAccent
                            Text {
                                anchors.centerIn: parent
                                text: "✓"
                                color: "white"
                                font { pixelSize: 11; bold: true }
                            }
                        }

                        // Hover affordance: "+" adds a hidden item, "−" removes
                        // a removable one that is in the bar.
                        Rectangle {
                            objectName: "editMenuBarTileAction"
                            readonly property bool adds: !tile.inBar
                            visible: tileMouse.containsMouse && !ghost.active
                                && (adds || tile.removable)
                            anchors.left: square.left
                            anchors.leftMargin: -5
                            anchors.top: square.top
                            anchors.topMargin: -5
                            width: 20
                            height: 20
                            radius: 10
                            color: adds ? "#2fb350" : "#8e8e93"
                            Rectangle {
                                anchors.centerIn: parent
                                width: 10; height: 2; radius: 1
                                color: "white"
                            }
                            Rectangle {
                                visible: parent.adds
                                anchors.centerIn: parent
                                width: 2; height: 10; radius: 1
                                color: "white"
                            }
                            MouseArea {
                                objectName: "editMenuBarTileActionMouse"
                                anchors.fill: parent
                                anchors.margins: -3
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.store.setHidden(tile.itemKey, tile.inBar)
                            }
                        }

                        Text {
                            id: nameLabel
                            objectName: "editMenuBarTileName"
                            anchors.top: square.bottom
                            anchors.topMargin: 6
                            anchors.left: parent.left
                            anchors.right: parent.right
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: tile.title
                            color: tile.inBar ? theme.shellTextDim : theme.shellTextActive
                            font: theme.typography.font("label")
                            renderType: Text.NativeRendering
                        }

                        Text {
                            objectName: "editMenuBarTileState"
                            visible: tile.inBar
                            anchors.top: nameLabel.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: tile.removable ? "In Menu Bar" : "Always Shown"
                            color: theme.shellTextDim
                            font: theme.typography.font("caption")
                            renderType: Text.NativeRendering
                        }
                    }
                }
            }

            Text {
                objectName: "editMenuBarEmpty"
                anchors.centerIn: parent
                visible: root.filteredItems.length === 0
                text: root.searchText !== "" ? "No results" : "Nothing here"
                color: theme.shellTextDim
                font: theme.typography.font("label")
                renderType: Text.NativeRendering
            }
        }
    }

    // Floating copy of the dragged tile. The overlay holds the pointer during
    // the press, so the ghost follows it across the whole output.
    Item {
        id: ghost
        objectName: "editMenuBarDragGhost"
        parent: root.ghostHost ? root.ghostHost : root
        z: 100
        width: 56
        height: 56
        visible: active || returning
        property bool active: false
        property bool returning: false
        property string itemKey: ""
        property point home: Qt.point(0, 0)
        property var info: ({ icon: "", glyph: "" })
        opacity: 0.92
        scale: 1.12
        transformOrigin: Item.Center

        function toHost(sceneX, sceneY) {
            const host = root.ghostHost ? root.ghostHost : root
            return host.mapFromItem(null, sceneX, sceneY)
        }

        function begin(info, homeInRoot) {
            flight.stop()
            ghost.info = info
            ghost.itemKey = info.key
            const host = root.ghostHost ? root.ghostHost : root
            home = root.mapToItem(host, homeInRoot.x, homeInRoot.y)
            returning = false
            opacity = 0.92
            scale = 1.12
            active = true
            x = home.x - width / 2
            y = home.y - height / 2
        }

        function moveToScene(sceneX, sceneY) {
            const p = toHost(sceneX, sceneY)
            x = p.x - width / 2
            y = p.y - height / 2
        }

        function flyBack() {
            active = false
            returning = true
            flight.toX = home.x - width / 2
            flight.toY = home.y - height / 2
            flight.fade = false
            flight.restart()
        }

        function dropIn() {
            active = false
            returning = true
            flight.toX = x
            flight.toY = y
            flight.fade = true
            flight.restart()
        }

        Rectangle {
            anchors.fill: parent
            radius: 14
            color: theme.shellHover
            border.width: 1
            border.color: theme.shellBorderHover

            EditItemIcon {
                anchors.centerIn: parent
                icon: ghost.info.icon
                glyph: ghost.info.glyph
                size: 28
            }
        }

        ParallelAnimation {
            id: flight
            property real toX: 0
            property real toY: 0
            property bool fade: false
            NumberAnimation {
                target: ghost; property: "x"; to: flight.toX
                duration: 200; easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: ghost; property: "y"; to: flight.toY
                duration: 200; easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: ghost; property: "opacity"; to: 0
                duration: flight.fade ? 160 : 200; easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: ghost; property: "scale"; to: flight.fade ? 0.8 : 1
                duration: 200; easing.type: Easing.OutCubic
            }
            onFinished: ghost.returning = false
        }
    }
}
