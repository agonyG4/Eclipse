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

            NetworkIndicator {
                networkService: window.networkService
                popupController: window.popupController
                popupKind: 3
                anchorItem: statusPill
                anchorOffset: window.statusLeft
                statusLayout: statusItemLayout
                orderKey: "builtin:network"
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
                editTitle: "Volume"
                editGlyph: "󰕾"
                reorderable: true
            }
            Clock {
                id: clock
                clockService: window.clockService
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
}
