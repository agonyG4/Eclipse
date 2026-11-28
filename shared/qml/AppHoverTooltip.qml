import QtQuick
import QtQuick.Controls
// Reusable Eclipse hover hint. Uses the same material, typography and motion
// as Settings controls, rather than the Qt Quick Controls native ToolTip.
Popup {
    id: root

    property var theme: AppThemeDefault
    objectName: "astreaHoverTooltip"
    property Item targetItem: null
    property bool requested: false
    property string label: ""
    parent: Overlay.overlay
    modal: false
    focus: false
    closePolicy: Popup.NoAutoClose
    padding: 0
    width: Math.min(280, tooltipText.implicitWidth + 20)
    height: Math.max(28, tooltipText.implicitHeight + 12)

    function placeTooltip() {
        if (!targetItem || !parent)
            return
        const point = targetItem.mapToItem(parent, targetItem.width / 2, 0)
        x = Math.max(8, Math.min(point.x - width / 2, parent.width - width - 8))
        const above = point.y - height - 7
        y = above >= 8 ? above : Math.min(parent.height - height - 8,
                                         point.y + targetItem.height + 7)
    }

    function cancelTooltip() {
        showDelay.stop()
        if (visible)
            close()
    }

    onRequestedChanged: {
        if (requested && label.length > 0 && targetItem)
            showDelay.restart()
        else
            cancelTooltip()
    }
    onTargetItemChanged: cancelTooltip()
    onLabelChanged: if (!label.length) cancelTooltip()

    Timer {
        id: showDelay
        interval: 480
        repeat: false
        onTriggered: {
            if (root.requested && root.targetItem) {
                root.placeTooltip()
                root.open()
            }
        }
    }

    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: root.theme.animationQuick
            easing: Motion.curve("curves.outCubic")
        }
    }
    exit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1
            to: 0
            duration: root.theme.animationQuick
            easing: Motion.curve("curves.inCubic")
        }
    }
    background: Rectangle {
        radius: root.theme.controlRadius
        color: Qt.rgba(root.theme.popupBg.r,
                       root.theme.popupBg.g,
                       root.theme.popupBg.b,
                       Math.max(0.96, root.theme.popupBg.a))
        border.width: 1
        border.color: root.theme.cardBorder
    }
    contentItem: Text {
        id: tooltipText
        objectName: "astreaHoverTooltipLabel"
        text: root.label
        width: Math.min(260, implicitWidth)
        color: root.theme.textPrimary
        font.family: root.theme.typography.role("caption").family
        font.pixelSize: root.theme.typography.role("caption").pixelSize
        lineHeight: root.theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
        font.letterSpacing: root.theme.typography.role("caption").letterSpacing
        font.weight: root.theme.typography.role("caption").weight
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
    }
}
