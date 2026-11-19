import QtQuick
import "components"

// Shown below the bar while the menu bar is edited. Laid out like the macOS
// widget gallery: a sidebar with a search field and the list of items, a grid
// of previews (one per way the item can look) with a name and a description,
// and a footer with a hint and "Done". A preview is clicked or dragged up into
// the bar; the item takes the look of the preview it came from.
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

    // "all" or an item key picked in the sidebar.
    property string category: "all"
    property string searchText: ""
    readonly property color accent: theme.shellIconAccent
    readonly property color plateColor: theme.isLight ? Qt.rgba(0, 0, 0, 0.06)
                                                      : Qt.rgba(1, 1, 1, 0.10)
    readonly property color plateHoverColor: theme.isLight ? Qt.rgba(0, 0, 0, 0.11)
                                                           : Qt.rgba(1, 1, 1, 0.17)
    readonly property color plateBorderColor: theme.isLight ? Qt.rgba(0, 0, 0, 0.08)
                                                            : Qt.rgba(1, 1, 1, 0.10)
    // The preview card: opaque like a widget, so it reads on the blurred panel.
    readonly property color cardFill: theme.isLight ? Qt.rgba(1, 1, 1, 0.92)
                                                    : Qt.rgba(0.14, 0.14, 0.16, 0.92)

    function itemTitle(item) {
        return item.title !== "" ? item.title : item.key
    }

    // What an item shows for one of its variants, in the preview and caption.
    function sampleText(key, variant) {
        if (key === "builtin:clock")
            return variant === "time" ? Qt.formatDateTime(new Date(), "HH:mm")
                                      : Qt.formatDateTime(new Date(), "d MMM  HH:mm")
        if (key === "builtin:volume")
            return variant === "value" ? "60%" : ""
        if (key === "builtin:network")
            return variant === "name" ? "Wi-Fi" : ""
        return ""
    }

    function describe(key, variant) {
        switch (key + "/" + variant) {
        case "builtin:clock/full": return "Shows the date and the time."
        case "builtin:clock/time": return "Shows only the time."
        case "builtin:volume/icon": return "Shows the speaker icon."
        case "builtin:volume/value": return "Shows the icon and the volume level."
        case "builtin:network/icon": return "Shows the connection icon."
        case "builtin:network/name": return "Shows the icon and the network name."
        default: return "Shows its status icon in the menu bar."
        }
    }

    function boldFont(role) {
        const font = theme.typography.font(role)
        font.weight = Font.DemiBold
        return font
    }

    // One preview per variant of each listed item (one for items with a single look).
    readonly property var previews: {
        const needle = root.searchText.trim().toLowerCase()
        const result = []
        for (const item of root.allItems) {
            if (needle !== "") {
                if (root.itemTitle(item).toLowerCase().indexOf(needle) < 0)
                    continue
            } else if (root.category !== "all" && item.key !== root.category) {
                continue
            }
            const options = item.variants && item.variants.length > 1
                ? item.variants : [{ "id": "", "label": "" }]
            for (const option of options) {
                result.push({
                    "key": item.key, "title": root.itemTitle(item),
                    "icon": item.icon, "glyph": item.glyph,
                    "inBar": item.inBar, "removable": item.removable,
                    "optionId": option.id,
                    "current": option.id === "" || item.variant === option.id
                })
            }
        }
        return result
    }

    function applyPreview(preview) {
        if (!root.store)
            return
        if (preview.optionId !== "")
            root.store.setVariant(preview.key, preview.optionId)
        if (!preview.inBar)
            root.store.setHidden(preview.key, false)
    }

    // Drag-to-bar state (readable by tests).
    readonly property bool dragActive: ghost.active
    readonly property string dragKey: ghost.itemKey

    readonly property int sidebarWidth: 200
    readonly property int footerHeight: 46
    readonly property int cellWidth: 168
    readonly property int cellHeight: 176
    readonly property int plateSize: 60

    implicitWidth: 720
    implicitHeight: 400
    cardPadding: 0
    focus: visible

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
        width: root.implicitWidth
        height: root.implicitHeight

        // ── Sidebar: search, then "All" and one row per item ────────────────
        Item {
            id: sidebar
            objectName: "editMenuBarSidebar"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: footer.top
            width: root.sidebarWidth

            Rectangle {
                id: searchBox
                objectName: "editMenuBarSearchBox"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 14
                height: 30
                radius: 8
                color: searchInput.activeFocus ? Qt.rgba(1, 1, 1, theme.isLight ? 0.55 : 0.14)
                    : (theme.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.10))
                border.width: searchInput.activeFocus ? 2 : 0
                border.color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.55)
                Behavior on color { ColorAnimation { duration: theme.animationFast } }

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
                        text: "Search Items"
                        color: theme.shellTextDim
                        font: searchInput.font
                        renderType: Text.NativeRendering
                    }
                }
            }

            Flickable {
                id: sidebarList
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: searchBox.bottom
                anchors.topMargin: 8
                anchors.bottom: parent.bottom
                clip: true
                contentWidth: width
                contentHeight: rowColumn.height + 8
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: rowColumn
                    x: 8
                    width: sidebarList.width - 16
                    spacing: 2

                    Repeater {
                        model: [{ "key": "all", "title": "All Items", "icon": "", "glyph": "󰕮" }]
                            .concat(root.allItems)

                        delegate: Rectangle {
                            id: row
                            required property var modelData
                            objectName: "editMenuBarSidebarRow"
                            readonly property bool selected: root.category === modelData.key
                            width: rowColumn.width
                            height: 38
                            radius: 9
                            color: selected ? root.plateHoverColor
                                : rowMouse.containsMouse ? root.plateColor : "transparent"
                            Behavior on color { ColorAnimation { duration: theme.animationFast } }

                            EditItemIcon {
                                id: rowIcon
                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                icon: row.modelData.icon
                                glyph: row.modelData.glyph
                                size: 24
                            }
                            Text {
                                anchors.left: rowIcon.right
                                anchors.leftMargin: 9
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: row.modelData.key === "all" ? row.modelData.title
                                    : root.itemTitle(row.modelData)
                                color: theme.shellTextActive
                                font: theme.typography.font("label")
                                renderType: Text.NativeRendering
                            }
                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    root.category = row.modelData.key
                                    searchInput.text = ""
                                }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            id: divider
            anchors.left: sidebar.right
            anchors.top: parent.top
            anchors.bottom: footer.top
            width: 1
            color: theme.shellSeparator
        }

        // ── Preview grid ───────────────────────────────────────────────────
        Flickable {
            id: gridView
            objectName: "editMenuBarGrid"
            anchors.left: divider.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: footer.top
            clip: true
            contentWidth: width
            contentHeight: tileFlow.height + 28
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height && !ghost.active

            Flow {
                id: tileFlow
                // Centred: as wide as the cells that fit on one row.
                readonly property int columns: Math.max(1, Math.floor(gridView.width / root.cellWidth))
                readonly property int shown: Math.max(1, Math.min(columns, tileRepeater.count))
                y: 14
                width: shown * root.cellWidth
                x: Math.max(0, Math.round((gridView.width - width) / 2))

                Repeater {
                    id: tileRepeater
                    model: root.previews

                    delegate: Item {
                        id: tile
                        required property var modelData
                        objectName: "editMenuBarTile"
                        readonly property string itemKey: modelData.key
                        readonly property string optionId: modelData.optionId
                        readonly property bool inBar: modelData.inBar
                        readonly property bool removable: modelData.removable
                        readonly property bool inUse: modelData.inBar && modelData.current
                        readonly property string sample: root.sampleText(modelData.key, modelData.optionId)
                        width: root.cellWidth
                        height: root.cellHeight
                        opacity: 0
                        Component.onCompleted: opacity = 1
                        Behavior on opacity { NumberAnimation { duration: theme.animationFast } }

                        MouseArea {
                            id: tileMouse
                            objectName: "editMenuBarTileMouse"
                            anchors.fill: parent
                            hoverEnabled: true
                            preventStealing: !tile.inBar
                            cursorShape: Qt.PointingHandCursor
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
                                    ghost.begin(tile.modelData, tileMouse.mapToItem(root,
                                        plateArea.x + plateArea.width / 2,
                                        plateArea.y + plateArea.height / 2))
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
                                    const option = tile.optionId
                                    ghost.dropIn()
                                    if (option !== "")
                                        root.store.setVariant(key, option)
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
                            onClicked: if (!wasDragged) root.applyPreview(tile.modelData)
                        }

                        // The area the preview card is centred in.
                        Item {
                            id: plateArea
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 104

                            Rectangle {
                                id: square
                                objectName: "editMenuBarTileSquare"
                                anchors.centerIn: parent
                                width: Math.min(root.cellWidth - 16, Math.max(root.plateSize, previewRow.implicitWidth + 28))
                                height: root.plateSize
                                radius: 16
                                color: root.cardFill
                                border.width: tile.inUse ? 2 : 1
                                border.color: tile.inUse ? root.accent : root.plateBorderColor
                                scale: tileMouse.pressed ? 0.97 : tileMouse.containsMouse ? 1.03 : 1
                                Behavior on scale { NumberAnimation { duration: theme.animationQuick; easing.type: Easing.OutCubic } }

                                Row {
                                    id: previewRow
                                    anchors.centerIn: parent
                                    spacing: 7

                                    EditItemIcon {
                                        anchors.verticalCenter: parent.verticalCenter
                                        icon: tile.modelData.icon
                                        glyph: tile.modelData.glyph
                                        size: 26
                                        opacity: ghost.active && ghost.itemKey === tile.itemKey ? 0.35 : 1
                                    }
                                    Text {
                                        visible: tile.sample !== ""
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: tile.sample
                                        color: theme.shellTextActive
                                        font: theme.typography.font("label")
                                        renderType: Text.NativeRendering
                                    }
                                }

                                // "In Menu Bar": a blue check on the card's corner.
                                Rectangle {
                                    objectName: "editMenuBarTileCheck"
                                    visible: tile.inUse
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

                                // Hover affordance: "+" adds, "−" removes a
                                // removable item that is in the bar.
                                Rectangle {
                                    objectName: "editMenuBarTileAction"
                                    readonly property bool adds: !tile.inUse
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
                                        onClicked: {
                                            if (parent.adds)
                                                root.applyPreview(tile.modelData)
                                            else
                                                root.store.setHidden(tile.itemKey, true)
                                        }
                                    }
                                }
                            }
                        }

                        Text {
                            id: nameLabel
                            objectName: "editMenuBarTileName"
                            anchors.top: plateArea.bottom
                            anchors.topMargin: 4
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: tile.modelData.title
                            color: theme.shellTextActive
                            font: root.boldFont("caption")
                            renderType: Text.NativeRendering
                        }

                        Text {
                            objectName: "editMenuBarTileDescription"
                            anchors.top: nameLabel.bottom
                            anchors.topMargin: 2
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                            text: root.describe(tile.itemKey, tile.optionId)
                            color: theme.shellTextSecondary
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
            visible: root.previews.length === 0
            text: root.searchText !== "" ? "No results" : "Nothing here"
            color: theme.shellTextDim
            font: theme.typography.font("label")
            renderType: Text.NativeRendering
        }

        // ── Footer: hint on the left, Done on the right ────────────────────
        Item {
            id: footer
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: root.footerHeight

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: theme.shellSeparator
            }

            Text {
                id: hint
                objectName: "editMenuBarHint"
                anchors.left: parent.left
                anchors.leftMargin: 22
                anchors.right: resetLabel.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                text: "Drag an item to place it in the menu bar…"
                color: theme.shellTextActive
                font: root.boldFont("label")
                renderType: Text.NativeRendering
            }

            Text {
                id: resetLabel
                objectName: "editMenuBarReset"
                anchors.right: doneButton.left
                anchors.rightMargin: 18
                anchors.verticalCenter: parent.verticalCenter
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

            Rectangle {
                id: doneButton
                objectName: "editMenuBarDone"
                anchors.right: parent.right
                anchors.rightMargin: 22
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(82, doneLabel.implicitWidth + 36)
                height: 28
                radius: height / 2
                color: doneMouse.pressed ? Qt.darker(root.accent, 1.2)
                    : doneMouse.containsMouse ? Qt.lighter(root.accent, 1.12) : root.accent
                Behavior on color { ColorAnimation { duration: theme.animationFast } }

                Text {
                    id: doneLabel
                    anchors.centerIn: parent
                    text: "Done"
                    color: "white"
                    font: root.boldFont("label")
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
