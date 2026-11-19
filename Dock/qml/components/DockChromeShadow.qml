import QtQuick
import QtQuick.Effects

// macOS casts a soft shadow around the Dock, only outside the plate
// (measured on a Sequoia capture: ~17 % black at the edge, ~4 % 0.4 tile
// out, gone by ~1 tile). The glass stays untouched: the shadow is masked
// away inside the chrome's rounded rect.
Item {
    id: root
    required property Rectangle chrome
    required property real reach
    required property bool lightMaterial

    x: chrome.x - reach
    y: chrome.y - reach
    width: chrome.width + 2 * reach
    height: chrome.height + 2 * reach
    visible: chrome.visible

    Item {
        id: dockShadow
        objectName: "dockShadow"
        anchors.fill: parent
        layer.enabled: visible
        layer.effect: MultiEffect {
            maskEnabled: true
            maskInverted: true
            maskSource: dockShadowMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        RectangularShadow {
            x: root.reach
            y: root.reach
            width: root.chrome.width
            height: root.chrome.height
            radius: root.chrome.radius
            blur: root.reach * 0.8
            color: Qt.rgba(0, 0, 0, root.lightMaterial ? 0.3 : 0.38)
        }
    }
    Item {
        id: dockShadowMask
        anchors.fill: parent
        visible: false
        layer.enabled: root.visible
        Rectangle {
            x: root.reach
            y: root.reach
            width: root.chrome.width
            height: root.chrome.height
            radius: root.chrome.radius
            antialiasing: true
            color: "black"
        }
    }
}
