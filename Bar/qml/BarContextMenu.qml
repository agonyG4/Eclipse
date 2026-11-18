import QtQuick
import "components"

// Right-click menu of the status pill.
PopupCard {
    id: root
    objectName: "barContextMenu"

    property var barController: null
    property var popupController: null
    implicitWidth: 200
    cardPadding: 8
    contentSpacing: 4

    MenuItem {
        objectName: "editMenuBarAction"
        text: "Edit Menu Bar…"
        enabled: !!root.barController && !!root.popupController
        onClicked: {
            // Entering edit mode swaps this menu for the gallery.
            const anchorX = root.popupController.anchorX
            root.barController.menuBarEditing = true
            root.popupController.openEditMenuBar(anchorX)
        }
    }
}
