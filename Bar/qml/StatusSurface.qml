import QtQuick
import QtQuick.Window
import Astrea.Effects
import "components"

Window {
    id: window

    ShellBarTheme { id: theme }

    BackdropEffectRegions {
        id: backdropRegions
        anchors.fill: parent
        enabled: theme.isFrosted

        BackdropRegion {
            item: statusPill
            enabled: statusPill.visible
            radius: statusPill.surfaceRadius
        }
    }

    property var clockService: null
    property var audioService: null
    property var networkService: null
    property var bluetoothService: null
    property var statusNotifierService: null
    property var contextMenuController: null
    property string outputKey: ""
    property var trayTooltipSurface: null
    property var popupController: null
    property var barGeometry: null
    property var barController: null
    property var workspaceModel: null
    property int outputWidth: 1
    property int outputHeight: 1
    property int outputOriginX: 0
    property int outputOriginY: 0
    property int launcherWidth: 48
    property int statusLeft: barGeometry
        ? barGeometry.statusLeft(outputWidth, statusPill.width) : 0
    property real clockIndicatorLocalX: statusPill.mapFromItem(clock, clock.width / 2, 0).x
    property int clockAnchorX: barGeometry
        ? barGeometry.statusAnchorX(outputWidth, statusPill.width,
            Math.round(clockIndicatorLocalX))
        : 0
    visible: false
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowStaysOnTopHint
    width: statusPill.width
    height: barGeometry ? barGeometry.pillHeight : 36

    function openBarMenu(anchorX) {
        if (!window.popupController || !window.barController
                || window.barController.menuBarEditing)
            return
        window.popupController.openBarContextMenu(window.statusLeft + Math.round(anchorX))
    }

    // Shares the visible items' output-space slots with the edit gallery, which
    // lives in another window and needs them to place a dragged-in item.
    function publishSlots() {
        const store = window.barController ? window.barController.statusOrderStore : null
        if (!store || !store.publishBarLayout || !window.barGeometry)
            return
        const slots = statusItemLayout.slotGeometry()
        const origin = statusItemLayout.mapToItem(null, 0, 0).x + window.statusLeft
        store.publishBarLayout(window.outputKey, slots.keys,
                               slots.lefts.map(value => value + origin),
                               slots.rights.map(value => value + origin),
                               window.statusLeft, window.statusLeft + statusPill.width,
                               window.barGeometry.topMargin + window.barGeometry.pillHeight)
    }
    onStatusLeftChanged: publishSlots()
    Component.onCompleted: publishSlots()

    // Right-click on the pill's empty space opens the menu bar menu. Items sit
    // above it and handle their own clicks.
    MouseArea {
        objectName: "statusPillContextArea"
        anchors.fill: statusPill
        z: -1
        acceptedButtons: Qt.RightButton
        onClicked: mouse => window.openBarMenu(mouse.x)
    }

    BarSegment {
        id: statusPill
        objectName: "statusPill"
        interactive: false
        horizontalPadding: barGeometry ? barGeometry.sidePadding : 10
        spacing: 0
        clip: true
        fixedWidth: barGeometry
            ? barGeometry.statusWidth(outputWidth, launcherWidth, Math.round(implicitWidth))
            : 0

        StatusItemLayout {
            id: statusItemLayout
            orderStore: window.barController ? window.barController.statusOrderStore : null
            popupController: window.popupController
            hiddenKeys: orderStore ? orderStore.hidden : []
            menuBarEditable: !!window.barController && !!orderStore && !!window.popupController
            editing: !!window.barController && !!window.barController.menuBarEditing
            onContextMenuRequested: anchorX => window.openBarMenu(anchorX)
            onSlotsChanged: window.publishSlots()

            NetworkIndicator {
                networkService: window.networkService
                popupController: window.popupController
                popupKind: 3
                anchorItem: statusPill
                anchorOffset: window.statusLeft
                statusLayout: statusItemLayout
                orderKey: "builtin:network"
                variant: statusItemLayout.variantFor("builtin:network")
                editTitle: "Network"
                editGlyph: "󰖩"
                reorderable: true
            }
            BluetoothIndicator {
                bluetoothService: window.bluetoothService
                popupController: window.popupController
                popupKind: 4
                anchorItem: statusPill
                anchorOffset: window.statusLeft
                statusLayout: statusItemLayout
                orderKey: "builtin:bluetooth"
                editTitle: "Bluetooth"
                editGlyph: "󰂯"
                reorderable: true
            }
            VolumeIndicator {
                audioService: window.audioService
                popupController: window.popupController
                popupKind: 5
                anchorItem: statusPill
                anchorOffset: window.statusLeft
                statusLayout: statusItemLayout
                orderKey: "builtin:volume"
                variant: statusItemLayout.variantFor("builtin:volume")
                editTitle: "Volume"
                editGlyph: "󰕾"
                reorderable: true
            }
            Clock {
                id: clock
                clockService: window.clockService
                variant: statusItemLayout.variantFor("builtin:clock")
                statusLayout: statusItemLayout
            }
        }

        Tray {
            id: tray
            objectName: "tray"
            trayService: window.statusNotifierService
            popupController: window.popupController
            contextMenuController: window.contextMenuController
            surfaceContentItem: window.contentItem
            outputKey: window.outputKey
            tooltipSurface: window.trayTooltipSurface
            barGeometry: window.barGeometry
            outputWidth: window.outputWidth
            statusLeft: window.statusLeft
            outputOriginX: window.outputOriginX
            outputOriginY: window.outputOriginY
            statusTop: window.barGeometry ? window.barGeometry.topMargin : 5
            statusLayout: statusItemLayout
        }
    }
    // Insertion marker while an item is dragged in from the gallery.
    Rectangle {
        objectName: "statusDropIndicator"
        readonly property var store: window.barController ? window.barController.statusOrderStore : null
        visible: !!store && store.dropActive && store.dropOutput === window.outputKey
        x: (store ? store.dropIndicatorX : 0) - window.statusLeft - width / 2
        y: 4
        z: 10
        width: 3
        height: window.height - 8
        radius: 1.5
        color: theme.shellTextActive
    }
}
