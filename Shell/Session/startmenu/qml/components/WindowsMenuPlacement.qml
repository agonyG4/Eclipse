import QtQuick
import QtQuick.Window

QtObject {
    required property Item viewport
    required property Item menuPanel
    required property bool centered
    property bool exitToScreenEdge: false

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
        : tuck ? viewport.height - barTop + (taskbar && !centered ? 0 : 12) : 96

    readonly property real x: {
        let preferred
        if (edge === "left" && bar.width > 0)
            preferred = bar.x + bar.width + 12
        else if (edge === "right" && bar.width > 0)
            preferred = bar.x - menuPanel.width - 12
        else if (button.width > 0)
            preferred = button.x + (centered ? (button.width - menuPanel.width) / 2 : 0)
        else
            preferred = centered ? (viewport.width - menuPanel.width) / 2 : 0
        return Math.max(0, Math.min(viewport.width - menuPanel.width, Math.round(preferred)))
    }
    readonly property real y: edge !== "bottom" && button.height > 0
        ? Math.max(12, Math.min(viewport.height - menuPanel.height - 12,
            button.y + (button.height - menuPanel.height) / 2))
        : viewport.height - bottomGap - menuPanel.height
    readonly property real travel: exitToScreenEdge || tuck
        ? clipBottom - y + 2 : centered ? 56 : 40
}
