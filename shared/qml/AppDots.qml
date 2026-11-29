import QtQuick

// Fixed hit targets: animating the indicator never moves the target.
Row {
    id: dots
    property var theme: AppThemeDefault
    property int count: 0
    property int currentIndex: -1
    property var labels: []
    property real dotSize: theme.spacingSmall
    property real selectedWidth: dotSize * 3
    property real targetSize: Math.max(24, selectedWidth + 4)
    property color selectedColor: theme.textPrimary
    property color unselectedColor: theme.textTertiary
    signal activated(int index)
    spacing: theme.spacingTiny
    visible: count > 1

    Repeater {
        model: Math.max(0, dots.count)
        delegate: Item {
            id: target
            required property int index
            width: dots.targetSize
            height: dots.targetSize
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: dots.labels[index] || qsTr("Page %1").arg(index + 1)
            Accessible.selected: index === dots.currentIndex
            Accessible.onPressAction: dots.activated(index)
            Keys.onSpacePressed: dots.activated(index)
            Keys.onReturnPressed: dots.activated(index)
            AppDot {
                anchors.centerIn: parent
                theme: dots.theme
                width: target.index === dots.currentIndex ? dots.selectedWidth : dots.dotSize
                height: dots.dotSize
                color: target.index === dots.currentIndex ? dots.selectedColor : dots.unselectedColor
            }
            TapHandler { onTapped: dots.activated(target.index) }
        }
    }
}
