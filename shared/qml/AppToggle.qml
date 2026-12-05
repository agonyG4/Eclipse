import QtQuick
Item {
    id: toggle

    property var theme: AppThemeDefault
    implicitWidth: Math.max(48, theme.toggleTrackWidth + 8)
    implicitHeight: Math.max(32, theme.toggleTrackHeight + 8)
    width: implicitWidth
    height: implicitHeight
    property bool checked: false
    property string accessibleName: ""
    signal toggled(bool targetChecked)

    // Focus arrives by Tab (or an explicit forceActiveFocus), never by merely
    // being enabled: that left a stray ring on whichever switch loaded last.
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: accessibleName

    Keys.onSpacePressed: function(event) {
        event.accepted = true
        if (toggle.enabled)
            toggle.toggled(!toggle.checked)
    }
    Keys.onReturnPressed: function(event) {
        event.accepted = true
        if (toggle.enabled)
            toggle.toggled(!toggle.checked)
    }
    Keys.onEnterPressed: function(event) {
        event.accepted = true
        if (toggle.enabled)
            toggle.toggled(!toggle.checked)
    }

    opacity: enabled ? 1.0 : theme.opacityMuted
    Behavior on opacity { NumberAnimation { duration: toggle.theme.animationMicro } }

    Rectangle {
        id: track
        width: toggle.theme.toggleTrackWidth
        height: toggle.theme.toggleTrackHeight
        radius: toggle.theme.polished ? height / 2 : toggle.theme.controlRadius
        anchors.centerIn: parent
        color: toggle.checked ? toggle.theme.accent : toggle.theme.toggleTrackOff
        Behavior on color { ColorAnimation { duration: toggle.theme.animationFast; easing: Motion.curve("curves.standard") } }
    }

    Rectangle {
        id: knob
        readonly property real inset: (track.height - height) / 2
        // The knob stretches toward its travel while pressed, like macOS.
        width: toggleArea.pressed ? height + 4 : height
        height: toggle.theme.toggleKnobSize
        radius: height / 2
        color: toggle.theme.toggleKnob
        anchors.verticalCenter: track.verticalCenter
        x: track.x + (toggle.checked ? track.width - width - inset : inset)

        // Contact shadow: two plain rectangles, no offscreen pass.
        Rectangle {
            visible: toggle.theme.toggleKnobShadow
            z: -1
            x: -0.5; y: 1; width: parent.width + 1; height: parent.height + 0.5
            radius: height / 2
            color: Qt.rgba(0, 0, 0, 0.16)
            Rectangle {
                x: -0.5; y: 0.5; width: parent.width + 1; height: parent.height + 1
                radius: height / 2
                color: Qt.rgba(0, 0, 0, 0.08)
                z: -1
            }
        }
        Behavior on x { NumberAnimation { duration: toggle.theme.animationFast; easing: Motion.curve("curves.standard") } }
        Behavior on width { NumberAnimation { duration: toggle.theme.animationQuick; easing: Motion.curve("curves.standard") } }
    }

    AppFocusRing {
        theme: toggle.theme
        active: toggle.activeFocus
        target: track
        controlRadius: track.radius
    }

    MouseArea {
        id: toggleArea
        anchors.fill: parent
        enabled: toggle.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            toggle.toggled(!toggle.checked)
        }
    }
}
