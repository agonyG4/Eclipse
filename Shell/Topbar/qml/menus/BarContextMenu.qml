import QtQuick
import "../components"

// Right-click menu of the status pill.
PopupCard {
    id: root
    objectName: "barContextMenu"

    property var barController: null
    property var popupController: null
    readonly property var tokens: material.tokens
    implicitWidth: 170
    cardPadding: 8
    contentSpacing: 4
    backgroundColor: tokens.value("barContextMenuBackground", material.background)
    borderColor: tokens.value("barContextMenuBorder", material.border)
    border.width: tokens.value("barContextMenuBorderWidth", 1)
    cardRadius: tokens.value("barContextMenuRadius", material.radiusLarge)
    blurBacked: tokens.value("barContextMenuBlur", material.isFrosted)
    useBackdrop: blurBacked

    MenuItem {
        objectName: "editMenuBarAction"
        text: "Edit Menu Bar…"
        radius: root.tokens.value("barContextMenuItemRadius", root.material.radiusMedium)
        hoverColor: root.tokens.value("barContextMenuHover", root.material.separator)
        textColor: root.tokens.value("barContextMenuText", root.material.textSecondary)
        hoverTextColor: root.tokens.value("barContextMenuTextHover", root.material.textActive)
        enabled: !!root.barController && !!root.popupController
        onClicked: {
            // Entering edit mode swaps this menu for the gallery.
            const anchorX = root.popupController.anchorX
            root.barController.menuBarEditing = true
            root.popupController.openEditMenuBar(anchorX)
        }
    }
}
