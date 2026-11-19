import QtQuick

// Sidebar / navigation row for shell UI: a leading slot (declare the icon or
// plate as a child), a label, and an optional accent dot on the right that
// scales in when `indicator` is set. Draws a hover background and, unless
// `drawSelection` is false, a selected background; set it to false when the
// owner draws its own gliding selection. Colours come only from
// ShellMaterialTheme.
Item {
    id: root

    ShellMaterialTheme { id: ownMaterial }

    property ShellMaterialTheme material: ownMaterial
    property bool selected: false
    property string text: ""
    property bool indicator: false
    property bool drawSelection: true
    // Height of the row's own area (the item itself may be taller for spacing).
    property int rowHeight: 34
    default property alias leadingData: leadingHost.data
    readonly property bool hovered: mouse.containsMouse
    readonly property bool pressed: mouse.pressed

    signal clicked()

    implicitHeight: rowHeight
    implicitWidth: 200

    Rectangle {
        width: parent.width
        height: root.rowHeight
        radius: root.material.radiusMedium
        color: root.selected && root.drawSelection
            ? (root.material.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.11))
            : root.material.hover
        opacity: root.selected && root.drawSelection ? 1
            : (root.hovered && !root.selected ? 1 : 0)
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }

    Item {
        id: leadingHost
        x: 8
        y: (root.rowHeight - height) / 2
        width: childrenRect.width
        height: childrenRect.height
        scale: root.pressed ? 0.9 : 1
        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutBack } }
    }

    TypographyText {
        anchors.left: leadingHost.right
        anchors.leftMargin: 10
        anchors.right: dot.left
        anchors.rightMargin: 6
        y: (root.rowHeight - height) / 2
        elide: Text.ElideRight
        typography: root.material.typography
        typographyRole: "label"
        text: root.text
        color: root.material.textMain
    }

    Rectangle {
        id: dot
        anchors.right: parent.right
        anchors.rightMargin: 10
        y: (root.rowHeight - height) / 2
        width: 6
        height: 6
        radius: 3
        color: root.material.iconAccent
        opacity: root.indicator ? 0.9 : 0
        scale: root.indicator ? 1 : 0.2
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutBack } }
    }

    MouseArea {
        id: mouse
        width: parent.width
        height: root.rowHeight
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
