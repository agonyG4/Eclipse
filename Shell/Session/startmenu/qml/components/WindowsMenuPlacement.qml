import QtQuick
import QtQuick.Window

QtObject {
    required property Item viewport
    required property Item menuPanel
    required property bool centered
    property bool exitToScreenEdge: false
    // Keep a margin from the bar and the screen edge instead of sitting flush.
    property bool floating: false
    readonly property real edgeInset: floating ? 12 : 0

    readonly property bool hasDock: typeof DockController !== "undefined" && !!DockController
    readonly property bool taskbar: hasDock && DockController.taskbar
    readonly property string edge: hasDock && !taskbar ? DockController.position : "bottom"
    readonly property var window: viewport.Window.window
    readonly property rect button: window && window.startButtonRect
        ? window.startButtonRect : Qt.rect(0, 0, 0, 0)
    readonly property rect bar: window && window.startBarRect
        ? window.startBarRect : Qt.rect(0, 0, 0, 0)
    readonly property real barTop: edge === "bottom" && bar.height > 0
        ? bar.y : viewport.height - (taskbar ? DockController.taskbarHeight : 0)
    readonly property real clipBottom: exitToScreenEdge ? viewport.height : barTop
    readonly property bool tuck: barTop < viewport.height
    readonly property real bottomGap: edge !== "bottom" ? 12
        : tuck ? viewport.height - barTop + (taskbar && !centered && !floating ? 0 : 12) : 96

    readonly property real x: {
        if (!taskbar)
            return Math.max(0, Math.round((viewport.width - menuPanel.width) / 2))
        const preferred = button.width > 0
            ? button.x + (centered ? (button.width - menuPanel.width) / 2 : 0)
            : centered ? (viewport.width - menuPanel.width) / 2 : 0
        return Math.max(edgeInset, Math.min(viewport.width - menuPanel.width - edgeInset, Math.round(preferred)))
    }
    readonly property real y: viewport.height - bottomGap - menuPanel.height
    readonly property real travel: exitToScreenEdge || tuck
        ? clipBottom - y + 2 : centered ? 56 : 40
}
