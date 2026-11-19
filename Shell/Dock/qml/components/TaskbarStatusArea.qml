import QtQuick
import "../../../Bar/qml" as BarQml
import "../../../Bar/qml/components" as Bar

// The top bar's status icons (network, Bluetooth, volume and the app tray)
// hosted by the taskbar. They share the top bar's persisted order, so
// press-and-hold then drag reorders them in both places; keys listed in
// hiddenKeys stay out of the taskbar.
Item {
    id: root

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

    Bar.StatusItemLayout {
        id: layout
        objectName: "taskbarStatusLayout"
        scale: root.iconScale
        transformOrigin: Item.TopLeft
        orderStore: typeof BarController !== "undefined" && BarController
            ? BarController.statusOrderStore : null
        popupController: root.popupController
        hiddenKeys: root.hiddenKeys

        Bar.NetworkIndicator {
            networkService: typeof NetworkService === "undefined" ? null : NetworkService
            popupController: root.popupController
            popupKind: 3
            popupBottomInset: root.bottomInset
            anchorItem: root
            anchorOffset: root.originX
            statusLayout: layout
            orderKey: "builtin:network"
            reorderable: true
        }
        Bar.BluetoothIndicator {
            bluetoothService: typeof BluetoothService === "undefined" ? null : BluetoothService
            popupController: root.popupController
            popupKind: 4
            popupBottomInset: root.bottomInset
            anchorItem: root
            anchorOffset: root.originX
            statusLayout: layout
            orderKey: "builtin:bluetooth"
            reorderable: true
        }
        Bar.VolumeIndicator {
            audioService: typeof AudioService === "undefined" ? null : AudioService
            popupController: root.popupController
            popupKind: 5
            popupBottomInset: root.bottomInset
            anchorItem: root
            anchorOffset: root.originX
            statusLayout: layout
            orderKey: "builtin:volume"
            reorderable: true
        }
    }

    BarQml.Tray {
        id: tray
        objectName: "taskbarTray"
        trayService: typeof StatusNotifierService === "undefined" ? null : StatusNotifierService
        popupController: root.popupController
        contextMenuController: root.contextMenuController
        surfaceContentItem: root
        outputKey: root.outputKey
        outputWidth: root.outputWidth
        statusLeft: root.originX
        statusTop: root.originY
        outputOriginX: root.outputOriginX
        outputOriginY: root.outputOriginY
        statusLayout: layout
        visible: false
    }
}
