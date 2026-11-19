import QtQuick
import QtQuick.Effects
import Astrea.Shared as Shared
import "components"

// Shown below the bar while the menu bar is edited. Laid out like the macOS
// widget gallery: a sidebar (search, "All Items", then one row per item with
// its coloured app plate), a page of previews grouped under each item's name,
// and a footer with a hint and "Done".
//
// Everything is direct manipulation, as on macOS: a preview is dragged up into
// the bar to add the item in that look (and where it is dropped), and a bar
// item is pulled down out of the bar to remove it. The bar reports that pull
// through the store and this gallery draws it, since the bar's own surface is
// only as tall as the bar. Clicking a look of an item that is already in the
// bar switches to it; clicking anything else only shows how to add it.
PopupCard {
    id: root
    objectName: "editMenuBarGallery"

    ShellBarTheme { id: theme }

    property var barController: null
    property var popupController: null
    // The overlay's output key and a window-sized item the drag ghosts float in
    // (they must not be clipped or faded with the card).
    property string outputKey: ""
    property Item ghostHost: null
    property var clockService: null
    property int maxHeight: 520
    readonly property var store: barController ? barController.statusOrderStore : null
    readonly property var allItems: store ? store.availableItems : []

    // "all" (All Items) or an item key picked in the sidebar.
    property string category: "all"
    property string searchText: ""

    // ── Look: the shell material (SDK) with a few gallery-specific layers ──
    readonly property var material: theme.material
    readonly property bool light: theme.isLight
    readonly property color accent: material.iconAccent
    // Frosted/transparent shells give the card little fill; the gallery is a
    // large reading surface, so it adds a tint of its own over the blur.
    readonly property color panelTint: material.isDefault ? "transparent"
        : light ? Qt.rgba(0.97, 0.97, 0.98, 0.55) : Qt.rgba(0.08, 0.08, 0.10, 0.52)
    readonly property color sidebarTint: light ? Qt.rgba(0, 0, 0, 0.03) : Qt.rgba(0, 0, 0, 0.14)
    readonly property color hairline: material.separator
    readonly property color rowHover: material.hover
    readonly property color rowSelected: light ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.11)
    readonly property color fieldFill: light ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.07)
    // Preview cards are opaque like widgets so they read on the panel.
    readonly property color cardFill: light ? "#ffffff" : "#2b2b30"
    readonly property color cardStroke: light ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.07)
    readonly property color previewInk: light ? "#1d1d1f" : "#f5f5f7"
    readonly property color textPrimary: material.textMain
    readonly property color textSecondary: material.textSecondary
    readonly property color textTertiary: material.textDim
    readonly property real cardRadiusLarge: Math.round(material.tileRadius * 1.5)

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

    function infoFor(key) {
        for (const item of root.allItems) {
            if (item.key === key)
                return item
        }
        return { "key": key, "icon": "", "glyph": "", "title": key }
    }

    // The look in use for `key` (re-read when a look changes).
    function variantFor(key) {
        if (!root.store)
            return ""
        const chosen = root.store.variants
        return chosen && chosen[key] !== undefined ? chosen[key] : root.store.variantOf(key)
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
        const rows = [{ "key": "all", "title": "All Items", "icon": "", "glyph": "󰕮", "inBar": false }]
        for (const item of root.orderedItems)
            rows.push({ "key": item.key, "title": root.itemTitle(item),
                        "icon": item.icon, "glyph": item.glyph, "inBar": item.inBar })
        return rows
    }
    property Item selectedRow: null

    // Drag-to-bar state (readable by tests).
    readonly property bool dragActive: ghost.active
    readonly property string dragKey: ghost.itemKey
    // The gallery drag is over this output's bar.
    readonly property bool dropOverBar: ghost.active && !!root.store && root.store.dropActive
        && root.store.dropOutput === root.outputKey
    // A bar item is being pulled out of this output's bar.
    readonly property bool pullingOut: !!root.store && root.store.outboundKey !== ""
        && root.store.outboundOutput === root.outputKey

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

    // Switches an item that is already in the bar to another of its looks.
    function chooseLook(preview) {
        if (root.store && preview.inBar && preview.optionId !== "" && !preview.current)
            root.store.setVariant(preview.key, preview.optionId)
    }

    // Draws attention to the footer's instruction (a click where a drag is
    // expected).
    function teachDrag() {
        hintPulse.restart()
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
                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, plate.whitePlate ? 0 : 0.24) }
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

    // Text in the shell's type scale (SDK typography, topbar surface).
    component GalleryText: Shared.TypographyText {
        typography: theme.typography
        color: root.textPrimary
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
                border.width: 0

                // Focus ring drawn outside the field, like macOS.
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: parent.radius + 3
                    color: "transparent"
                    border.width: 3
                    border.color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.5)
                    opacity: searchInput.activeFocus ? 1 : 0
                    scale: searchInput.activeFocus ? 1 : 1.04
                    Behavior on opacity { NumberAnimation { duration: 160; easing.type: root.easeOut } }
                    Behavior on scale { NumberAnimation { duration: 200; easing.type: root.easeOut } }
                }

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
                    anchors.right: clearSearch.left
                    anchors.rightMargin: 4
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

                    GalleryText {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        visible: searchInput.text === "" && !searchInput.preeditText
                        typographyRole: "label"
                        text: "Search Items"
                        color: root.textTertiary
                    }
                }

                // Clear button, shown once something is typed.
                Rectangle {
                    id: clearSearch
                    anchors.right: parent.right
                    anchors.rightMargin: 7
                    anchors.verticalCenter: parent.verticalCenter
                    width: 15
                    height: 15
                    radius: 7.5
                    color: root.textTertiary
                    opacity: searchInput.text !== "" ? 0.8 : 0
                    scale: searchInput.text !== "" ? 1 : 0.5
                    visible: opacity > 0.01
                    Behavior on opacity { NumberAnimation { duration: 140 } }
                    Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
                    Text {
                        anchors.centerIn: parent
                        text: "✕"
                        color: root.light ? "white" : "#1c1c1e"
                        font { pixelSize: 8; bold: true }
                    }
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -4
                        cursorShape: Qt.PointingHandCursor
                        onClicked: searchInput.text = ""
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
                    opacity: !!root.selectedRow && root.searchText.trim() === "" ? 1 : 0
                    y: root.selectedRow ? rowColumn.y + root.selectedRow.y : 0
                    color: root.rowSelected
                    Behavior on y { SpringAnimation { spring: 4.5; damping: 0.38; epsilon: 0.2 } }
                    Behavior on opacity { NumberAnimation { duration: 140 } }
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
                                color: root.rowHover
                                opacity: rowMouse.containsMouse && !row.selected ? 1 : 0
                                Behavior on opacity { NumberAnimation { duration: 120 } }
                            }

                            AppPlate {
                                id: rowPlate
                                x: 8
                                y: (34 - height) / 2
                                plateSize: 22
                                itemKey: row.modelData.key
                                icon: row.modelData.icon
                                glyph: row.modelData.glyph
                                scale: rowMouse.pressed ? 0.9 : 1
                                Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutBack } }
                            }
                            GalleryText {
                                anchors.left: rowPlate.right
                                anchors.leftMargin: 10
                                anchors.right: inBarDot.left
                                anchors.rightMargin: 6
                                y: (34 - height) / 2
                                elide: Text.ElideRight
                                typographyRole: "label"
                                text: row.modelData.title
                            }
                            // Accent dot: the item is in the menu bar.
                            Rectangle {
                                id: inBarDot
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                y: (34 - height) / 2
                                width: 6
                                height: 6
                                radius: 3
                                color: root.accent
                                opacity: row.modelData.inBar ? 0.9 : 0
                                scale: row.modelData.inBar ? 1 : 0.2
                                Behavior on opacity { NumberAnimation { duration: 180 } }
                                Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutBack } }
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
            boundsBehavior: Flickable.DragOverBounds
            interactive: contentHeight > height && !ghost.active
            flickDeceleration: 2600
            maximumFlickVelocity: 3200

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
                                      duration: 200; easing.type: root.easeOut }
                    NumberAnimation { target: page; property: "pageShift"; from: 10; to: 0
                                      duration: 320; easing.type: Easing.OutQuint }
                }

                // The item's header: its plate, name, and whether it is in the bar.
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
                        anchors.right: statusChip.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        GalleryText {
                            width: parent.width
                            elide: Text.ElideRight
                            typographyRole: "title"
                            text: root.currentItem ? root.itemTitle(root.currentItem) : ""
                        }
                        GalleryText {
                            width: parent.width
                            elide: Text.ElideRight
                            typographyRole: "caption"
                            text: root.currentItem ? root.about(root.currentItem.key) : ""
                            color: root.textSecondary
                        }
                    }

                    // Where the item is: in the bar, or how to get it there.
                    Rectangle {
                        id: statusChip
                        objectName: "editMenuBarStatus"
                        readonly property bool on: !!root.currentItem && root.currentItem.inBar
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: chipRow.implicitWidth + 22
                        height: 26
                        radius: 13
                        color: on ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.16)
                                  : root.fieldFill
                        Behavior on color { ColorAnimation { duration: 200 } }
                        Behavior on width { NumberAnimation { duration: 240; easing.type: root.easeOut } }

                        Row {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 6
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 6
                                height: 6
                                radius: 3
                                color: statusChip.on ? root.accent : root.textTertiary
                            }
                            GalleryText {
                                anchors.verticalCenter: parent.verticalCenter
                                typographyRole: "caption"
                                text: statusChip.on ? "In Menu Bar" : "Not in Menu Bar"
                                color: statusChip.on ? root.accent : root.textSecondary
                                font.weight: Font.DemiBold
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

                        GalleryText {
                            width: parent.width
                            typographyRole: "label"
                            text: section.modelData.title
                            color: root.textSecondary
                            font.weight: Font.DemiBold
                        }

                        Flow {
                            width: parent.width
                            spacing: 8
                            move: Transition {
                                NumberAnimation { properties: "x,y"; duration: 260; easing.type: root.easeOut }
                            }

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
                                    readonly property bool lifted: ghost.active && ghost.itemKey === tile.itemKey
                                        && ghost.optionId === tile.optionId
                                    width: root.cellWidth
                                    height: previewSlot.height + 6 + caption.height
                                    opacity: 0
                                    scale: 0.96

                                    // Cards settle in one after another.
                                    SequentialAnimation {
                                        running: true
                                        PauseAnimation { duration: Math.min(tile.index + section.index, 8) * 26 }
                                        ParallelAnimation {
                                            NumberAnimation { target: tile; property: "opacity"; to: 1
                                                              duration: 220; easing.type: root.easeOut }
                                            NumberAnimation { target: tile; property: "scale"; to: 1
                                                              duration: 360; easing.type: Easing.OutBack; easing.overshoot: 1.2 }
                                        }
                                    }

                                    MouseArea {
                                        id: tileMouse
                                        objectName: "editMenuBarTileMouse"
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        preventStealing: true
                                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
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
                                            if (!pressed || !root.store)
                                                return
                                            if (!dragged) {
                                                if (Math.hypot(mouse.x - pressPoint.x, mouse.y - pressPoint.y) < 6)
                                                    return
                                                dragged = true
                                                wasDragged = true
                                                const grab = tileMouse.mapToItem(previewCard, mouse.x, mouse.y)
                                                ghost.begin(tile.modelData,
                                                    previewCard.mapToItem(root, 0, 0),
                                                    previewCard.width, previewCard.height,
                                                    Qt.point(grab.x, grab.y))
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
                                                ghost.dropIn(target.indicatorX)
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
                                        onClicked: {
                                            if (wasDragged)
                                                return
                                            if (tile.inBar && !tile.modelData.current) {
                                                root.chooseLook(tile.modelData)
                                            } else if (!tile.inBar) {
                                                nudge.restart()
                                                root.teachDrag()
                                            }
                                        }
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
                                            offset.y: tileMouse.containsMouse ? 6 : 2
                                            blur: tileMouse.containsMouse ? 20 : 10
                                            spread: 0
                                            color: Qt.rgba(0, 0, 0, root.light ? 0.14 : 0.42)
                                            scale: previewCard.scale
                                            rotation: previewCard.rotation
                                            opacity: previewCard.opacity
                                            Behavior on blur { NumberAnimation { duration: 200; easing.type: root.easeOut } }
                                            Behavior on offset.y { NumberAnimation { duration: 200; easing.type: root.easeOut } }
                                        }

                                        Rectangle {
                                            id: previewCard
                                            objectName: "editMenuBarTileSquare"
                                            anchors.centerIn: parent
                                            width: Math.min(root.cellWidth - 4,
                                                            Math.max(root.previewHeight + 8, previewItem.implicitWidth + 36))
                                            height: root.previewHeight
                                            radius: root.cardRadiusLarge
                                            color: root.cardFill
                                            border.width: 1
                                            border.color: root.cardStroke
                                            // While its ghost is out, the card stays as a faint slot.
                                            opacity: tile.lifted ? 0.35 : 1
                                            scale: tile.lifted ? 0.94
                                                : tileMouse.pressed ? 0.97
                                                : tileMouse.containsMouse ? 1.035 : 1
                                            Behavior on scale { SpringAnimation { spring: 6; damping: 0.45; epsilon: 0.002 } }
                                            Behavior on opacity { NumberAnimation { duration: 160 } }

                                            // The look in use: an accent ring around the card.
                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.margins: -3
                                                radius: parent.radius + 3
                                                color: "transparent"
                                                border.width: 2.5
                                                border.color: root.accent
                                                opacity: tile.inUse ? 1 : 0
                                                scale: tile.inUse ? 1 : 1.06
                                                Behavior on opacity { NumberAnimation { duration: 180 } }
                                                Behavior on scale { NumberAnimation { duration: 260; easing.type: root.easeOut } }
                                            }

                                            MenuBarItemPreview {
                                                id: previewItem
                                                anchors.centerIn: parent
                                                itemKey: tile.modelData.key
                                                icon: tile.modelData.icon
                                                glyph: tile.modelData.glyph
                                                variant: tile.modelData.optionId
                                                iconSize: 26
                                                tint: root.previewInk
                                                clockService: root.clockService
                                            }

                                            // "In Menu Bar": a check badge on the card's corner.
                                            Rectangle {
                                                objectName: "editMenuBarTileCheck"
                                                visible: opacity > 0.01
                                                opacity: tile.inUse ? 1 : 0
                                                scale: tile.inUse ? 1 : 0.3
                                                x: parent.width - width + 6
                                                y: parent.height - height + 6
                                                width: 20
                                                height: 20
                                                radius: 10
                                                color: root.accent
                                                border.width: 2
                                                border.color: root.light ? "white" : "#1c1c1e"
                                                Behavior on opacity { NumberAnimation { duration: 160 } }
                                                Behavior on scale { NumberAnimation { duration: 320; easing.type: Easing.OutBack; easing.overshoot: 2.4 } }
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: "✓"
                                                    color: "white"
                                                    font { pixelSize: 11; bold: true }
                                                }
                                            }

                                            // A click where a drag is expected: a short
                                            // shake, as macOS does for a wrong move.
                                            SequentialAnimation {
                                                id: nudge
                                                NumberAnimation { target: previewCard; property: "rotation"; to: -3; duration: 60; easing.type: Easing.OutQuad }
                                                NumberAnimation { target: previewCard; property: "rotation"; to: 3; duration: 90; easing.type: Easing.InOutQuad }
                                                NumberAnimation { target: previewCard; property: "rotation"; to: -1.5; duration: 80; easing.type: Easing.InOutQuad }
                                                NumberAnimation { target: previewCard; property: "rotation"; to: 0; duration: 90; easing.type: Easing.OutQuad }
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

                                        GalleryText {
                                            objectName: "editMenuBarTileName"
                                            width: parent.width
                                            horizontalAlignment: Text.AlignHCenter
                                            elide: Text.ElideRight
                                            typographyRole: "caption"
                                            text: tile.modelData.label
                                            font.weight: Font.DemiBold
                                        }
                                        GalleryText {
                                            objectName: "editMenuBarTileDescription"
                                            width: parent.width
                                            horizontalAlignment: Text.AlignHCenter
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                            typographyRole: "caption"
                                            text: root.describe(tile.itemKey, tile.optionId)
                                            color: root.textSecondary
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

                    GalleryText {
                        typographyRole: "label"
                        text: "Position"
                        color: root.textSecondary
                        font.weight: Font.DemiBold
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
                                    Behavior on color { ColorAnimation { duration: 120 } }

                                    GalleryText {
                                        id: moveLabel
                                        anchors.centerIn: parent
                                        typographyRole: "label"
                                        text: moveButton.modelData.label
                                        opacity: moveButton.allowed ? 1 : 0.35
                                        Behavior on opacity { NumberAnimation { duration: 160 } }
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

        // Top and bottom fades so cards slide under the page's edges.
        Rectangle {
            x: gridView.x
            y: gridView.y
            width: gridView.width
            height: 14
            opacity: gridView.contentY > 2 ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 160 } }
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(0, 0, 0, root.light ? 0.06 : 0.18) }
                GradientStop { position: 1; color: "transparent" }
            }
        }

        GalleryText {
            objectName: "editMenuBarEmpty"
            x: gridView.x + 12
            y: gridView.y + (gridView.height - height) / 2
            width: gridView.width - 24
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: root.previewCount === 0
            typographyRole: "title"
            text: root.searchText !== "" ? "No Results" : "Nothing Here"
            color: root.textTertiary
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

            // The instruction follows what the pointer is doing.
            readonly property string hintText: root.pullingOut
                    ? (root.store.outboundRemoving ? "Release to remove it from the menu bar"
                                                   : "Pull it down to remove it")
                : root.dropOverBar ? "Release to add it to the menu bar"
                : ghost.active ? "Drag it into the menu bar…"
                : "Drag an item into the menu bar to add it, or out of it to remove it."
            readonly property bool hintActive: root.pullingOut || ghost.active
            property string shownHint: hintText
            onHintTextChanged: hintSwap.restart()

            SequentialAnimation {
                id: hintSwap
                NumberAnimation { target: hint; property: "opacity"; to: 0; duration: 80; easing.type: Easing.InQuad }
                ScriptAction { script: footer.shownHint = footer.hintText }
                NumberAnimation { target: hint; property: "opacity"; to: 1; duration: 140; easing.type: Easing.OutQuad }
            }

            GalleryText {
                id: hint
                objectName: "editMenuBarHint"
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.right: resetButton.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                typographyRole: "label"
                text: footer.shownHint
                font.weight: Font.DemiBold
                color: footer.hintActive || hintPulse.running ? root.accent : root.textPrimary
                Behavior on color { ColorAnimation { duration: 180 } }

                SequentialAnimation {
                    id: hintPulse
                    NumberAnimation { target: hint; property: "scale"; to: 1.04; duration: 110; easing.type: Easing.OutQuad }
                    NumberAnimation { target: hint; property: "scale"; to: 1; duration: 260; easing.type: Easing.OutBack }
                    PauseAnimation { duration: 700 }
                }
                transformOrigin: Item.Left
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
                Behavior on color { ColorAnimation { duration: 120 } }

                GalleryText {
                    id: resetLabel
                    anchors.centerIn: parent
                    typographyRole: "label"
                    text: "Reset to Default"
                    color: root.textSecondary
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
                scale: doneMouse.pressed ? 0.97 : 1
                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on scale { NumberAnimation { duration: 120 } }

                // Inner top highlight, like a macOS default button.
                Rectangle {
                    anchors.fill: parent
                    radius: parent.radius
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.16) }
                        GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) }
                    }
                }

                GalleryText {
                    id: doneLabel
                    anchors.centerIn: parent
                    typographyRole: "label"
                    text: "Done"
                    color: "white"
                    font.weight: Font.DemiBold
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

    // ── Ghost of a preview dragged towards the bar ──────────────────────────
    // It leaves the card where it was grabbed, follows the pointer across the
    // whole output, and over the bar turns into the item as the bar draws it.
    Item {
        id: ghost
        objectName: "editMenuBarDragGhost"
        parent: root.ghostHost ? root.ghostHost : root
        z: 100
        visible: active || returning
        property bool active: false
        property bool returning: false
        // Dropped into the bar: it keeps the bar item's shape while it lands.
        property bool landing: false
        property string itemKey: ""
        property string optionId: ""
        property var info: ({ icon: "", glyph: "" })
        // Where it came from (host coordinates of the card's top-left) and
        // where the pointer holds it.
        property point home: Qt.point(0, 0)
        property real homeWidth: 80
        property real homeHeight: 78
        property point grab: Qt.point(40, 39)
        // 0 = card, 1 = bar item; follows the drop probe.
        property real morph: root.dropOverBar || landing ? 1 : 0
        Behavior on morph { SpringAnimation { spring: 5; damping: 0.5; epsilon: 0.004 } }
        readonly property real barWidth: ghostPreview.implicitWidth * 0.78 + 22
        width: homeWidth + (barWidth - homeWidth) * morph
        height: homeHeight + (32 - homeHeight) * morph
        // The grab point stays under the pointer while the shape changes.
        property real pointerX: 0
        property real pointerY: 0
        readonly property real followX: pointerX - grab.x / homeWidth * width
        readonly property real followY: pointerY - grab.y / homeHeight * height
        // Over the bar it settles into the slot right after the insertion
        // marker, gliding from slot to slot, instead of covering the marker.
        readonly property real slotTarget: root.store
            ? toHost(root.store.dropIndicatorX, 0).x + 5 : followX
        property real slotX: slotTarget
        Behavior on slotX {
            enabled: ghost.morph > 0.05
            SpringAnimation { spring: 5; damping: 0.42; epsilon: 0.25 }
        }
        property real barCenterY: 0
        Binding on barCenterY {
            when: root.dropOverBar
            value: ghost.toHost(0, root.store.dropBarCenterY).y
        }
        x: followX + (slotX - followX) * morph
        y: followY + (barCenterY - height / 2 - followY) * morph

        transformOrigin: Item.Center

        function toHost(sceneX, sceneY) {
            const host = root.ghostHost ? root.ghostHost : root
            return host.mapFromItem(null, sceneX, sceneY)
        }

        function begin(info, homeInRoot, cardWidth, cardHeight, grabPoint) {
            flight.stop()
            landing = false
            ghost.info = info
            ghost.itemKey = info.key
            ghost.optionId = info.optionId
            const host = root.ghostHost ? root.ghostHost : root
            home = root.mapToItem(host, homeInRoot.x, homeInRoot.y)
            homeWidth = cardWidth
            homeHeight = cardHeight
            grab = grabPoint
            pointerX = home.x + grab.x
            pointerY = home.y + grab.y
            returning = false
            opacity = 1
            scale = 1
            rotation = 0
            active = true
            pickUp.restart()
        }

        function moveToScene(sceneX, sceneY) {
            const p = toHost(sceneX, sceneY)
            pointerX = p.x
            pointerY = p.y
        }

        // Back to the card it came from.
        function flyBack() {
            landing = false
            active = false
            returning = true
            flight.toX = home.x + grab.x
            flight.toY = home.y + grab.y
            flight.toScale = 1
            flight.toOpacity = 0
            flight.restart()
        }

        // Into the bar at the insertion point (output x), where the real item
        // appears.
        function dropIn(indicatorX) {
            landing = true
            active = false
            returning = true
            flight.toX = pointerX
            flight.toY = pointerY
            flight.toScale = 0.96
            flight.toOpacity = 0
            flight.restart()
        }

        // Picked up: a small lift.
        NumberAnimation {
            id: pickUp
            target: ghost
            property: "scale"
            from: 1
            to: 1.05
            duration: 180
            easing.type: Easing.OutBack
        }

        RectangularShadow {
            anchors.fill: ghostCard
            radius: ghostCard.radius
            offset.y: 10 - 7 * ghost.morph
            blur: 28 - 18 * ghost.morph
            color: Qt.rgba(0, 0, 0, 0.38 - 0.18 * ghost.morph)
        }

        // The card, fading into the bar item's capsule as it morphs.
        Rectangle {
            id: ghostCard
            anchors.fill: parent
            radius: root.cardRadiusLarge + (16 - root.cardRadiusLarge) * ghost.morph
            color: root.cardFill
            border.width: 1
            border.color: root.cardStroke

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: root.material.surfaceElevated
                opacity: ghost.morph
                border.width: 1
                border.color: root.material.border
            }
        }

        MenuBarItemPreview {
            id: ghostPreview
            anchors.centerIn: parent
            scale: 1 - 0.22 * ghost.morph
            itemKey: ghost.itemKey
            icon: ghost.info.icon || ""
            glyph: ghost.info.glyph || ""
            variant: ghost.optionId
            iconSize: 26
            tint: root.previewInk
            clockService: root.clockService
        }

        ParallelAnimation {
            id: flight
            property real toX: 0
            property real toY: 0
            property real toScale: 1
            property real toOpacity: 0
            NumberAnimation {
                target: ghost; property: "pointerX"; to: flight.toX
                duration: 240; easing.type: Easing.OutQuint
            }
            NumberAnimation {
                target: ghost; property: "pointerY"; to: flight.toY
                duration: 240; easing.type: Easing.OutQuint
            }
            NumberAnimation {
                target: ghost; property: "scale"; to: flight.toScale
                duration: 240; easing.type: Easing.OutQuint
            }
            SequentialAnimation {
                PauseAnimation { duration: 90 }
                NumberAnimation {
                    target: ghost; property: "opacity"; to: flight.toOpacity
                    duration: 150; easing.type: Easing.OutCubic
                }
            }
            onFinished: {
                ghost.returning = false
                ghost.landing = false
            }
        }
    }

    // ── A bar item pulled out of the bar ────────────────────────────────────
    // The bar's surface ends at its bottom edge, so the item it lets go of is
    // drawn here, under the pointer, with a remove badge. Releasing it ends
    // in a puff of smoke; letting it go back slides it up into the bar.
    Item {
        id: pulled
        objectName: "editMenuBarPulledItem"
        parent: root.ghostHost ? root.ghostHost : root
        z: 101
        readonly property bool live: root.pullingOut
        property string shownKey: ""
        property bool leaving: false
        property real pointerX: 0
        property real pointerY: 0
        readonly property var info: root.infoFor(pulled.shownKey)
        visible: (live || leaving) && shownKey !== ""
        width: pulledPreview.implicitWidth * 0.78 + 26
        height: 32
        x: pointerX - width / 2
        y: pointerY - height / 2

        function toHost(outputX, outputY) {
            const host = root.ghostHost ? root.ghostHost : root
            return host.mapFromItem(null, outputX, outputY)
        }

        function follow() {
            if (!root.store)
                return
            const p = toHost(root.store.outboundX, root.store.outboundY)
            pointerX = p.x
            pointerY = p.y
        }

        onLiveChanged: {
            if (live) {
                leave.stop()
                puff.stop()
                shownKey = root.store.outboundKey
                leaving = false
                pulledBody.opacity = 1
                follow()
                popIn.restart()
            }
        }

        Connections {
            target: root.store
            function onOutboundChanged() {
                if (pulled.live)
                    pulled.follow()
            }
            function onOutboundFinished(outputKey, key, x, y, removed) {
                if (outputKey !== root.outputKey || key !== pulled.shownKey)
                    return
                pulled.leaving = true
                if (removed)
                    puff.restart()
                else
                    leave.restart()
            }
        }

        Item {
            id: pulledBody
            anchors.fill: parent

            RectangularShadow {
                anchors.fill: capsule
                radius: capsule.radius
                offset.y: 6
                blur: 18
                color: Qt.rgba(0, 0, 0, 0.32)
            }

            Rectangle {
                id: capsule
                anchors.fill: parent
                radius: height / 2
                color: root.material.surfaceElevated
                border.width: 1
                border.color: root.material.border
            }

            MenuBarItemPreview {
                id: pulledPreview
                anchors.centerIn: parent
                scale: 0.78
                itemKey: pulled.shownKey
                icon: pulled.info.icon || ""
                glyph: pulled.info.glyph || ""
                variant: root.variantFor(pulled.shownKey)
                iconSize: 22
                tint: root.previewInk
                clockService: root.clockService
            }

            // The remove badge, as macOS shows on an item dragged out.
            Rectangle {
                id: removeBadge
                objectName: "editMenuBarRemoveBadge"
                x: -6
                y: -6
                width: 18
                height: 18
                radius: 9
                color: "#8e8e93"
                border.width: 1.5
                border.color: root.light ? "white" : "#1c1c1e"
                scale: pulled.live ? 1 : 0.4
                Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutBack; easing.overshoot: 2.2 } }
                Rectangle { anchors.centerIn: parent; width: 8; height: 1.8; radius: 1; color: "white"; rotation: 45 }
                Rectangle { anchors.centerIn: parent; width: 8; height: 1.8; radius: 1; color: "white"; rotation: -45 }
            }
        }

        // Out of the bar: it drops in with a little bounce.
        ParallelAnimation {
            id: popIn
            NumberAnimation { target: pulledBody; property: "scale"; from: 0.6; to: 1; duration: 320; easing.type: Easing.OutBack; easing.overshoot: 1.8 }
            NumberAnimation { target: pulledBody; property: "opacity"; from: 0; to: 1; duration: 120 }
        }

        // Put back: it rises into the bar and fades.
        ParallelAnimation {
            id: leave
            NumberAnimation { target: pulled; property: "pointerY"; to: pulled.pointerY - 30; duration: 200; easing.type: Easing.InCubic }
            NumberAnimation { target: pulledBody; property: "opacity"; to: 0; duration: 180 }
            NumberAnimation { target: pulledBody; property: "scale"; to: 0.7; duration: 200 }
            onFinished: pulled.leaving = false
        }

        // Removed: a puff of smoke.
        property real puffProgress: 0
        SequentialAnimation {
            id: puff
            ParallelAnimation {
                NumberAnimation { target: pulledBody; property: "scale"; to: 1.3; duration: 180; easing.type: Easing.OutQuad }
                NumberAnimation { target: pulledBody; property: "opacity"; to: 0; duration: 160 }
                NumberAnimation { target: pulled; property: "puffProgress"; from: 0; to: 1; duration: 520; easing.type: Easing.OutCubic }
            }
            ScriptAction { script: { pulled.leaving = false; pulled.puffProgress = 0 } }
        }

        Repeater {
            model: 9
            delegate: Rectangle {
                required property int index
                readonly property real angle: index / 9 * Math.PI * 2 + 0.35
                readonly property real reach: 22 + (index % 3) * 9
                readonly property real size: 9 - (index % 3) * 2
                visible: pulled.puffProgress > 0 && pulled.puffProgress < 1
                width: size * (1 + pulled.puffProgress * 0.8)
                height: width
                radius: width / 2
                x: pulled.width / 2 + Math.cos(angle) * reach * pulled.puffProgress - width / 2
                y: pulled.height / 2 + Math.sin(angle) * reach * pulled.puffProgress - height / 2
                     - pulled.puffProgress * 6
                color: root.light ? Qt.rgba(0.45, 0.45, 0.48, 1) : Qt.rgba(0.85, 0.85, 0.88, 1)
                opacity: (1 - pulled.puffProgress) * 0.75
            }
        }
    }
}
