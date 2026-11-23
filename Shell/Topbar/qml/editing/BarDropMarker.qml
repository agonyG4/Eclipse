import QtQuick
import "../components"

// Insertion marker while an item is dragged in from the edit gallery: an
// accent capsule that glides between slots and fades in and out. One per side
// of the bar; `originX` is the surface's left edge in output coordinates.
Rectangle {
    id: marker
    objectName: "statusDropIndicator"

    ShellBarTheme { id: theme }

    property var store: null
    property string outputKey: ""
    property string side: "right"
    property real originX: 0
    property real barHeight: 36

    // The bar opens a gap for an incoming item of known width; the marker is
    // only the fallback for drops that cannot (the item is already in the bar).
    readonly property bool shown: !!store && store.dropActive && store.dropOutput === outputKey
        && store.dropGapWidth <= 0
        && (store.dropSide === side || (store.dropSide === "" && side === "right"))
    visible: shown || opacity > 0.01
    opacity: shown ? 1 : 0
    x: (store ? store.dropIndicatorX : 0) - originX - width / 2
    y: (barHeight - height) / 2
    z: 10
    width: 3
    height: shown ? barHeight - 12 : 6
    radius: 1.5
    color: theme.shellIconAccent
    Behavior on x {
        enabled: marker.opacity > 0.01
        SpringAnimation { spring: 7; damping: 0.55; epsilon: 0.25 }
    }
    Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
    Behavior on height { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

    // Soft glow so the marker reads on any wallpaper.
    Rectangle {
        z: -1
        anchors.centerIn: parent
        width: parent.width + 6
        height: parent.height + 6
        radius: width / 2
        color: Qt.rgba(theme.shellIconAccent.r, theme.shellIconAccent.g,
                       theme.shellIconAccent.b, 0.28)
    }
}
