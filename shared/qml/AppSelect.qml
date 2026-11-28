import QtQuick
import QtQuick.Controls

// A drop-down: a capsule showing the current choice that opens a list.
// `options` are strings; `activated(index)` reports a choice.
Item {
    id: root

    property var theme: AppThemeDefault
    property var options: []
    property int currentIndex: 0
    property int maximumVisibleItems: 8
    readonly property bool open: list.visible
    signal activated(int index)

    implicitWidth: 150
    implicitHeight: 32
    opacity: enabled ? 1 : root.theme.opacityMuted
    activeFocusOnTab: enabled
    Accessible.role: Accessible.ComboBox
    Accessible.name: label.text
    Keys.onSpacePressed: if (enabled) list.open()

    Rectangle {
        anchors.fill: parent
        radius: root.theme.controlRadius
        color: area.containsMouse || list.visible ? root.theme.controlHoverFill : root.theme.controlSubtleFill
        border.width: 1
        border.color: root.activeFocus ? root.theme.accent : root.theme.cardBorder
        Behavior on color { ColorAnimation { duration: root.theme.animationFast } }
    }
    Text {
        id: label
        anchors { left: parent.left; right: chevron.left; leftMargin: 12; rightMargin: 6; verticalCenter: parent.verticalCenter }
        text: root.options[root.currentIndex] ?? ""
        elide: Text.ElideRight
        color: root.theme.textPrimary
        font: root.theme.typography.font("label")
    }
    ShellActionGlyph {
        id: chevron
        anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
        width: 12
        height: 12
        name: "chevron-down"
        color: root.theme.textSecondary
    }
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: list.visible ? list.close() : list.open()
    }

    Popup {
        id: list
        y: root.height + 4
        width: Math.max(root.width, 160)
        padding: 4
        background: Rectangle {
            radius: root.theme.radiusMedium
            color: root.theme.popupBg
            border.width: 1
            border.color: root.theme.cardBorder
        }
        contentItem: ListView {
            implicitHeight: Math.min(contentHeight, 32 * root.maximumVisibleItems)
            clip: true
            model: root.options
            boundsBehavior: Flickable.StopAtBounds
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 32
                radius: root.theme.radiusSmall
                color: index === root.currentIndex ? root.theme.selectedFill
                    : rowArea.containsMouse ? root.theme.rowHoverFill : "transparent"
                Text {
                    anchors { left: parent.left; right: parent.right; leftMargin: 10; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    text: modelData
                    elide: Text.ElideRight
                    color: root.theme.textPrimary
                    font: root.theme.typography.font("label")
                }
                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        list.close()
                        root.activated(index)
                    }
                }
            }
        }
    }
}
