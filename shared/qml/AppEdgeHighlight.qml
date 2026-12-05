import QtQuick

// A 1 px line of light along the top edge of a rounded surface, following
// its corners. Fill the surface with it; it draws nothing when `color` is
// transparent, which is the stock theme.
Item {
    id: edge

    property var theme: AppThemeDefault
    property color color: theme.edgeHighlight
    property real radius: 0

    visible: color.a > 0
    height: Math.max(1, radius)
    clip: true
    enabled: false

    Rectangle {
        width: edge.width
        height: edge.parent ? edge.parent.height : edge.height
        radius: edge.radius
        color: "transparent"
        border.width: 1
        border.color: edge.color
        antialiasing: true
    }
}
