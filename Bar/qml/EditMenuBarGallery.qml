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
        { id: "all", title: "All", glyph: "󰅰" },
        { id: "system", title: "System", glyph: "󰍜" },
        { id: "apps", title: "Apps", glyph: "󰀻" }
    ]
    readonly property color accent: theme.shellIconAccent
    readonly property color plateColor: theme.isLight ? Qt.rgba(0, 0, 0, 0.06)
                                                      : Qt.rgba(1, 1, 1, 0.10)
    readonly property color plateHoverColor: theme.isLight ? Qt.rgba(0, 0, 0, 0.11)
                                                           : Qt.rgba(1, 1, 1, 0.17)
    readonly property color plateBorderColor: theme.isLight ? Qt.rgba(0, 0, 0, 0.08)
                                                            : Qt.rgba(1, 1, 1, 0.10)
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

    function categoryCount(id) {
        let n = 0
        for (const item of root.allItems) {
            if (id === "all" || item.category === id)
                ++n
        }
        return n
    }

    // Drag-to-bar state (readable by tests).
    readonly property bool dragActive: ghost.active
    readonly property string dragKey: ghost.itemKey

    readonly property int tileWidth: 84
    readonly property int tileHeight: 104
    readonly property int sidebarWidth: 170
    readonly property int plateSize: 60
    readonly property int sidebarMinHeight: 190
    readonly property real headerHeight: titleText.implicitHeight + 4 + hint.implicitHeight
    readonly property real contentHeight: Math.max(root.sidebarMinHeight, tileFlow.height, 120)

    implicitWidth: 640
    implicitHeight: Math.max(300, Math.min(root.maxHeight,
        root.cardPadding * 2 + root.headerHeight + 14 + root.contentHeight))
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

        Text {
            id: titleText
            objectName: "editMenuBarTitle"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.right: doneButton.left
            anchors.rightMargin: 12
            text: "Edit Menu Bar"
            elide: Text.ElideRight
            color: theme.shellTextActive
            font: theme.typography.font("title")
            renderType: Text.NativeRendering
        }

        Rectangle {
            id: doneButton
            objectName: "editMenuBarDone"
            anchors.right: parent.right
            anchors.verticalCenter: titleText.verticalCenter
            width: Math.max(64, doneLabel.implicitWidth + 28)
            height: 26
            radius: height / 2
            color: doneMouse.pressed ? Qt.darker(root.accent, 1.2)
                : doneMouse.containsMouse ? Qt.lighter(root.accent, 1.12) : root.accent
            Behavior on color { ColorAnimation { duration: theme.animationFast } }

            Text {
                id: doneLabel
                anchors.centerIn: parent
                text: "Done"
                color: "white"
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
            anchors.top: titleText.bottom
            anchors.topMargin: 4
            anchors.left: parent.left
            width: parent.width
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            text: "Drag items into the menu bar to add them. "
                + "Drag items in the bar to rearrange, or pull one down to remove it."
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
                height: 30
                radius: 9
                color: searchInput.activeFocus ? Qt.rgba(1, 1, 1, theme.isLight ? 0.5 : 0.14)
                    : (theme.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.10))
                border.width: 1
                border.color: searchInput.activeFocus ? root.accent : root.plateBorderColor
                Behavior on color { ColorAnimation { duration: theme.animationFast } }
                Behavior on border.color { ColorAnimation { duration: theme.animationFast } }

                Text {
                    id: searchGlyph
                    anchors.left: parent.left
                    anchors.leftMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    text: "󰍉"
                    color: theme.shellIconMuted
                    font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
                }

                TextInput {
                    id: searchInput
                    objectName: "editMenuBarSearch"
                    anchors.left: searchGlyph.right
                    anchors.leftMargin: 7
                    anchors.right: parent.right
                    anchors.rightMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    clip: true
                    color: theme.shellTextActive
                    selectionColor: root.accent
                    selectedTextColor: "white"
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
                        radius: 9
                        color: selected ? (theme.isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.16))
                            : categoryMouse.containsMouse ? theme.shellSeparator : "transparent"
                        Behavior on color { ColorAnimation { duration: theme.animationFast } }

                        Text {
                            id: categoryGlyph
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 18
                            horizontalAlignment: Text.AlignHCenter
                            text: categoryRow.modelData.glyph
                            color: categoryRow.selected ? root.accent : theme.shellIconMuted
                            font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
                            Behavior on color { ColorAnimation { duration: theme.animationFast } }
                        }

                        Text {
                            anchors.left: categoryGlyph.right
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: categoryRow.modelData.title
                            color: categoryRow.selected ? theme.shellTextActive
                                                        : theme.shellTextSecondary
                            font: theme.typography.font("label")
                            renderType: Text.NativeRendering
                        }

                        Text {
                            objectName: "editMenuBarCategoryCount"
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: String(root.categoryCount(categoryRow.categoryId))
                            color: theme.shellTextDim
                            font: theme.typography.font("caption")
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
                id: resetLabel
                objectName: "editMenuBarReset"
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.bottom: parent.bottom
                text: "Reset to Default"
                color: resetMouse.containsMouse ? theme.shellTextActive : theme.shellTextDim
                font: theme.typography.font("caption")
                renderType: Text.NativeRendering
                Behavior on color { ColorAnimation { duration: theme.animationFast } }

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
                        opacity: 0
                        Component.onCompleted: opacity = 1
                        Behavior on opacity { NumberAnimation { duration: theme.animationFast } }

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

                        // The plate, its picture and badges scale together.
                        Rectangle {
                            id: square
                            objectName: "editMenuBarTileSquare"
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top
                            anchors.topMargin: 8
                            width: root.plateSize
                            height: root.plateSize
                            radius: 16
                            color: tileMouse.containsMouse && !tile.inBar ? root.plateHoverColor
                                : root.plateColor
                            border.width: 1
                            border.color: root.plateBorderColor
                            scale: tileMouse.pressed && !tile.inBar ? 0.96
                                : tileMouse.containsMouse && !tile.inBar ? 1.04 : 1
                            Behavior on color { ColorAnimation { duration: theme.animationFast } }
                            Behavior on scale { NumberAnimation { duration: theme.animationQuick; easing.type: Easing.OutCubic } }

                            EditItemIcon {
                                anchors.centerIn: parent
                                icon: tile.modelData.icon
                                glyph: tile.modelData.glyph
                                size: 30
                                opacity: ghost.active && ghost.itemKey === tile.itemKey ? 0.35 : 1
                            }

                            // "In Menu Bar": a blue check on the plate's corner.
                            Rectangle {
                                objectName: "editMenuBarTileCheck"
                                visible: tile.inBar
                                x: parent.width - width + 4
                                y: parent.height - height + 4
                                width: 18
                                height: 18
                                radius: 9
                                color: root.accent
                                border.width: 1.5
                                border.color: theme.isLight ? "white" : Qt.rgba(0, 0, 0, 0.35)
                                Text {
                                    anchors.centerIn: parent
                                    text: "✓"
                                    color: "white"
                                    font { pixelSize: 10; bold: true }
                                }
                            }

                            // Hover affordance: "+" adds a hidden item, "−" removes
                            // a removable one that is in the bar.
                            Rectangle {
                                objectName: "editMenuBarTileAction"
                                readonly property bool adds: !tile.inBar
                                visible: tileMouse.containsMouse && !ghost.active
                                    && (adds || tile.removable)
                                x: -5
                                y: -5
                                width: 20
                                height: 20
                                radius: 10
                                color: adds ? "#2fb350" : "#8e8e93"
                                border.width: 1.5
                                border.color: theme.isLight ? "white" : Qt.rgba(0, 0, 0, 0.35)
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 9; height: 2; radius: 1
                                    color: "white"
                                }
                                Rectangle {
                                    visible: parent.adds
                                    anchors.centerIn: parent
                                    width: 2; height: 9; radius: 1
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
                        }

                        Text {
                            id: nameLabel
                            objectName: "editMenuBarTileName"
                            anchors.top: square.bottom
                            anchors.topMargin: 8
                            anchors.left: parent.left
                            anchors.right: parent.right
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: tile.title
                            color: theme.shellTextActive
                            font: theme.typography.font("label")
                            renderType: Text.NativeRendering
                        }

                        Text {
                            objectName: "editMenuBarTileState"
                            anchors.top: nameLabel.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: !tile.inBar ? "Click to Add"
                                : tile.removable ? "In Menu Bar" : "Always Shown"
                            color: theme.shellTextDim
                            font: theme.typography.font("caption")
                            renderType: Text.NativeRendering
                        }
                    }
                }
            }
        }

        Text {
            objectName: "editMenuBarEmpty"
            x: gridView.x + 12
            y: gridView.y + (gridView.height - height) / 2
            width: gridView.width - 24
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: root.filteredItems.length === 0
            text: root.searchText !== "" ? "No results"
                : root.category === "apps" ? "No apps are showing menu bar icons."
                : "Nothing here"
            color: theme.shellTextDim
            font: theme.typography.font("label")
            renderType: Text.NativeRendering
        }
    }

    // Floating copy of the dragged tile. The overlay holds the pointer during
    // the press, so the ghost follows it across the whole output.
    Item {
        id: ghost
        objectName: "editMenuBarDragGhost"
        parent: root.ghostHost ? root.ghostHost : root
        z: 100
        width: root.plateSize
        height: root.plateSize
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
            radius: 16
            color: theme.isLight ? Qt.rgba(0, 0, 0, 0.14) : Qt.rgba(1, 1, 1, 0.22)
            border.width: 1
            border.color: theme.shellBorderHover

            EditItemIcon {
                anchors.centerIn: parent
                icon: ghost.info.icon
                glyph: ghost.info.glyph
                size: 30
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
