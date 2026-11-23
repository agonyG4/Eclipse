import QtQuick
import "../../../Bar/qml/tray" as TrayItems
import "../../../Bar/qml/indicators" as Indicators
import "../../../Bar/qml/components" as Bar

// The top bar's status icons (network, Bluetooth, volume and the app tray)
// hosted by the taskbar. They share the top bar's persisted order, so
// press-and-hold then drag reorders them in both places; keys listed in
// hiddenKeys stay out of the taskbar.
Item {
    id: root

    property var orderStore: null
    property string side: "right"
    property real zoneLeft: 0
    property real zoneRight: outputWidth
    property bool showStatus: true
    property alias layout: layout
    property var popupController: null
    property var contextMenuController: null
    property string outputKey: ""
    property int outputWidth: 1
    property int outputHeight: 1
    property int outputOriginX: 0
    property int outputOriginY: 0
    // Output-local origin of this item, for popup and tray menu anchors.
    property int originX: 0
    property int originY: 0
    property int bottomInset: 0
    property var hiddenKeys: []
    property real iconScale: 1

    implicitWidth: layout.width * iconScale
    implicitHeight: layout.height * iconScale

    function publishSlots() {
        const store = layout.orderStore
        if (!store || !store.publishBarLayout || !root.outputKey || layout.gapActive)
            return
        const slots = layout.slotGeometry()
        store.publishBarLayout(root.outputKey, slots.keys,
            slots.lefts.map(value => root.originX + value * root.iconScale),
            slots.rights.map(value => root.originX + value * root.iconScale),
            root.zoneLeft, root.zoneRight, root.outputHeight,
            root.outputHeight - root.bottomInset, root.side)
    }
    onOriginXChanged: publishSlots()
    onOriginYChanged: publishSlots()
    onOutputKeyChanged: publishSlots()
    onWidthChanged: publishSlots()
    onHeightChanged: publishSlots()
    onIconScaleChanged: publishSlots()
    onZoneLeftChanged: publishSlots()
    onZoneRightChanged: publishSlots()

    Bar.StatusItemLayout {
        id: layout
        objectName: "taskbarStatusLayout-" + root.side
        scale: root.iconScale
        transformOrigin: Item.TopLeft
        orderStore: root.orderStore
        side: root.side
        leftKeys: orderStore ? orderStore.leftItems : []
        centerKeys: orderStore ? orderStore.centerItems : []
        allowSideChanges: true
        popupController: root.popupController
        hiddenKeys: root.hiddenKeys.concat(orderStore ? orderStore.hidden : [])
            .concat(root.showStatus ? [] : ["builtin:network", "builtin:bluetooth", "builtin:volume"])
        menuBarEditable: !!orderStore && !!root.popupController
        editing: typeof BarController !== "undefined" && BarController.menuBarEditing
        outputKey: root.outputKey
        // Scene coordinates already belong to the full-width Dock window.
        outputOffsetX: 0
        outputOffsetY: root.outputHeight - root.bottomInset
        pullDirection: -1
        onSlotsChanged: root.publishSlots()
        onGapActiveChanged: root.publishSlots()
        onContextMenuRequested: anchorX => {
            root.popupController.setBottomInset(root.bottomInset)
            root.popupController.openBarContextMenu(Math.round(anchorX))
        }

        Indicators.NetworkIndicator {
            networkService: typeof NetworkService === "undefined" ? null : NetworkService
            popupController: root.popupController
            popupKind: 3
            popupBottomInset: root.bottomInset
            anchorItem: root
            anchorOffset: root.originX
            statusLayout: layout
            orderKey: "builtin:network"
            variant: layout.variantFor("builtin:network")
            editTitle: "Network"
            editGlyph: "󰖩"
            reorderable: true
        }
        Indicators.BluetoothIndicator {
            bluetoothService: typeof BluetoothService === "undefined" ? null : BluetoothService
            popupController: root.popupController
            popupKind: 4
            popupBottomInset: root.bottomInset
            anchorItem: root
            anchorOffset: root.originX
            statusLayout: layout
            orderKey: "builtin:bluetooth"
            editTitle: "Bluetooth"
            editGlyph: "󰂯"
            reorderable: true
        }
        Indicators.VolumeIndicator {
            audioService: typeof AudioService === "undefined" ? null : AudioService
            popupController: root.popupController
            popupKind: 5
            popupBottomInset: root.bottomInset
            anchorItem: root
            anchorOffset: root.originX
            statusLayout: layout
            orderKey: "builtin:volume"
            variant: layout.variantFor("builtin:volume")
            editTitle: "Volume"
            editGlyph: "󰕾"
            reorderable: true
        }
    }

    TrayItems.Tray {
        id: tray
        objectName: "taskbarTray"
        trayService: !root.showStatus || typeof StatusNotifierService === "undefined" ? null : StatusNotifierService
        popupController: root.popupController
        contextMenuController: root.contextMenuController
        surfaceContentItem: root
        outputKey: root.outputKey
        outputWidth: root.outputWidth
        outputHeight: root.outputHeight
        bottomInset: root.bottomInset
        menusAbove: true
        statusLeft: root.originX
        statusTop: root.originY
        outputOriginX: root.outputOriginX
        outputOriginY: root.outputOriginY
        statusLayout: layout
        visible: false
    }
}
