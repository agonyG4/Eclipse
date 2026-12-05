import QtQuick
import QtQuick.Layouts
Item {
    id: sr

    property var theme: AppThemeDefault
    property string label: ""
    property string sublabel: ""
    property int sublabelTextFormat: Text.AutoText
    property int labelTextFormat: Text.AutoText
    property bool   isLast:  false
    property bool   clickable: false
    property bool   controlBlocksRowClick: true

    // Theme colors
    property color textPrimary: sr.theme.textPrimary
    property color textSecondary: sr.theme.textSecondary
    property color cardBorder: sr.theme.rowDivider
    property color rowHoverBg: sr.theme.rowHoverFill

    default property alias control: slot.data

    Layout.fillWidth: true
    Layout.minimumWidth: 0
    activeFocusOnTab: sr.clickable
    Accessible.role: sr.clickable ? Accessible.Button : Accessible.StaticText
    Accessible.name: sr.label
    Accessible.description: sr.sublabel
    Keys.onReturnPressed: (event) => {
        if (sr.clickable) {
            sr.clicked()
            event.accepted = true
        }
    }
    Keys.onSpacePressed: (event) => {
        if (sr.clickable) {
            sr.clicked()
            event.accepted = true
        }
    }

    implicitWidth: parent ? parent.width : 200
    implicitHeight: Math.max(sr.sublabel !== "" ? sr.theme.rowHeightWithSublabel : sr.theme.rowHeight, rowLayout.implicitHeight + sr.theme.spacingMedium * 2)

    // Interactive subtle hover background
    Rectangle {
        id: bgHighlight
        anchors { fill: parent; leftMargin: sr.theme.spacingMicro; rightMargin: sr.theme.spacingMicro; topMargin: sr.theme.spacingTiny; bottomMargin: sr.theme.spacingTiny }
        radius: sr.theme.controlRadius
        color: rowArea.containsMouse && sr.clickable ? sr.rowHoverBg : "transparent"
        Behavior on color { ColorAnimation { duration: sr.theme.animationQuick; easing: Motion.curve("curves.standard") } }

        AppPressTint {

            theme: sr.theme
            anchors.fill: parent
            radius: parent.radius
            pressed: rowArea.pressed && sr.clickable
        }
    }

    RowLayout {
        id: rowLayout
        anchors { fill: parent; leftMargin: sr.theme.rowInset; rightMargin: sr.theme.rowInset }
        spacing: sr.theme.spacingLarge

        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: sr.theme.spacingMicro

            Text {
                text: sr.label;
                textFormat: sr.labelTextFormat
                color: sr.textPrimary;
                font.family: sr.theme.typography.role("label").family
                font.pixelSize: sr.theme.typography.role("label").pixelSize;
                font.letterSpacing: sr.theme.typography.role("label").letterSpacing
                lineHeight: sr.theme.typography.role("label").lineHeight
                lineHeightMode: Text.ProportionalHeight
                font.weight: sr.theme.rowLabelWeight >= 0 ? sr.theme.rowLabelWeight
                    : sr.theme.typography.role("label").weight
                Layout.fillWidth: true
                elide: Text.ElideRight
                // Subtle scale or translation could theoretically be added here
            }
            Text {
                visible: sr.sublabel !== "";
                text: sr.sublabel
                textFormat: sr.sublabelTextFormat
                color: sr.textSecondary;
                font.family: sr.theme.typography.role("caption").family
                font.pixelSize: sr.theme.typography.role("caption").pixelSize;
                font.letterSpacing: sr.theme.typography.role("caption").letterSpacing
                lineHeight: sr.theme.typography.role("caption").lineHeight
                lineHeightMode: Text.ProportionalHeight
                font.weight: sr.theme.typography.role("caption").weight
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
        }

        Item {
            id: slot
            implicitWidth:  children.length > 0 ? Math.max(children[0].implicitWidth, children[0].width)  : 0
            implicitHeight: children.length > 0 ? Math.max(children[0].implicitHeight, children[0].height) : 0
            Layout.preferredWidth: implicitWidth
            Layout.preferredHeight: implicitHeight
            Layout.maximumWidth: Math.max(0, sr.width - rowLayout.anchors.leftMargin - rowLayout.anchors.rightMargin)
            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
        }
    }

    Rectangle {
        visible: !sr.isLast
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right; leftMargin: sr.theme.rowInset }
        height: 1;
        color: sr.cardBorder
    }

    signal rightClicked(real x, real y)
    signal clicked()

    MouseArea {
        id: rowArea
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        propagateComposedEvents: true
        cursorShape: sr.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        function isOverControl(mouse) {
            if (!sr.controlBlocksRowClick)
                return false
            const p = mapToItem(slot, mouse.x, mouse.y)
            return p.x >= 0 && p.x <= slot.width && p.y >= 0 && p.y <= slot.height
        }
        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) {
                mouse.accepted = true
            } else if (rowArea.isOverControl(mouse)) {
                mouse.accepted = false
            } else if (sr.clickable) {
                mouse.accepted = true
            } else {
                mouse.accepted = false
            }
        }
        onClicked: (mouse) => {
            if (mouse.button === Qt.RightButton) {
                sr.rightClicked(mouse.x, mouse.y)
            } else if (rowArea.isOverControl(mouse)) {
                mouse.accepted = false
            } else if (sr.clickable) {
                sr.clicked()
            } else {
                mouse.accepted = false
            }
        }
        onReleased: (mouse) => {
            if (mouse.button !== Qt.RightButton && (!sr.clickable || rowArea.isOverControl(mouse))) {
                mouse.accepted = false
            }
        }
    }
}
