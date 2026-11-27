import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import Astrea.Shared as Shared
import "../components"

// Shown below the bar while the menu bar is edited. Laid out like the macOS
// widget gallery and dressed like the Astrea Settings app: the panel is the
// Settings window frame, the sidebar is Settings' sidebar (search field, "All
// Items", one navigation row per item), the page groups previews under
// Settings-style section headers in form cards, and the footer has a hint,
// "Reset to Default" and "Done". All of those are the shared Astrea.Shared
// components Settings itself uses.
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

    property var barController: null
    property var popupController: null
    // The overlay's output key and a window-sized item the drag ghosts float in
    // (they must not be clipped or faded with the card).
    property string outputKey: ""
    property Item ghostHost: null
    property var clockService: null
    property int maxHeight: 520
    property var orderStore: null
    readonly property var store: orderStore || (barController ? barController.statusOrderStore : null)
    // Transparent and Frosted use a tint. The default style uses a solid base.
    readonly property bool translucent: app.tokens.value("editMenuBarTranslucent", !barTheme.isDefault)
    blurBacked: app.tokens.value("editMenuBarBlur", translucent && barTheme.isFrosted)
    useBackdrop: blurBacked
    readonly property var allItems: store ? store.availableItems : []

    // "all" (All Items) or an item key picked in the sidebar.
    property string category: "all"
    property string searchText: ""

    // ── Look: the Astrea app theme, exactly as Settings uses it ──
    Shared.AppTheme { id: appTheme }
    ShellBarTheme { id: barTheme }
    Shared.Typography { id: tileTypography }
    readonly property Shared.AppTheme app: appTheme
    readonly property bool light: app.isLight
    readonly property color accent: app.tokens.value("editMenuBarAccent", app.accent)
    readonly property color previewInk: app.tokens.value("editMenuBarPreviewInk", light ? "#1d1d1f" : "#f5f5f7")
    readonly property color textPrimary: app.tokens.value("editMenuBarTextPrimary", app.textPrimary)
    readonly property color textSecondary: app.tokens.value("editMenuBarTextSecondary", app.textSecondary)
    readonly property color textTertiary: app.tokens.value("editMenuBarTextTertiary", app.textTertiary)
    readonly property color removeInk: app.tokens.value("editMenuBarRemoveInk", "#ffffff")

    readonly property bool itemPage: root.category !== "all" && root.searchText.trim() === ""
    readonly property var currentItem: {
        for (const item of root.allItems) {
            if (item.key === root.category)
                return item
        }
        return null
    }
    readonly property var groupOrder: ["Desktop", "Connectivity", "Sound", "Time", "Other"]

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
    function sortedItems(items) {
        const result = []
        for (const name of root.groupOrder) {
            for (const item of items) {
                if (root.groupOf(item) === name)
                    result.push(item)
            }
        }
        return result
    }
    readonly property var orderedItems: root.sortedItems(root.allItems)

    function describe(key, variant) {
        switch (key + "/" + variant) {
        case "builtin:clock/full": return "The day, the date and the time."
        case "builtin:clock/time": return "Only the time, nothing else."
        case "builtin:workspaces/": return "A dot for each workspace."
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
        case "builtin:microphone": return qsTr("Shows when the microphone is in use.")
        case "builtin:display": return qsTr("Brightness, Dark Mode and VRR.")
        case "builtin:clock": return "The date and the time."
        case "builtin:workspaces": return "Your workspaces at a glance."
        default: return ""
        }
    }

    // What a tile shows of an item that never changes while it is listed; whether
    // it is in the bar and which look is in use are read live (see the tile), so
    // the tiles survive those changes and can animate them.
    function previewsOf(item) {
        const several = item.variants && item.variants.length > 1
        const options = several ? item.variants : [{ "id": "", "label": "" }]
        return options.map(option => ({
            "key": item.key, "title": root.itemTitle(item),
            "label": several && option.label ? option.label : root.itemTitle(item),
            "icon": item.icon, "glyph": item.glyph,
            "optionId": option.id
        }))
    }

    // One section per item, titled with its name like an app in macOS's
    // gallery; an item's own page has just its looks. The lists are rebuilt
    // only when what they show changes (not on every bar change), so the
    // delegates keep their state; searching hides sections instead of
    // recreating them.
    property var sections: []
    property var sidebarModel: []
    property string modelSignature: ""

    function refreshModels() {
        const items = root.sortedItems(root.allItems)
        let current = null
        for (const item of root.allItems) {
            if (item.key === root.category)
                current = item
        }
        const itemPage = root.category !== "all" && root.searchText.trim() === ""
        const nextSections = []
        if (itemPage) {
            if (current)
                nextSections.push({ "key": current.key, "title": "Appearance",
                                    "previews": root.previewsOf(current) })
        } else {
            for (const item of items)
                nextSections.push({ "key": item.key, "title": root.itemTitle(item),
                                    "previews": root.previewsOf(item) })
        }
        const rows = [{ "key": "all", "title": "All Items", "icon": "", "glyph": "󰕮" }]
        for (const item of items)
            rows.push({ "key": item.key, "title": root.itemTitle(item),
                        "icon": item.icon, "glyph": item.glyph })
        const signature = JSON.stringify([nextSections, rows])
        if (signature === root.modelSignature)
            return
        root.modelSignature = signature
        root.sections = nextSections
        root.sidebarModel = rows
    }
    onAllItemsChanged: refreshModels()
    Component.onCompleted: {
        refreshModels()
        syncVisibility()
    }

    // A section is listed unless the search leaves it out.
    function sectionShown(section) {
        const needle = root.searchText.trim().toLowerCase()
        return root.itemPage || needle === ""
            || section.title.toLowerCase().indexOf(needle) >= 0
    }
    readonly property int previewCount: {
        let n = 0
        for (const section of root.sections) {
            if (root.sectionShown(section))
                n += section.previews.length
        }
        return n
    }
    // Tiles lay out in place only once the card is up; before that a resize
    // of the page would show every tile flying to its slot.
    property bool layoutAnimated: false
    Timer {
        id: layoutAnimationDelay
        interval: 450
        onTriggered: root.layoutAnimated = true
    }

    // Drag-to-bar state (readable by tests).
    readonly property bool dragActive: ghost.active
    readonly property string dragKey: ghost.itemKey
    // The gallery drag is over this output's bar.
    readonly property bool dropOverBar: ghost.active && !!root.store && root.store.dropActive
        && root.store.dropOutput === root.outputKey
    // A bar item is being pulled out of this output's bar.
    readonly property bool pullingOut: !!root.store && root.store.outboundKey !== ""
        && root.store.outboundOutput === root.outputKey

    readonly property int sidebarWidth: 240
    readonly property int footerHeight: 54
    readonly property int cellWidth: 176
    readonly property int previewHeight: 78
    // Icon size of the tiles' previews; the drag ghost shrinks from it to the
    // bar's own icon size.
    readonly property int tileIconSize: 30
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
    function chooseLook(key, optionId, inBar, current) {
        if (root.store && inBar && optionId !== "" && !current)
            root.store.setVariant(key, optionId)
    }

    // Draws attention to the footer's instruction (a click where a drag is
    // expected).
    function teachDrag() {
        hintPulse.restart()
    }

    function syncVisibility() {
        if (visible) {
            forceActiveFocus()
            layoutAnimationDelay.restart()
        } else {
            layoutAnimationDelay.stop()
            root.layoutAnimated = false
        }
    }
    onVisibleChanged: syncVisibility()
    Keys.onEscapePressed: root.finish()
    // A new page eases in; typing in the search only hides and shows sections.
    onCategoryChanged: { refreshModels(); pageEnter.restart() }
    onItemPageChanged: pageEnter.restart()
    onSearchTextChanged: refreshModels()

    // Text in the Settings type scale (SDK typography, settings surface).
    component GalleryText: Shared.TypographyText {
        typography: root.app.typography
        color: root.textPrimary
    }

    // The panel is Settings' window chrome, so the popup's own card surface
    // stays out of the way.
    // The tint is the vibrancy layer: the blur still shows the wallpaper's
    // colour through it, but text keeps its contrast. Dark uses the
    // terminal's black.
    readonly property color tint: app.tokens.value("editMenuBarTint",
        light ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.20))
    cardRadius: app.tokens.value("editMenuBarRadius", barTheme.shellRadiusLarge)
    backgroundColor: root.translucent ? tint : "transparent"
    borderColor: "transparent"

    Shared.AppWindowFrame {
        id: body
        objectName: "editMenuBarWindowFrame"
        width: root.width
        height: root.height
        theme: root.app
        radius: root.radius
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        shadowEnabled: false
        baseTransparent: root.translucent
        baseColor: root.app.tokens.value("editMenuBarBackground", defaultBaseColor)
        borderColor: root.app.tokens.value("editMenuBarBorder", root.app.windowBorder)
        borderWidth: root.app.tokens.value("editMenuBarBorderWidth", 1)
        washColor: root.app.tokens.value("editMenuBarWash", root.app.windowWash)
        highlightColor: root.app.tokens.value("editMenuBarHighlight", defaultHighlightColor)
        highlightWidth: root.app.tokens.value("editMenuBarHighlightWidth", borderWidth)

        // ── Sidebar: the Settings sidebar card ───────────────────────────────
        Shared.AppSidebarFrame {
            id: sidebar
            objectName: "editMenuBarSidebar"
            theme: root.app
            backgroundColor: root.app.tokens.value("editMenuBarSidebarBackground", root.app.sidebarBackground)
            washColor: root.app.tokens.value("editMenuBarSidebarWash", root.app.sidebarWash)
            borderColor: root.app.tokens.value("editMenuBarSidebarBorder", root.app.sidebarBorder)
            borderWidth: root.app.tokens.value("editMenuBarSidebarBorderWidth", 1)
            cornerRadius: root.app.tokens.value("editMenuBarSidebarRadius", 20)
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: footer.top
            width: root.sidebarWidth
            contentTopPadding: 16
            contentBottomPadding: 16
            contentSpacing: 2

            Shared.AppSearchField {
                id: searchBox
                objectName: "editMenuBarSearch"
                theme: root.app
                width: parent.width - 32
                x: 16
                placeholderText: "Search Items"
                onTextChanged: root.searchText = text
                onEscapePressed: root.finish()
            }

            Item { width: 1; height: 8 }

            Repeater {
                model: root.sidebarModel

                delegate: Item {
                    id: rowHost
                    required property var modelData
                    width: parent.width
                    height: 40

                    Shared.AppNavItem {
                        id: row
                        objectName: "editMenuBarSidebarRow"
                        anchors.fill: parent
                        theme: root.app
                        label: rowHost.modelData.title
                        selected: root.category === rowHost.modelData.key
                        indicator: root.infoFor(rowHost.modelData.key).inBar === true
                        customIcon: true
                        iconComponent: Component {
                            EditItemIcon {
                                icon: rowHost.modelData.icon
                                glyph: rowHost.modelData.glyph
                                size: 18
                                tint: row.iconTint
                            }
                        }
                        onClicked: {
                            searchBox.text = ""
                            root.category = rowHost.modelData.key
                        }
                    }
                }
            }
        }

        // ── Page ─────────────────────────────────────────────────────────────
        Flickable {
            id: gridView
            objectName: "editMenuBarGrid"
            anchors.left: sidebar.right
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
                spacing: 0
                property real pageShift: 0

                ParallelAnimation {
                    id: pageEnter
                    NumberAnimation { target: page; property: "opacity"; from: 0; to: 1
                                      duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms200Linear"); easing: Shared.Motion.curve("curves.outCubic") }
                    NumberAnimation { target: page; property: "pageShift"; from: 10; to: 0
                                      duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms320OutQuint"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms320OutQuint") }
                }

                // The item's header: its icon, name, and whether it is in the bar.
                Item {
                    id: hero
                    objectName: "editMenuBarHero"
                    visible: root.itemPage && !!root.currentItem
                    width: page.width
                    // 52 px of header and the page's 18 px gap below it.
                    height: visible ? 70 : 0

                    EditItemIcon {
                        id: heroIcon
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: -9
                        size: 36
                        icon: root.currentItem ? root.currentItem.icon : ""
                        glyph: root.currentItem ? root.currentItem.glyph : ""
                        tint: root.textPrimary
                    }
                    Column {
                        anchors.left: heroIcon.right
                        anchors.leftMargin: 14
                        anchors.right: statusChip.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: -9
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

                    Shared.ShellStatusChip {
                        id: statusChip
                        objectName: "editMenuBarStatus"
                        theme: root.app
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: -9
                        active: !!root.currentItem && root.currentItem.inBar
                        text: active ? "In Menu Bar" : "Not in Menu Bar"
                    }
                }

                // Sections of previews: a Settings section header over a form
                // card that holds the tiles.
                Repeater {
                    model: root.sections

                    delegate: Item {
                      id: sectionBox
                      required property var modelData
                      required property int index
                      readonly property bool shown: root.sectionShown(modelData)
                      width: page.width
                      height: shown ? section.height + page.spacing : 0
                      opacity: shown ? 1 : 0
                      visible: opacity > 0.01
                      clip: height < section.height
                      Behavior on height { NumberAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms240OutCubic"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms240OutCubic") } }
                      Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms180OutCubic"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms180OutCubic") } }

                      Column {
                        id: section
                        property var modelData: sectionBox.modelData
                        property int index: sectionBox.index
                        objectName: "editMenuBarSection"
                        width: page.width
                        spacing: 12

                        Shared.AppSectionHeader {
                            width: parent.width
                            theme: root.app
                            text: section.modelData.title.toUpperCase()
                        }

                        Shared.AppFormCard {
                            width: parent.width
                            theme: root.app
                            margins: 12

                            Flow {
                                Layout.fillWidth: true
                                Layout.preferredHeight: childrenRect.height
                                spacing: 8
                                move: Transition {
                                    enabled: root.layoutAnimated
                                    NumberAnimation { properties: "x,y"; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms260Linear"); easing: Shared.Motion.curve("curves.outCubic") }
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
                                        // Live state of the item (the tile itself is stable).
                                        readonly property var live: root.infoFor(modelData.key)
                                        readonly property bool inBar: live.inBar === true
                                        readonly property bool removable: live.removable === true
                                        readonly property bool current: modelData.optionId === ""
                                            || live.variant === modelData.optionId
                                        readonly property bool inUse: inBar && current
                                        // The ghost is out (or on its way back or in): the
                                        // tile keeps only a faint trace.
                                        readonly property bool lifted: (ghost.active || ghost.returning)
                                            && ghost.itemKey === tile.itemKey
                                            && ghost.optionId === tile.optionId
                                        width: root.cellWidth
                                        height: previewSlot.height + 6 + caption.height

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
                                                // An item that is already in the bar is only moved,
                                                // so it opens no slot.
                                                root.store.probeDrop(root.outputKey, scene.x, scene.y,
                                                                     tile.inBar ? 0 : ghost.barSlotWidth)
                                            }
                                            onReleased: mouse => {
                                                if (!dragged)
                                                    return
                                                dragged = false
                                                const scene = scenePoint(mouse)
                                                const target = root.store.dropTarget(root.outputKey, scene.x, scene.y)
                                                if (target.inside) {
                                                    // The ghost settles where the bar opened the slot and
                                                    // the real item appears under it in the same turn.
                                                    const key = tile.itemKey
                                                    const option = tile.optionId
                                                    ghost.dropIn()
                                                    root.store.clearDropProbe()
                                                    if (option !== "")
                                                        root.store.setVariant(key, option)
                                                    root.store.showItemAt(key, target.before, target.side || "right")
                                                } else {
                                                    root.store.clearDropProbe()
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
                                                if (tile.inBar && !tile.current) {
                                                    root.chooseLook(tile.itemKey, tile.optionId,
                                                                    tile.inBar, tile.current)
                                                } else if (!tile.inBar) {
                                                    nudge.restart()
                                                    root.teachDrag()
                                                }
                                            }
                                        }

                                        // The preview: just the item as the bar draws it, a
                                        // little larger; a faint plate appears on hover.
                                        Item {
                                            id: previewSlot
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            height: root.previewHeight + 20

                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: Math.min(root.cellWidth - 4, previewCard.width + 40)
                                                height: root.previewHeight
                                                radius: root.app.tokens.value("editMenuBarPreviewRadius", root.app.cardRadius)
                                                color: root.app.tokens.value("editMenuBarPreviewHover", root.app.rowHoverFill)
                                                opacity: tileMouse.containsMouse && !tile.lifted ? 1 : 0
                                                scale: tileMouse.containsMouse ? 1 : 0.92
                                                Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms160Linear"); easing: Shared.Motion.curve("curves.outCubic") } }
                                                Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms220Linear"); easing: Shared.Motion.curve("curves.outCubic") } }
                                            }

                                            Item {
                                                id: previewCard
                                                objectName: "editMenuBarTileSquare"
                                                anchors.centerIn: parent
                                                width: previewItem.implicitWidth
                                                height: previewItem.implicitHeight
                                                // While its ghost is out, the icon stays as a faint trace.
                                                opacity: tile.lifted ? 0.25 : 1
                                                scale: tile.lifted ? 0.9
                                                    : tileMouse.pressed ? 0.94
                                                    : tileMouse.containsMouse ? 1.08 : 1
                                                Behavior on scale { enabled: Shared.Motion.enabled; SpringAnimation { spring: Shared.Motion.number("topbar.editMenuBarGallery.tileSpring", "spring"); damping: Shared.Motion.number("topbar.editMenuBarGallery.tileSpring", "damping"); epsilon: Shared.Motion.number("topbar.editMenuBarGallery.tileSpring", "epsilon") } }
                                                Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms180Linear"); easing: Shared.Motion.curve("curves.outCubic") } }

                                                MenuBarItemPreview {
                                                    id: previewItem
                                                    itemKey: tile.modelData.key
                                                    icon: tile.modelData.icon
                                                    glyph: tile.modelData.glyph
                                                    variant: tile.modelData.optionId
                                                    iconSize: root.tileIconSize
                                                    textRole: "title"
                                                    tint: root.previewInk
                                                    clockService: root.clockService
                                                    layer.enabled: true
                                                    layer.effect: MultiEffect {
                                                        shadowEnabled: true
                                                        shadowColor: Qt.rgba(0, 0, 0, root.light ? 0.18 : 0.45)
                                                        shadowBlur: 0.35
                                                        shadowVerticalOffset: 2
                                                    }
                                                }

                                                Shared.ShellCheckBadge {
                                                    objectName: "editMenuBarTileCheck"
                                                    theme: root.app
                                                    checked: tile.inUse
                                                    // Flat previews (the workspace dots) take it beside them.
                                                    readonly property bool flat: parent.height < 16
                                                    x: flat ? parent.width + 6 : parent.width - width / 2 + 2
                                                    y: flat ? (parent.height - height) / 2 : parent.height - height / 2 + 2
                                                }

                                                // A click where a drag is expected: a short
                                                // shake, as macOS does for a wrong move.
                                                SequentialAnimation {
                                                    id: nudge
                                                    NumberAnimation { target: previewCard; property: "rotation"; to: -6; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms60OutQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms60OutQuad") }
                                                    NumberAnimation { target: previewCard; property: "rotation"; to: 6; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms90InOutQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms90InOutQuad") }
                                                    NumberAnimation { target: previewCard; property: "rotation"; to: -3; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms80InOutQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms80InOutQuad") }
                                                    NumberAnimation { target: previewCard; property: "rotation"; to: 0; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms90OutQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms90OutQuad") }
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
                    }
                }
            }
        }

        GalleryText {
            objectName: "editMenuBarEmpty"
            x: gridView.x + 12
            y: gridView.y + (gridView.height - height) / 2
            width: gridView.width - 24
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            opacity: root.previewCount === 0 ? 1 : 0
            visible: opacity > 0.01
            Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms180Linear"); easing: Shared.Motion.curve("curves.outCubic") } }
            typographyRole: "title"
            text: root.searchText !== "" ? "No Results" : "Nothing Here"
            color: root.textTertiary
        }

        // ── Footer: hint on the left, Reset and Done on the right ──────────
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
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                height: 1
                color: root.app.tokens.value("editMenuBarSeparator", root.app.hairline)
            }

            // The instruction follows what the pointer is doing.
            readonly property string hintText: root.pullingOut
                    ? (root.store.outboundRemoving ? "Release to remove it from the menu bar"
                                                   : "Pull it down to remove it")
                : root.dropOverBar ? "Release to add it to the menu bar"
                : ghost.active ? "Drag it into the menu bar…"
                : "Drag items into the menu bar to add, or out to remove."
            readonly property bool hintActive: root.pullingOut || ghost.active
            property string shownHint: hintText
            onHintTextChanged: hintSwap.restart()

            SequentialAnimation {
                id: hintSwap
                NumberAnimation { target: hint; property: "opacity"; to: 0; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms80InQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms80InQuad") }
                ScriptAction { script: footer.shownHint = footer.hintText }
                NumberAnimation { target: hint; property: "opacity"; to: 1; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms140OutQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms140OutQuad") }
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
                Behavior on color { ColorAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms180Linear"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms180Linear") } }

                SequentialAnimation {
                    id: hintPulse
                    NumberAnimation { target: hint; property: "scale"; to: 1.04; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms110OutQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms110OutQuad") }
                    NumberAnimation { target: hint; property: "scale"; to: 1; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms260OutBack"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms260OutBack") }
                    PauseAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms700Linear") }
                }
                transformOrigin: Item.Left
            }

            Shared.AppButton {
                id: resetButton
                objectName: "editMenuBarReset"
                theme: root.app
                flat: true
                anchors.right: doneButton.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: "Reset to Default"
                onClicked: if (root.store) root.store.resetToDefault()
            }

            Shared.AppButton {
                id: doneButton
                objectName: "editMenuBarDone"
                theme: root.app
                primary: true
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                minWidth: 76
                text: "Done"
                onClicked: root.finish()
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
        Behavior on morph { enabled: Shared.Motion.enabled; SpringAnimation { spring: Shared.Motion.number("topbar.editMenuBarGallery.morphSpring", "spring"); damping: Shared.Motion.number("topbar.editMenuBarGallery.morphSpring", "damping"); epsilon: Shared.Motion.number("topbar.editMenuBarGallery.morphSpring", "epsilon") } }
        // Picked up: a small lift that is given back as it becomes the bar item.
        property real lift: 0
        scale: 1 + 0.05 * lift * (1 - morph)
        // Over the bar it shrinks to exactly what the bar draws: the same icon
        // size as the items already there (the workspace dots, their own dot
        // size), text at the bar's label size, and the slot's padding.
        readonly property bool workspaces: itemKey === "builtin:workspaces"
        readonly property real barScale: workspaces
            ? barTheme.workspaceDotSize / (root.tileIconSize * 0.34)
            : barTheme.barIconSize / root.tileIconSize
        readonly property real previewScale: 1 + (barScale - 1) * morph
        function mix(tileValue, barValue) { return tileValue + (barValue - tileValue) * morph }
        width: ghostPreview.implicitWidth * previewScale
        height: ghostPreview.implicitHeight * previewScale
        // What the bar will draw for this item, regardless of how far the ghost
        // has morphed: its content width, the padding its slot gives it (icon-only
        // items fill a fixed 28 px slot) and so the width of the gap to open.
        readonly property real barContentWidth: gauge.implicitWidth
        readonly property real slotInset: {
            if (workspaces)
                return 6
            if (itemKey === "builtin:clock")
                return optionId === "time" ? 9.5 : 13.5
            return gauge.sample === "" ? Math.max(0, (28 - barContentWidth) / 2) : 8
        }
        readonly property real barSlotWidth: Math.round(barContentWidth + 2 * slotInset)
        // The grab point stays under the pointer while the shape changes.
        property real pointerX: 0
        property real pointerY: 0
        readonly property real followX: pointerX - grab.x / homeWidth * width
        readonly property real followY: pointerY - grab.y / homeHeight * height
        // Over the bar it glides into the gap the bar opened for it. The gap
        // is measured in the bar's resting layout: on the right pill the items
        // before it make way leftwards, so it ends at the drop position; on the
        // left pill it starts there.
        property real landedSlot: 0
        readonly property bool gapOpen: !!root.store && root.store.dropGapWidth > 0
        readonly property real slotTarget: {
            if (landing)
                return landedSlot
            if (!root.store)
                return followX
            const edge = toHost(root.store.dropIndicatorX, 0).x
            const gapStart = gapOpen && root.store.dropSide !== "left"
                ? edge - root.store.dropGapWidth : edge
            return gapStart + slotInset
        }
        property real slotX: slotTarget
        Behavior on slotX {
            enabled: Shared.Motion.enabled && ghost.morph > 0.05 && !ghost.landing
            SpringAnimation { spring: Shared.Motion.number("topbar.editMenuBarGallery.slotSpring", "spring"); damping: Shared.Motion.number("topbar.editMenuBarGallery.slotSpring", "damping"); epsilon: Shared.Motion.number("topbar.editMenuBarGallery.slotSpring", "epsilon") }
        }
        property real barCenterY: 0
        Binding on barCenterY {
            when: root.dropOverBar && !!root.store
            value: ghost.toHost(0, root.store ? root.store.dropBarCenterY : 0).y
            restoreMode: Binding.RestoreNone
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
            rotation = 0
            lift = 0
            active = true
            pickUp.restart()
        }

        function moveToScene(sceneX, sceneY) {
            const p = toHost(sceneX, sceneY)
            pointerX = p.x
            pointerY = p.y
        }

        // Back to the card it came from, shrinking back to its look there.
        function flyBack() {
            landing = false
            active = false
            returning = true
            flight.toX = home.x + grab.x
            flight.toY = home.y + grab.y
            flight.travel = Shared.Motion.duration("topbar.editMenuBarGallery.landingTravel")
            flight.hold = Shared.Motion.duration("topbar.editMenuBarGallery.landingHold")
            flight.fade = Shared.Motion.duration("topbar.editMenuBarGallery.landingFade")
            flight.restart()
        }

        // Into the slot the bar opened. The real item appears under it in the
        // same turn, so the ghost stays exactly where it is, at full strength,
        // and only then lets go.
        function dropIn() {
            landedSlot = slotX
            landing = true
            active = false
            returning = true
            flight.toX = pointerX
            flight.toY = pointerY
            flight.travel = Shared.Motion.duration("topbar.editMenuBarGallery.rejectTravel")
            flight.hold = Shared.Motion.duration("topbar.editMenuBarGallery.rejectHold")
            flight.fade = Shared.Motion.duration("topbar.editMenuBarGallery.rejectFade")
            flight.restart()
        }

        // Picked up: a small lift.
        NumberAnimation {
            id: pickUp
            target: ghost
            property: "lift"
            from: 0
            to: 1
            duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms180OutCubic"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms180OutCubic")
        }

        // The bar item at its final size, only to measure it.
        MenuBarItemPreview {
            id: gauge
            visible: false
            itemKey: ghost.itemKey
            icon: ghost.info.icon || ""
            glyph: ghost.info.glyph || ""
            variant: ghost.optionId
            iconSize: barTheme.barIconSize
            textRole: "title"
            clockService: root.clockService
            rowSpacing: barTheme.spacingMicro
            textPixelSize: barTheme.typography.role("label").pixelSize
            textTypography: barTheme.typography
            dotHeight: barTheme.workspaceDotSize
            activeDotWidth: barTheme.workspaceActiveWidth
            dotGap: barTheme.spacingSmall
        }

        MenuBarItemPreview {
            id: ghostPreview
            anchors.centerIn: parent
            scale: ghost.previewScale
            itemKey: ghost.itemKey
            icon: ghost.info.icon || ""
            glyph: ghost.info.glyph || ""
            variant: ghost.optionId
            iconSize: root.tileIconSize
            textRole: "title"
            tint: root.previewInk
            clockService: root.clockService
            rowSpacing: ghost.mix(Math.round(root.tileIconSize * 0.36),
                                  barTheme.spacingMicro / ghost.barScale)
            textPixelSize: ghost.mix(tileTypography.role("title").pixelSize,
                                     barTheme.typography.role("label").pixelSize / ghost.barScale)
            textTypography: ghost.morph > 0.5 ? barTheme.typography : null
            dotHeight: ghost.mix(root.tileIconSize * 0.34, barTheme.workspaceDotSize / ghost.barScale)
            activeDotWidth: ghost.mix(root.tileIconSize * 1.1,
                                      barTheme.workspaceActiveWidth / ghost.barScale)
            dotGap: ghost.mix(Math.round(root.tileIconSize * 0.22),
                              barTheme.spacingSmall / ghost.barScale)
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: Qt.rgba(0, 0, 0, 0.5)
                shadowBlur: 0.6 - 0.3 * ghost.morph
                shadowVerticalOffset: 6 - 4 * ghost.morph
            }
        }

        ParallelAnimation {
            id: flight
            property real toX: 0
            property real toY: 0
            property int travel: Shared.Motion.duration("topbar.editMenuBarGallery.flightTravel")
            property int hold: Shared.Motion.duration("topbar.editMenuBarGallery.flightHold")
            property int fade: Shared.Motion.duration("topbar.editMenuBarGallery.flightFade")
            NumberAnimation {
                target: ghost; property: "pointerX"; to: flight.toX
                duration: flight.travel; easing: Shared.Motion.curve("curves.outCubic")
            }
            NumberAnimation {
                target: ghost; property: "pointerY"; to: flight.toY
                duration: flight.travel; easing: Shared.Motion.curve("curves.outCubic")
            }
            SequentialAnimation {
                PauseAnimation { duration: flight.hold }
                NumberAnimation {
                    target: ghost; property: "opacity"; to: 0
                    duration: flight.fade; easing: Shared.Motion.curve("curves.outCubic")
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
        width: pulledPreview.implicitWidth
        height: pulledPreview.implicitHeight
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

            MenuBarItemPreview {
                id: pulledPreview
                anchors.centerIn: parent
                layer.enabled: true
                layer.effect: MultiEffect {
                    shadowEnabled: true
                    shadowColor: Qt.rgba(0, 0, 0, 0.55)
                    shadowBlur: 0.5
                    shadowVerticalOffset: 3
                }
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
                x: -12
                y: -10
                width: 18
                height: 18
                radius: root.app.tokens.value("editMenuBarRemoveRadius", 9)
                color: root.app.tokens.value("editMenuBarRemoveBackground", "#8e8e93")
                border.width: 1.5
                border.color: root.app.tokens.value("editMenuBarRemoveBorder", root.light ? "#ffffff" : "#1c1c1e")
                scale: pulled.live ? 1 : 0.4
                Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms220OutBackOvershoot1_4"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms220OutBackOvershoot1_4") } }
                Rectangle { anchors.centerIn: parent; width: 8; height: 1.8; radius: 1; color: root.removeInk; rotation: 45 }
                Rectangle { anchors.centerIn: parent; width: 8; height: 1.8; radius: 1; color: root.removeInk; rotation: -45 }
            }
        }

        // Out of the bar: it drops in with a little bounce.
        ParallelAnimation {
            id: popIn
            NumberAnimation { target: pulledBody; property: "scale"; from: 0.6; to: 1; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms260OutBackOvershoot1_2"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms260OutBackOvershoot1_2") }
            NumberAnimation { target: pulledBody; property: "opacity"; from: 0; to: 1; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms120Linear"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms120Linear") }
        }

        // Put back: it rises into the bar and fades.
        ParallelAnimation {
            id: leave
            NumberAnimation { target: pulled; property: "pointerY"; to: pulled.pointerY - 30; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms220OutCubic"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms220OutCubic") }
            NumberAnimation { target: pulledBody; property: "opacity"; to: 0; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms180OutCubic"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms180OutCubic") }
            NumberAnimation { target: pulledBody; property: "scale"; to: 0.7; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms220OutCubic"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms220OutCubic") }
            onFinished: pulled.leaving = false
        }

        // Removed: a puff of smoke.
        property real puffProgress: 0
        SequentialAnimation {
            id: puff
            ParallelAnimation {
                NumberAnimation { target: pulledBody; property: "scale"; to: 1.3; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms180OutQuad"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms180OutQuad") }
                NumberAnimation { target: pulledBody; property: "opacity"; to: 0; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms160Linear"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms160Linear") }
                NumberAnimation { target: pulled; property: "puffProgress"; from: 0; to: 1; duration: Shared.Motion.duration("topbar.editMenuBarGallery.ms520OutCubic"); easing: Shared.Motion.curve("topbar.editMenuBarGallery.ms520OutCubic") }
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
                color: root.app.tokens.value("editMenuBarRemoveEffect",
                    root.light ? Qt.rgba(0.45, 0.45, 0.48, 1) : Qt.rgba(0.85, 0.85, 0.88, 1))
                opacity: (1 - pulled.puffProgress) * 0.75
            }
        }
    }
}
