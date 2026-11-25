import QtQuick

Rectangle {
    id: root

    property string accessibleName: ""
    property bool acceptsContextMenu: false
    readonly property bool hovered: pointer.containsMouse
    readonly property bool pressed: pointer.pressed

    signal activated()
    // Coordinates are local to this item.
    signal contextRequested(real x, real y)

    color: "transparent"
    activeFocusOnTab: true

    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName
    Accessible.onPressAction: if (root.enabled) root.activated()

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            event.accepted = true
            if (!event.isAutoRepeat)
                root.activated()
        } else if (root.acceptsContextMenu && (event.key === Qt.Key_Menu
                   || (event.key === Qt.Key_F10 && event.modifiers === Qt.ShiftModifier))) {
            event.accepted = true
            if (!event.isAutoRepeat)
                root.contextRequested(root.width / 2, root.height / 2)
        }
    }

    MouseArea {
        id: pointer
        anchors.fill: parent
        z: 1
        hoverEnabled: true
        acceptedButtons: root.acceptsContextMenu ? Qt.LeftButton | Qt.RightButton : Qt.LeftButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton)
                root.contextRequested(mouse.x, mouse.y)
            else
                root.activated()
        }
    }
}
