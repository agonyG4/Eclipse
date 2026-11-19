import QtQuick
import QtQuick.Effects
import "components"

// Shown below the bar while the menu bar is edited. Laid out like the macOS
// widget gallery: a sidebar (search, "All Items", then one row per item with
// its coloured app plate), a page of previews on the right grouped under each
// item's name, and a footer with a hint and "Done". An item's own page adds its
// switch and where it sits in the bar. A preview is clicked or dragged up into
// the bar and the item takes that look.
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
    property int maxHeight: 520
    readonly property var store: barController ? barController.statusOrderStore : null
    readonly property var allItems: store ? store.availableItems : []

    // "all" (All Items) or an item key picked in the sidebar.
    property string category: "all"
    property string searchText: ""
    readonly property color accent: theme.shellIconAccent
    readonly property bool light: theme.isLight

    // Panel tint over the glass so the gallery reads on any wallpaper (and
    // where the compositor draws no blur).
    readonly property color panelTint: light ? Qt.rgba(0.96, 0.96, 0.97, 0.62)
                                             : Qt.rgba(0.10, 0.10, 0.12, 0.58)
    readonly property color sidebarTint: light ? Qt.rgba(0, 0, 0, 0.035)
                                               : Qt.rgba(0, 0, 0, 0.16)
    readonly property color hairline: light ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.09)
    readonly property color rowHover: light ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color rowSelected: light ? Qt.rgba(0, 0, 0, 0.09) : Qt.rgba(1, 1, 1, 0.12)
    readonly property color fieldFill: light ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.08)
    // Preview cards are opaque like widgets so they read on the panel.
    readonly property color cardFill: light ? "#ffffff" : "#2a2a2e"
    readonly property color cardStroke: light ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color textPrimary: theme.shellTextActive
    readonly property color textSecondary: theme.shellTextSecondary
    readonly property color textTertiary: theme.shellTextDim

    readonly property bool itemPage: root.category !== "all" && root.searchText.trim() === ""
    readonly property var currentItem: {
        for (const item of root.allItems) {
            if (item.key === root.category)
                return item
        }
        return null
    }
    readonly property var groupOrder: ["Connectivity", "Sound", "Time", "Other"]

    function itemTitle(item) {
        return item.title !== "" ? item.title : item.key
    }

    function groupOf(item) {
        return item.group && item.group !== "" ? item.group : "Other"
    }

    // Items sorted by purpose, so the sidebar and pages share one order.
    readonly property var orderedItems: {
        const result = []
        for (const name of root.groupOrder) {
            for (const item of root.allItems) {
                if (root.groupOf(item) === name)
                    result.push(item)
            }
        }
        return result
    }

    // The app plate's colour, like the coloured icons of macOS's gallery.
    function plateColor(key) {
        switch (key) {
        case "all": return "#8e8e93"
        case "builtin:bluetooth": return "#0a84ff"
        case "builtin:network": return "#30b158"
        case "builtin:volume": return "#ff375f"
        case "builtin:clock": return "#ffffff"
        default: return "#636366"
        }
    }

    // What an item shows for one of its variants, in the preview and caption.
    function sampleText(key, variant) {
        if (key === "builtin:clock")
            return variant === "time" ? Qt.formatDateTime(new Date(), "HH:mm")
                                      : Qt.formatDateTime(new Date(), "ddd d MMM  HH:mm")
        if (key === "builtin:volume")
            return variant === "value" ? "60%" : ""
        if (key === "builtin:network")
            return variant === "name" ? "Wi-Fi" : ""
        return ""
    }

    function describe(key, variant) {
        switch (key + "/" + variant) {
        case "builtin:clock/full": return "The day, the date and the time."
        case "builtin:clock/time": return "Only the time, nothing else."
        case "builtin:volume/icon": return "The speaker icon."
        case "builtin:volume/value": return "The speaker icon and the volume level."
        case "builtin:network/icon": return "The connection icon."
        case "builtin:network/name": return "The icon and the network name."
        default: return "Its status icon in the menu bar."
        }
    }

    function about(key) {
        switch (key) {
        case "builtin:network": return "Wi-Fi and Ethernet status."
        case "builtin:bluetooth": return "Bluetooth power and connected devices."
        case "builtin:volume": return "Output volume and mute."
        case "builtin:clock": return "The date and the time."
        default: return ""
        }
    }

    function weighted(role, weight) {
        const font = theme.typography.font(role)
        font.weight = weight
        return font
    }

    function previewsOf(item) {
        const several = item.variants && item.variants.length > 1
        const options = several ? item.variants : [{ "id": "", "label": "" }]
        return options.map(option => ({
            "key": item.key, "title": root.itemTitle(item),
            "label": several && option.label ? option.label : root.itemTitle(item),
            "icon": item.icon, "glyph": item.glyph,
            "inBar": item.inBar, "removable": item.removable,
            "optionId": option.id,
            "current": option.id === "" || item.variant === option.id
        }))
    }

    // One section per item, titled with its name like an app in macOS's
    // gallery; an item's own page has just its looks.
    readonly property var sections: {
        const needle = root.searchText.trim().toLowerCase()
        if (root.itemPage)
            return root.currentItem
                ? [{ "key": root.currentItem.key, "title": "Appearance",
                     "previews": root.previewsOf(root.currentItem) }] : []
        const result = []
        for (const item of root.orderedItems) {
            if (needle !== "" && root.itemTitle(item).toLowerCase().indexOf(needle) < 0)
                continue
            result.push({ "key": item.key, "title": root.itemTitle(item),
                          "previews": root.previewsOf(item) })
        }
        return result
    }
    readonly property int previewCount: {
        let n = 0
        for (const section of root.sections)
            n += section.previews.length
        return n
    }

    readonly property var sidebarModel: {
        const rows = [{ "key": "all", "title": "All Items", "icon": "", "glyph": "󰕮" }]
        for (const item of root.orderedItems)
            rows.push({ "key": item.key, "title": root.itemTitle(item),
                        "icon": item.icon, "glyph": item.glyph })
        return rows
    }
    property Item selectedRow: null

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

    readonly property int sidebarWidth: 216
    readonly property int footerHeight: 54
    readonly property int cellWidth: 176
    readonly property int previewHeight: 78
    readonly property int pageMargin: 26
    readonly property var easeOut: Easing.OutCubic

    implicitWidth: 860
    implicitHeight: Math.min(root.maxHeight, 500)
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
    onCategoryChanged: pageEnter.restart()
    onSearchTextChanged: pageEnter.restart()

    // A coloured rounded-square plate with the item's glyph, like an app icon.
    component AppPlate: Rectangle {
        id: plate
        property string itemKey: ""
        property string icon: ""
        property string glyph: ""
        property int plateSize: 24
        readonly property bool whitePlate: itemKey === "builtin:clock"
        readonly property bool imageIcon: icon.indexOf("image://") === 0
            || icon.indexOf("file://") === 0 || icon.indexOf("/") === 0
        width: plateSize
        height: plateSize
        radius: Math.round(plateSize * 0.27)
        color: imageIcon ? "transparent" : root.plateColor(itemKey)
        border.width: whitePlate ? 1 : 0
        border.color: Qt.rgba(0, 0, 0, 0.12)

        // Soft top sheen, as on macOS app icons.
        Rectangle {
            visible: !plate.imageIcon
            anchors.fill: parent
            radius: parent.radius
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, plate.whitePlate ? 0 : 0.22) }
                GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) }
            }
        }
        EditItemIcon {
            anchors.centerIn: parent
            icon: plate.icon
            glyph: plate.glyph
            size: plate.imageIcon ? plate.plateSize : Math.round(plate.plateSize * 0.6)
            tint: plate.whitePlate ? "#1c1c1e" : "#ffffff"
        }
    }

    Item {
        id: body
        width: root.width
        height: root.height

        // Panel tint, clipped to the card's corners.
        Rectangle {
            anchors.fill: parent
            radius: root.radius
            topLeftRadius: root.topLeftRadius
            topRightRadius: root.topRightRadius
            color: root.panelTint
        }

        // ── Sidebar ──────────────────────────────────────────────────────────
        Item {
            id: sidebar
            objectName: "editMenuBarSidebar"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: footer.top
            width: root.sidebarWidth

            Rectangle {
                anchors.fill: parent
                topLeftRadius: root.topLeftRadius
                color: root.sidebarTint
            }

            Rectangle {
                id: searchBox
                objectName: "editMenuBarSearchBox"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                anchors.topMargin: 16
                height: 30
                radius: 8
                color: root.fieldFill
                border.width: searchInput.activeFocus ? 2 : 0
                border.color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.6)

                Text {
                    id: searchGlyph
                    anchors.left: parent.left
                    anchors.leftMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    text: "󰍉"
                    color: root.textTertiary
                    font { family: theme.iconFontFamily; pixelSize: 15 }
                }

                TextInput {
                    id: searchInput
                    objectName: "editMenuBarSearch"
                    anchors.left: searchGlyph.right
                    anchors.leftMargin: 6
                    anchors.right: parent.right
                    anchors.rightMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    clip: true
                    color: root.textPrimary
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
                        color: root.textTertiary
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
                anchors.topMargin: 12
                anchors.bottom: parent.bottom
                clip: true
                contentWidth: width
                contentHeight: rowColumn.height + 12
                boundsBehavior: Flickable.StopAtBounds

                // One highlight that glides to the selected row.
                Rectangle {
                    id: selector
                    x: rowColumn.x
                    width: rowColumn.width
                    height: 34
                    radius: 8
                    visible: !!root.selectedRow && root.searchText.trim() === ""
                    y: root.selectedRow ? rowColumn.y + root.selectedRow.y : 0
                    color: root.rowSelected
                    Behavior on y { NumberAnimation { duration: theme.animationNormal; easing.type: root.easeOut } }
                }

                Column {
                    id: rowColumn
                    x: 10
                    width: sidebarList.width - 20
                    spacing: 2

                    Repeater {
                        model: root.sidebarModel

                        delegate: Item {
                            id: row
                            required property var modelData
                            required property int index
                            objectName: "editMenuBarSidebarRow"
                            readonly property bool selected: root.category === modelData.key
                            width: rowColumn.width
                            // A little air after "All Items", as macOS does.
                            height: 34 + (index === 0 ? 6 : 0)

                            Binding {
                                target: root
                                property: "selectedRow"
                                value: row
                                when: row.selected
                            }

                            Rectangle {
                                width: parent.width
                                height: 34
                                radius: 8
                                color: rowMouse.containsMouse && !row.selected ? root.rowHover : "transparent"
                            }

                            AppPlate {
                                id: rowPlate
                                x: 8
                                y: (34 - height) / 2
                                plateSize: 22
                                itemKey: row.modelData.key
                                icon: row.modelData.icon
                                glyph: row.modelData.glyph
                            }
                            Text {
                                anchors.left: rowPlate.right
                                anchors.leftMargin: 10
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                y: (34 - height) / 2
                                elide: Text.ElideRight
                                text: row.modelData.title
                                color: root.textPrimary
                                font: theme.typography.font("label")
                                renderType: Text.NativeRendering
                            }
                            MouseArea {
                                id: rowMouse
                                width: parent.width
                                height: 34
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    searchInput.text = ""
                                    root.category = row.modelData.key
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
            color: root.hairline
        }

        // ── Page ─────────────────────────────────────────────────────────────
        Flickable {
            id: gridView
            objectName: "editMenuBarGrid"
            anchors.left: divider.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: footer.top
            clip: true
            contentWidth: width
            contentHeight: page.height + 40
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height && !ghost.active

            Column {
                id: page
                x: root.pageMargin
                y: 20 + pageShift
                width: gridView.width - root.pageMargin * 2
                spacing: 18
                property real pageShift: 0

                ParallelAnimation {
                    id: pageEnter
                    NumberAnimation { target: page; property: "opacity"; from: 0; to: 1
                                      duration: theme.animationNormal; easing.type: root.easeOut }
                    NumberAnimation { target: page; property: "pageShift"; from: 8; to: 0
                                      duration: theme.animationPopover; easing.type: root.easeOut }
                }

                // The item's header: its plate, name, and its switch.
                Item {
                    id: hero
                    objectName: "editMenuBarHero"
                    visible: root.itemPage && !!root.currentItem
                    width: page.width
                    height: visible ? 60 : 0

                    AppPlate {
                        id: heroPlate
                        anchors.verticalCenter: parent.verticalCenter
                        plateSize: 52
                        itemKey: root.currentItem ? root.currentItem.key : ""
                        icon: root.currentItem ? root.currentItem.icon : ""
                        glyph: root.currentItem ? root.currentItem.glyph : ""
                    }
                    Column {
                        anchors.left: heroPlate.right
                        anchors.leftMargin: 14
                        anchors.right: heroSwitch.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: root.currentItem ? root.itemTitle(root.currentItem) : ""
                            color: root.textPrimary
                            font: root.weighted("title", Font.DemiBold)
                            renderType: Text.NativeRendering
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: root.currentItem ? root.about(root.currentItem.key) : ""
                            color: root.textSecondary
                            font: theme.typography.font("caption")
                            renderType: Text.NativeRendering
                        }
                    }

                    Row {
                        id: heroSwitch
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10
                        readonly property bool on: !!root.currentItem && root.currentItem.inBar
                        readonly property bool locked: !!root.currentItem && !root.currentItem.removable

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: heroSwitch.locked ? "Always in Menu Bar" : "Show in Menu Bar"
                            color: root.textSecondary
                            font: theme.typography.font("caption")
                            renderType: Text.NativeRendering
                        }

                        Rectangle {
                            id: track
                            objectName: "editMenuBarSwitch"
                            anchors.verticalCenter: parent.verticalCenter
                            width: 38
                            height: 22
                            radius: 11
                            color: heroSwitch.on ? root.accent
                                                 : (root.light ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.16))
                            opacity: heroSwitch.locked ? 0.5 : 1
                            Behavior on color { ColorAnimation { duration: theme.animationFast } }

                            Rectangle {
                                y: 2
                                x: heroSwitch.on ? parent.width - width - 2 : 2
                                width: 18
                                height: 18
                                radius: 9
                                color: "white"
                                Behavior on x { NumberAnimation { duration: theme.animationFast; easing.type: root.easeOut } }
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -4
                                enabled: !heroSwitch.locked
                                cursorShape: Qt.PointingHandCursor
                                onClicked: if (root.store && root.currentItem)
                                    root.store.setHidden(root.currentItem.key, root.currentItem.inBar)
                            }
                        }
                    }
                }

                Rectangle {
                    visible: hero.visible
                    width: page.width
                    height: 1
                    color: root.hairline
                }

                // Sections of previews.
                Repeater {
                    model: root.sections

                    delegate: Column {
                        id: section
                        required property var modelData
                        required property int index
                        objectName: "editMenuBarSection"
                        width: page.width
                        spacing: 12

                        // Hairline between sections, as in macOS's gallery.
                        Rectangle {
                            visible: section.index > 0
                            width: parent.width
                            height: 1
                            color: root.hairline
                        }

                        Text {
                            width: parent.width
                            text: section.modelData.title
                            color: root.textSecondary
                            font: root.weighted("label", Font.DemiBold)
                            renderType: Text.NativeRendering
                        }

                        Flow {
                            width: parent.width
                            spacing: 8

                            Repeater {
                                model: section.modelData.previews

                                delegate: Item {
                                    id: tile
                                    required property var modelData
                                    required property int index
                                    objectName: "editMenuBarTile"
                                    readonly property string itemKey: modelData.key
                                    readonly property string optionId: modelData.optionId
                                    readonly property bool inBar: modelData.inBar
                                    readonly property bool removable: modelData.removable
                                    readonly property bool inUse: modelData.inBar && modelData.current
                                    readonly property string sample: root.sampleText(modelData.key, modelData.optionId)
                                    width: root.cellWidth
                                    height: previewSlot.height + 6 + caption.height
                                    opacity: 0
                                    scale: 0.96

                                    // Cards settle in one after another.
                                    SequentialAnimation {
                                        running: true
                                        PauseAnimation { duration: Math.min(tile.index, 6) * 30 }
                                        ParallelAnimation {
                                            NumberAnimation { target: tile; property: "opacity"; to: 1
                                                              duration: theme.animationNormal; easing.type: root.easeOut }
                                            NumberAnimation { target: tile; property: "scale"; to: 1
                                                              duration: theme.animationPopover; easing.type: root.easeOut }
                                        }
                                    }

                                    MouseArea {
                                        id: tileMouse
                                        objectName: "editMenuBarTileMouse"
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        preventStealing: !tile.inBar
                                        cursorShape: tile.inBar ? Qt.ArrowCursor : Qt.OpenHandCursor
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
                                                ghost.begin(tile.modelData, tile.sample,
                                                    previewCard.mapToItem(root, previewCard.width / 2,
                                                                          previewCard.height / 2))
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

                                    // The preview: the item as the bar shows it, on a
                                    // widget-like card.
                                    Item {
                                        id: previewSlot
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        height: root.previewHeight + 20

                                        RectangularShadow {
                                            anchors.fill: previewCard
                                            radius: previewCard.radius
                                            offset.y: tileMouse.containsMouse ? 4 : 2
                                            blur: tileMouse.containsMouse ? 16 : 10
                                            spread: 0
                                            color: Qt.rgba(0, 0, 0, root.light ? 0.16 : 0.40)
                                            scale: previewCard.scale
                                            Behavior on blur { NumberAnimation { duration: theme.animationFast } }
                                        }

                                        Rectangle {
                                            id: previewCard
                                            objectName: "editMenuBarTileSquare"
                                            anchors.centerIn: parent
                                            width: Math.min(root.cellWidth - 4,
                                                            Math.max(root.previewHeight + 8, previewRow.implicitWidth + 36))
                                            height: root.previewHeight
                                            radius: 20
                                            color: root.cardFill
                                            border.width: tile.inUse ? 2 : 1
                                            border.color: tile.inUse ? root.accent : root.cardStroke
                                            scale: tileMouse.pressed ? 0.97 : tileMouse.containsMouse ? 1.03 : 1
                                            Behavior on scale { NumberAnimation { duration: theme.animationFast; easing.type: root.easeOut } }
                                            Behavior on border.color { ColorAnimation { duration: theme.animationFast } }

                                            Row {
                                                id: previewRow
                                                anchors.centerIn: parent
                                                spacing: 7
                                                opacity: ghost.active && ghost.itemKey === tile.itemKey ? 0.35 : 1

                                                EditItemIcon {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    icon: tile.modelData.icon
                                                    glyph: tile.modelData.glyph
                                                    size: 26
                                                    tint: root.light ? "#1c1c1e" : "#ffffff"
                                                }
                                                Text {
                                                    visible: tile.sample !== ""
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: tile.sample
                                                    color: root.light ? "#1c1c1e" : "#ffffff"
                                                    font: root.weighted("label", Font.Medium)
                                                    renderType: Text.NativeRendering
                                                }
                                            }

                                            // "In Menu Bar": a blue check on the card's corner.
                                            Rectangle {
                                                objectName: "editMenuBarTileCheck"
                                                visible: opacity > 0.01
                                                opacity: tile.inUse ? 1 : 0
                                                scale: tile.inUse ? 1 : 0.4
                                                x: parent.width - width + 5
                                                y: parent.height - height + 5
                                                width: 20
                                                height: 20
                                                radius: 10
                                                color: root.accent
                                                border.width: 2
                                                border.color: root.light ? "white" : "#1c1c1e"
                                                Behavior on opacity { NumberAnimation { duration: theme.animationFast } }
                                                Behavior on scale { NumberAnimation { duration: theme.animationFast; easing.type: Easing.OutBack } }
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: "✓"
                                                    color: "white"
                                                    font { pixelSize: 11; bold: true }
                                                }
                                            }

                                            // Hover affordance: "+" adds, "−" removes a
                                            // removable item that is in the bar.
                                            Rectangle {
                                                objectName: "editMenuBarTileAction"
                                                readonly property bool adds: !tile.inUse
                                                readonly property bool shown: tileMouse.containsMouse && !ghost.active
                                                    && (adds || tile.removable)
                                                visible: opacity > 0.01
                                                opacity: shown ? 1 : 0
                                                scale: shown ? 1 : 0.5
                                                x: -7
                                                y: -7
                                                width: 22
                                                height: 22
                                                radius: 11
                                                color: adds ? "#34c759" : (root.light ? "#8e8e93" : "#636366")
                                                border.width: 2
                                                border.color: root.light ? "white" : "#1c1c1e"
                                                Behavior on opacity { NumberAnimation { duration: theme.animationQuick } }
                                                Behavior on scale { NumberAnimation { duration: theme.animationFast; easing.type: Easing.OutBack } }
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

                                    Column {
                                        id: caption
                                        anchors.top: previewSlot.bottom
                                        anchors.topMargin: 6
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 2

                                        Text {
                                            objectName: "editMenuBarTileName"
                                            width: parent.width
                                            horizontalAlignment: Text.AlignHCenter
                                            elide: Text.ElideRight
                                            text: tile.modelData.label
                                            color: root.textPrimary
                                            font: root.weighted("caption", Font.DemiBold)
                                            renderType: Text.NativeRendering
                                        }
                                        Text {
                                            objectName: "editMenuBarTileDescription"
                                            width: parent.width
                                            horizontalAlignment: Text.AlignHCenter
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                            text: root.describe(tile.itemKey, tile.optionId)
                                            color: root.textSecondary
                                            font: theme.typography.font("caption")
                                            lineHeight: 1.1
                                            renderType: Text.NativeRendering
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Where the item sits in the bar.
                Column {
                    id: positionBlock
                    objectName: "editMenuBarPosition"
                    visible: root.itemPage && !!root.currentItem && root.currentItem.inBar
                    width: page.width
                    height: visible ? implicitHeight : 0
                    spacing: 12

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: root.hairline
                    }

                    Text {
                        text: "Position"
                        color: root.textSecondary
                        font: root.weighted("label", Font.DemiBold)
                        renderType: Text.NativeRendering
                    }

                    // A segmented "‹ Move Left | Move Right ›" control.
                    Rectangle {
                        width: segments.width + 4
                        height: 30
                        radius: 8
                        color: root.fieldFill

                        Row {
                            id: segments
                            x: 2
                            anchors.verticalCenter: parent.verticalCenter

                            Repeater {
                                model: [
                                    { "delta": -1, "label": "‹  Move Left", "flag": "canMoveBack" },
                                    { "delta": 1, "label": "Move Right  ›", "flag": "canMoveForward" }
                                ]

                                delegate: Rectangle {
                                    id: moveButton
                                    required property var modelData
                                    objectName: "editMenuBarMove"
                                    readonly property bool allowed: !!root.currentItem && root.currentItem[modelData.flag] === true
                                    width: moveLabel.implicitWidth + 28
                                    height: 26
                                    radius: 6
                                    color: moveMouse.pressed && allowed ? root.rowSelected
                                        : moveMouse.containsMouse && allowed ? root.cardFill : "transparent"
                                    Behavior on color { ColorAnimation { duration: theme.animationFast } }

                                    Text {
                                        id: moveLabel
                                        anchors.centerIn: parent
                                        text: moveButton.modelData.label
                                        color: root.textPrimary
                                        opacity: moveButton.allowed ? 1 : 0.35
                                        font: theme.typography.font("label")
                                        renderType: Text.NativeRendering
                                    }
                                    MouseArea {
                                        id: moveMouse
                                        anchors.fill: parent
                                        enabled: moveButton.allowed
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.store.moveItem(root.currentItem.key, moveButton.modelData.delta)
                                    }
                                }
                            }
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
            visible: root.previewCount === 0
            text: root.searchText !== "" ? "No Results" : "Nothing Here"
            color: root.textTertiary
            font: root.weighted("title", Font.DemiBold)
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
                color: root.hairline
            }

            Text {
                id: hint
                objectName: "editMenuBarHint"
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.right: resetButton.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                text: "Drag an item to place it in the menu bar…"
                color: root.textPrimary
                font: root.weighted("label", Font.DemiBold)
                renderType: Text.NativeRendering
            }

            Rectangle {
                id: resetButton
                objectName: "editMenuBarReset"
                anchors.right: doneButton.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                width: resetLabel.implicitWidth + 26
                height: 28
                radius: 7
                color: resetMouse.pressed ? root.rowSelected
                    : resetMouse.containsMouse ? root.fieldFill : "transparent"
                Behavior on color { ColorAnimation { duration: theme.animationFast } }

                Text {
                    id: resetLabel
                    anchors.centerIn: parent
                    text: "Reset to Default"
                    color: root.textSecondary
                    font: theme.typography.font("label")
                    renderType: Text.NativeRendering
                }
                MouseArea {
                    id: resetMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: if (root.store) root.store.resetToDefault()
                }
            }

            Rectangle {
                id: doneButton
                objectName: "editMenuBarDone"
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(76, doneLabel.implicitWidth + 32)
                height: 28
                radius: 7
                color: doneMouse.pressed ? Qt.darker(root.accent, 1.15)
                    : doneMouse.containsMouse ? Qt.lighter(root.accent, 1.08) : root.accent
                Behavior on color { ColorAnimation { duration: theme.animationFast } }

                Text {
                    id: doneLabel
                    anchors.centerIn: parent
                    text: "Done"
                    color: "white"
                    font: root.weighted("label", Font.DemiBold)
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

    // Floating copy of the dragged preview. The overlay holds the pointer
    // during the press, so the ghost follows it across the whole output.
    Item {
        id: ghost
        objectName: "editMenuBarDragGhost"
        parent: root.ghostHost ? root.ghostHost : root
        z: 100
        width: ghostCard.width
        height: ghostCard.height
        visible: active || returning
        property bool active: false
        property bool returning: false
        property string itemKey: ""
        property string sample: ""
        property point home: Qt.point(0, 0)
        property var info: ({ icon: "", glyph: "" })
        opacity: 0.95
        scale: 1.06
        transformOrigin: Item.Center

        function toHost(sceneX, sceneY) {
            const host = root.ghostHost ? root.ghostHost : root
            return host.mapFromItem(null, sceneX, sceneY)
        }

        function begin(info, sample, homeInRoot) {
            flight.stop()
            ghost.info = info
            ghost.itemKey = info.key
            ghost.sample = sample
            const host = root.ghostHost ? root.ghostHost : root
            home = root.mapToItem(host, homeInRoot.x, homeInRoot.y)
            returning = false
            opacity = 0.95
            scale = 1.06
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

        RectangularShadow {
            anchors.fill: ghostCard
            radius: ghostCard.radius
            offset.y: 8
            blur: 24
            color: Qt.rgba(0, 0, 0, 0.35)
        }

        Rectangle {
            id: ghostCard
            width: Math.max(root.previewHeight + 8, ghostRow.implicitWidth + 36)
            height: root.previewHeight
            radius: 20
            color: root.cardFill
            border.width: 1
            border.color: root.cardStroke

            Row {
                id: ghostRow
                anchors.centerIn: parent
                spacing: 7
                EditItemIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: ghost.info.icon
                    glyph: ghost.info.glyph
                    size: 26
                    tint: root.light ? "#1c1c1e" : "#ffffff"
                }
                Text {
                    visible: ghost.sample !== ""
                    anchors.verticalCenter: parent.verticalCenter
                    text: ghost.sample
                    color: root.light ? "#1c1c1e" : "#ffffff"
                    font: root.weighted("label", Font.Medium)
                    renderType: Text.NativeRendering
                }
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
