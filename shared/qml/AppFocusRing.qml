import QtQuick

// Keyboard focus indicator for custom controls. Place it as a child of the
// control and bind `active` to its focus; it outlines `target` (the parent by
// default) with the theme's focus ring, set off by a gap so it reads on any
// fill. It paints nothing and takes no input while inactive.
//
//     AppFocusRing { theme: root.theme; active: root.activeFocus; controlRadius: root.radius }
//
// For a control whose visible shape is a child (a switch track inside a larger
// hit area), point `target` at that child.
Rectangle {
    id: ring

    property var theme: AppThemeDefault
    property bool active: false
    property Item target: parent
    // Corner radius of the shape being outlined; the ring stays concentric.
    property real controlRadius: 0

    readonly property real offset: theme.focusRingGap + theme.focusRingWidth
    // A target that is the parent sits at 0,0 in the ring's coordinates; a
    // sibling target sits at its own x,y.
    readonly property bool outlinesParent: target === parent

    x: (outlinesParent ? 0 : target.x) - offset
    y: (outlinesParent ? 0 : target.y) - offset
    width: target.width + offset * 2
    height: target.height + offset * 2
    radius: controlRadius + offset
    color: "transparent"
    border.width: theme.focusRingWidth
    border.color: theme.focusRing
    antialiasing: true
    z: 1

    opacity: active ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: ring.theme.animationMicro; easing.type: Easing.OutCubic } }
}
