import QtQuick
import QtQuick.Window
import "components"

Window {
    id: window

    title: qsTr("Astrea Dock")
    // Output geometry is supplied by the C++ layer-shell surface. The Dock
    // window is a fixed transparent envelope; these properties describe the
    // output-local coordinate space used by its context-menu anchors.
    property string outputKey: ""
    property int outputWidth: 1
    property int outputHeight: 1
    property int outputOriginX: 0
    property int outputOriginY: 0
    // Set by the shell: this output's top-bar popup controller.
    property var barPopupController: null
    readonly property var windowPreviewService:
        typeof DockWindowPreviewService === "undefined" ? null : DockWindowPreviewService
    readonly property var windowPreviewInputRegion:
        typeof DockWindowPreviewInputRegion === "undefined" ? null : DockWindowPreviewInputRegion
    visible: false
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowStaysOnTopHint
    width: panel ? panel.surfaceWidth : 1
    height: panel ? panel.surfaceHeight : 1

    // The Dock style picks the panel: the floating Dock or the full-width
    // taskbar. Each owns the window's input region and minimize anchors
    // while it is loaded.
    readonly property bool taskbarStyle: DockController.taskbar
    readonly property Item panel: window.taskbarStyle ? taskbarLoader.item : dockLoader.item

    function startMenuAnchor() {
        if (!panel)
            return {}
        return {
            startButtonRect: taskbarStyle ? panel.startButtonRect() : Qt.rect(0, 0, 0, 0),
            startBarRect: panel.startBarRect
        }
    }

    Loader {
        id: dockLoader
        active: !window.taskbarStyle
        anchors.centerIn: parent
        sourceComponent: DockPanel {
            objectName: "dockPanel"
            contextMenuController: ContextMenuController
            dockSurfaceGeometry: DockSurfaceGeometry
            dockTooltipSurface: tooltipSurface
            dockWindowPreviewSurface: windowPreviewSurface
            dockWindowPreviewService: window.windowPreviewService
            inputRegionBridge: DockInputRegionBridge
            outputKey: window.outputKey
            outputWidth: window.outputWidth
            outputHeight: window.outputHeight
            outputOriginX: window.outputOriginX
            outputOriginY: window.outputOriginY
            onReorderRequested: function(desktopFileName, targetPinIndex) {
                DockController.movePinned(desktopFileName, targetPinIndex)
            }
            onPinRequested: function(desktopFileName, targetPinIndex) {
                DockController.pinAt(desktopFileName, targetPinIndex)
            }
            onUnpinRequested: function(desktopFileName) {
                DockController.setPinned(desktopFileName, false)
            }
        }
    }

    Loader {
        id: taskbarLoader
        active: window.taskbarStyle
        anchors.fill: parent
        sourceComponent: TaskbarPanel {
            objectName: "taskbarPanel"
            barPopupController: window.barPopupController
            contextMenuController: ContextMenuController
            dockTooltipSurface: tooltipSurface
            dockWindowPreviewSurface: windowPreviewSurface
            dockWindowPreviewService: window.windowPreviewService
            dockSurfaceGeometry: DockSurfaceGeometry
            inputRegionBridge: DockInputRegionBridge
            outputKey: window.outputKey
            outputWidth: window.outputWidth
            outputHeight: window.outputHeight
            outputOriginX: window.outputOriginX
            outputOriginY: window.outputOriginY
        }
    }

    DockTooltipSurface {
        id: tooltipSurface
        outputKey: window.outputKey
        outputWidth: window.outputWidth
        outputHeight: window.outputHeight
        outputOriginX: window.outputOriginX
        outputOriginY: window.outputOriginY
    }

    DockWindowPreviewSurface {
        id: windowPreviewSurface
        outputKey: window.outputKey
        outputWidth: window.outputWidth
        outputHeight: window.outputHeight
        outputOriginX: window.outputOriginX
        outputOriginY: window.outputOriginY
        dockPanel: window.panel
        minimumEntries: window.taskbarStyle ? 1 : 2
        previewService: window.windowPreviewService
        dockSurfaceGeometry: DockSurfaceGeometry
        inputRegionBridge: window.windowPreviewInputRegion
    }

}
