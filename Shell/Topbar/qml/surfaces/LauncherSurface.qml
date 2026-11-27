import QtQuick
import QtQuick.Window
import Astrea.Effects
import "../components"
import "../indicators"
import "../editing"

// The left side of the menu bar: the Astrea logo (fixed, like the Apple
// menu), then the items placed on the left in Edit Menu Bar. By default that
// is the workspace dots; any of the shell's own items can live here instead
// of on the right.
Window {
    id: window

    property var barController: null
    property var popupController: null
    property var workspaceModel: null
    property var clockService: null
    property var audioService: null
    property var networkService: null
    property var bluetoothService: null
    property var barGeometry: null
    property string outputKey: ""
    property int outputWidth: 1
    property int outputHeight: 1
    property int leftMargin: barGeometry ? barGeometry.launcherLeftMargin : 8
    property string logoSource: "qrc:/qt/qml/Astrea/Shell/Bar/assets/astrea.png"
    readonly property var store: barController ? barController.statusOrderStore : null
    readonly property int launcherVisualWidth: Math.max(48, launcherPill.width)
    // The workspace dots reserve room for more workspaces so the surface does
    // not resize as workspaces come and go.
    readonly property int workspaceReserve: workspaceIndicator.parent === leftItems.contentItem
        ? Math.max(0, workspaceIndicator.strip.reservedWidth - workspaceIndicator.strip.stableWidth)
        : 0
    readonly property int launcherSurfaceWidth: launcherVisualWidth + workspaceReserve
    visible: false
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowStaysOnTopHint
    width: launcherSurfaceWidth
    height: barGeometry ? barGeometry.pillHeight : 36

    ShellBarTheme { id: theme }

    function openBarMenu(anchorX) {
        if (!window.popupController || !window.barController
                || window.barController.menuBarEditing)
            return
        window.popupController.setBottomInset(0)
        window.popupController.openBarContextMenu(window.leftMargin + Math.round(anchorX))
    }

    // Shares the left items' output-space slots with the edit gallery.
    function publishSlots() {
        if (!window.visible || !window.store || !window.store.publishBarLayout || !window.barGeometry)
            return
        if (leftItems.gapActive)
            return
        const slots = leftItems.slotGeometry()
        const origin = leftItems.mapToItem(null, 0, 0).x + window.leftMargin
        window.store.publishBarLayout(window.outputKey, slots.keys,
                                      slots.lefts.map(value => value + origin),
                                      slots.rights.map(value => value + origin),
                                      origin, window.leftMargin + launcherPill.width,
                                      window.barGeometry.topMargin + window.barGeometry.pillHeight,
                                      window.barGeometry.topMargin, "left")
    }
    Component.onCompleted: publishSlots()
    onVisibleChanged: if (visible) publishSlots()

    BackdropEffectRegions {
        id: backdropRegions
        anchors.fill: parent
        enabled: theme.isFrosted

        analyticCoverage: RoundedBackdropCoverage {
            item: launcherPill.surface
            cornerRadius: launcherPill.surfaceRadius
            active: launcherPill.visible
        }

        BackdropRegion {
            item: launcherPill.surface
            enabled: launcherPill.visible
            radius: launcherPill.surfaceRadius
        }
    }

    // Right-click on the pill's empty space opens the menu bar menu.
    MouseArea {
        objectName: "launcherPillContextArea"
        anchors.fill: launcherPill
        z: -1
        acceptedButtons: Qt.RightButton
        onClicked: mouse => window.openBarMenu(mouse.x)
    }

    BarSegment {
        id: launcherPill
        objectName: "launcherPill"
        interactive: false
        spacing: theme.spacing
        horizontalPadding: barGeometry ? barGeometry.sidePadding : 10
        trailingInset: leftItems.gapPending
        onWidthChanged: window.publishSlots()

        TopbarIndicator {
            id: logoButton
            objectName: "logoButton"
            popupController: window.popupController
            popupKind: 1
            anchorItem: launcherPill
            anchorOffset: barGeometry ? barGeometry.launcherLeftMargin : 8
            fixedWidth: 28
            height: 28
            // A Row only places children horizontally: centre the logo in it.
            y: parent ? (parent.height - height) / 2 : 0
            backgroundMargin: 0
            backgroundRadius: theme.shellRadiusMedium

            Image {
                id: logoImage
                objectName: "logoImage"
                source: window.logoSource
                sourceSize.width: 18
                sourceSize.height: 18
                width: 18
                height: 18
                fillMode: Image.PreserveAspectFit
                smooth: true
                opacity: theme.opacityMuted
            }
        }

        StatusItemLayout {
            id: leftItems
            objectName: "leftItemLayout"
            anchors.verticalCenter: parent.verticalCenter
            orderStore: window.store
            popupController: window.popupController
            hiddenKeys: orderStore ? orderStore.hidden : []
            side: "left"
            leftKeys: orderStore ? orderStore.leftItems : ["builtin:workspaces"]
            menuBarEditable: !!window.barController && !!orderStore && !!window.popupController
            editing: !!window.barController && !!window.barController.menuBarEditing
            outputKey: window.outputKey
            outputOffsetX: window.leftMargin
            outputOffsetY: window.barGeometry ? window.barGeometry.topMargin : 0
            onContextMenuRequested: anchorX => window.openBarMenu(anchorX)
            onSlotsChanged: window.publishSlots()
            onGapActiveChanged: window.publishSlots()

            WorkspaceIndicator {
                id: workspaceIndicator
                workspaceModel: window.workspaceModel
                workspaceController: window.barController ? window.barController.workspaceController : null
                statusLayout: leftItems
            }
            NetworkIndicator {
                networkService: window.networkService
                popupController: window.popupController
                popupKind: 3
                anchorItem: launcherPill
                anchorOffset: window.leftMargin
                statusLayout: leftItems
                orderKey: "builtin:network"
                variant: leftItems.variantFor("builtin:network")
                editTitle: "Network"
                editGlyph: "󰖩"
                reorderable: true
            }
            BluetoothIndicator {
                bluetoothService: window.bluetoothService
                popupController: window.popupController
                popupKind: 4
                anchorItem: launcherPill
                anchorOffset: window.leftMargin
                statusLayout: leftItems
                orderKey: "builtin:bluetooth"
                editTitle: "Bluetooth"
                editGlyph: "󰂯"
                reorderable: true
            }
            VolumeIndicator {
                audioService: window.audioService
                popupController: window.popupController
                popupKind: 5
                anchorItem: launcherPill
                anchorOffset: window.leftMargin
                statusLayout: leftItems
                orderKey: "builtin:volume"
                variant: leftItems.variantFor("builtin:volume")
                editTitle: "Volume"
                editGlyph: "󰕾"
                reorderable: true
            }
            MicrophoneIndicator {
                audioService: window.audioService
                popupController: window.popupController
                anchorItem: launcherPill
                anchorOffset: window.leftMargin
                statusLayout: leftItems
            }
            DisplayIndicator {
                displayControls: typeof DisplayControls !== "undefined" ? DisplayControls : null
                popupController: window.popupController
                anchorItem: launcherPill
                anchorOffset: window.leftMargin
                statusLayout: leftItems
            }
            Clock {
                clockService: window.clockService
                variant: leftItems.variantFor("builtin:clock")
                statusLayout: leftItems
            }
        }
    }

    BarDropMarker {
        store: window.store
        outputKey: window.outputKey
        side: "left"
        originX: window.leftMargin
        barHeight: window.height
    }
}
