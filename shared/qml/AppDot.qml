import QtQuick

// Common animated indicator for the Dock and selectable page indicators.
Rectangle {
    id: dot
    property var theme: AppThemeDefault
    property bool shown: true
    property int indicatorDuration: theme.animationNormal
    radius: Math.min(width, height) / 2
    color: theme.textSecondary
    visible: opacity > 0
    opacity: shown ? 1 : 0
    scale: shown ? 1 : 0.2
    Behavior on opacity { NumberAnimation { duration: dot.indicatorDuration; easing: Motion.curve("curves.outCubic") } }
    Behavior on scale { NumberAnimation { duration: dot.indicatorDuration; easing: Motion.curve("curves.outBack") } }
    Behavior on width { NumberAnimation { duration: dot.indicatorDuration; easing: Motion.curve("curves.outCubic") } }
    Behavior on height { NumberAnimation { duration: dot.indicatorDuration; easing: Motion.curve("curves.outCubic") } }
    Behavior on color { ColorAnimation { duration: dot.indicatorDuration; easing: Motion.curve("curves.outCubic") } }
}
