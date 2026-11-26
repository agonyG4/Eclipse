import QtQuick

// macOS press feedback: darken the instant a control is pressed and ease
// back on release. Fill the control and match its corner radius.
Rectangle {
    id: tint

    property var theme: AppThemeDefault
    property bool pressed: false
    // Accent-filled controls need a deeper shade to read as pressed.
    property bool onAccent: false

    color: onAccent ? Qt.rgba(0, 0, 0, 0.18)
        : tint.theme.themeMode === 1 ? Qt.rgba(0, 0, 0, 0.08)
        : Qt.rgba(1, 1, 1, 0.08)
    opacity: 0

    onPressedChanged: {
        if (pressed) {
            release.stop()
            opacity = 1
        } else {
            release.restart()
        }
    }

    NumberAnimation {
        id: release
        target: tint
        property: "opacity"
        to: 0
        duration: tint.theme.animationNormal
        easing: Motion.curve("curves.standard")
    }
}
