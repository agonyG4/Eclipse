import QtQuick
import QtQuick.Window
import Astrea.Shared as Shared

// Desktop menu of Mission Control, opened by a secondary click on a Spaces
// card. It sits on the overlay layer with exclusive keyboard focus; Typhon
// hands input to it while it exists and takes it back once it is destroyed.
// "Rename Desktop" turns the desktop's label into a text field.
Window {
    id: root
    objectName: "overviewMenu"

    readonly property var controller: OverviewController
    property bool editing: false

    color: "transparent"
    flags: Qt.FramelessWindowHint

    Shared.ShellMaterialTheme {
        id: material
        typographySurface: "menu"
    }

    Connections {
        target: root.controller
        function onMenuChanged() {
            if (!root.controller.menuVisible)
                root.editing = false
        }
    }

    function beginRename() {
        nameInput.text = root.controller.menuName
        root.editing = true
        nameInput.selectAll()
        nameInput.forceActiveFocus()
    }

    function commitRename() {
        root.controller.renameMenuWorkspace(nameInput.text)
        root.controller.closeMenu()
    }

    // A click anywhere else dismisses the menu, or commits the name being
    // edited, as Finder does.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: root.editing ? root.commitRename() : root.controller.closeMenu()
    }

    Item {
        id: keys
        anchors.fill: parent
        focus: !root.editing
        Keys.onEscapePressed: root.controller.closeMenu()
        Keys.onReturnPressed: root.beginRename()
        Keys.onEnterPressed: root.beginRename()
    }

    Shared.ShellCard {
        id: menuCard
        objectName: "overviewMenuCard"
        visible: !root.editing
        material: material
        width: Math.max(180, renameLabel.implicitWidth + 40)
        height: renameRow.height + 10
        x: Math.max(8, Math.min(root.controller.menuPosition.x, root.width - width - 8))
        y: Math.max(8, Math.min(root.controller.menuPosition.y, root.height - height - 8))

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        Rectangle {
            id: renameRow
            objectName: "overviewMenuRename"
            x: 5
            y: 5
            width: parent.width - 10
            height: 26
            radius: material.radiusMedium
            color: renameMouse.containsMouse ? material.hover : "transparent"

            Text {
                id: renameLabel
                anchors.verticalCenter: parent.verticalCenter
                x: 12
                text: qsTr("Rename Desktop…")
                color: material.textActive
                font: material.typography.font("label")
                renderType: Text.NativeRendering
            }

            MouseArea {
                id: renameMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: root.beginRename()
            }
        }
    }

    // The editor takes the place of the desktop's label under its card.
    Rectangle {
        id: editor
        objectName: "overviewMenuEditor"
        readonly property rect card: root.controller.menuCard
        visible: root.editing
        width: Math.max(card.width + 40, 180)
        height: 28
        x: card.x + (card.width - width) / 2
        y: card.y + card.height + 4
        radius: 8
        color: material.background
        border.width: 1
        border.color: material.border

        MouseArea {
            anchors.fill: parent
        }

        TextInput {
            id: nameInput
            objectName: "overviewMenuNameInput"
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            verticalAlignment: TextInput.AlignVCenter
            horizontalAlignment: TextInput.AlignHCenter
            clip: true
            maximumLength: 64
            selectByMouse: true
            color: material.textActive
            selectionColor: material.tokens.value("accent", "#0a84ff")
            selectedTextColor: "white"
            font: material.typography.font("label")
            renderType: Text.NativeRendering
            Keys.onReturnPressed: root.commitRename()
            Keys.onEnterPressed: root.commitRename()
            Keys.onEscapePressed: root.controller.closeMenu()
        }
    }
}
