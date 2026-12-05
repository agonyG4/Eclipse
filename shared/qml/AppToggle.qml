import QtQuick
Item {
    id: toggle

    property var theme: AppThemeDefault
    implicitWidth: 48
    implicitHeight: 32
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
        width: 36
        height: 20
        radius: toggle.theme.controlRadius
        anchors.centerIn: parent
        color: toggle.checked ? toggle.theme.accent : toggle.theme.toggleTrackOff
        Behavior on color { ColorAnimation { duration: toggle.theme.animationFast; easing: Motion.curve("curves.standard") } }
    }

    Rectangle {
        id: knob
        // The knob stretches toward its travel while pressed, like macOS.
        width: toggleArea.pressed ? 18 : 14
        height: 14
        radius: height / 2
        color: toggle.theme.toggleKnob
        anchors.verticalCenter: track.verticalCenter
        x: track.x + (toggle.checked ? track.width - width - 3 : 3)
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
