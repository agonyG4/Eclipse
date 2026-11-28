import QtQuick

// The Astrea switch (as in Settings), with an optional leading label.
// `toggled(checked)` reports the requested state; the owner stores it.
Item {
    id: root

    property var theme: AppThemeDefault
    property bool checked: false
    property string text: ""
    signal toggled(bool checked)

    implicitWidth: row.implicitWidth
    implicitHeight: 32
    opacity: enabled ? 1 : root.theme.opacityMuted
    activeFocusOnTab: enabled
    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checked: checked
    Keys.onSpacePressed: if (enabled) root.toggled(!root.checked)

    Row {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.text !== ""
            text: root.text
            color: root.theme.textSecondary
            font: root.theme.typography.font("label")
        }
        Item {
            width: 40
            height: 24
            Rectangle {
                id: track
                anchors.centerIn: parent
                width: 36
                height: 20
                radius: 10
                color: root.checked ? root.theme.accent
                    : (root.theme.isLight ? Qt.rgba(0, 0, 0, 0.18) : Qt.rgba(1, 1, 1, 0.18))
                Behavior on color { ColorAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") } }
            }
            Rectangle {
                // The knob stretches toward its travel while pressed.
                width: area.pressed ? 18 : 14
                height: 14
                radius: 7
                color: "#ffffff"
                anchors.verticalCenter: track.verticalCenter
                x: track.x + (root.checked ? track.width - width - 3 : 3)
                Behavior on x { NumberAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") } }
                Behavior on width { NumberAnimation { duration: root.theme.animationQuick } }
            }
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: root.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled(!root.checked)
    }
}
