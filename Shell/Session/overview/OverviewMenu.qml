import QtQuick
import Astrea.Shared as Shared

// Inline workspace rename editor hosted by the shared context-menu overlay.
Item {
    id: root
    required property var controller
    signal cancelRequested()

    Shared.ShellMaterialTheme {
        id: material
        typographySurface: "menu"
    }

    function focusEditor() {
        nameInput.forceActiveFocus()
    }

    function commitRename() {
        controller.renameMenuWorkspace(nameInput.text)
        cancelRequested()
    }

    Component.onCompleted: {
        nameInput.text = controller.menuName
        nameInput.selectAll()
        focusEditor()
    }

    // The editor takes the place of the desktop's label under its card.
    Rectangle {
        id: editor
        objectName: "overviewMenuEditor"
        readonly property rect card: root.controller.menuCard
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
            Keys.onEscapePressed: root.cancelRequested()
        }
    }
}
