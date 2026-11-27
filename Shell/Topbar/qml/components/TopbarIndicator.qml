import QtQuick

IndicatorButton {
    id: root

    property var popupController: null
    property int popupKind: 0
    property Item anchorItem: null
    property int anchorOffset: 0
    property string registeredOrderKey: ""
    // Set by the taskbar: its popups open upward from this inset.
    property int popupBottomInset: 0
    readonly property bool popupActive: root.popupController
        ? root.popupController.surfaceRequired && root.popupController.kind === root.popupKind
        : false

    active: root.popupActive
    // Popovers still open while the menu bar is edited.
    clickableWhileEditing: root.popupKind !== 0

    onWidthChanged: {
        if (root.statusLayout)
            root.statusLayout.rebuild()
    }

    signal activated(real anchorX)

    Component.onCompleted: {
        if (root.statusLayout && root.reorderable && root.orderKey) {
            const item = root.reorderItem || root
            root.registeredOrderKey = root.statusLayout.registerItem(item, root.orderKey)
            root.orderKey = root.registeredOrderKey
        }
    }
    Component.onDestruction: {
        if (root.statusLayout && root.reorderable && root.registeredOrderKey)
            root.statusLayout.unregisterItem(root.reorderItem || root, root.registeredOrderKey)
    }

    function resolvedAnchorX() {
        if (root.anchorItem)
            return Math.round(root.anchorOffset
                              + root.mapToItem(root.anchorItem,
                                               root.width / 2, root.height / 2).x)
        return Math.round(root.anchorOffset
                          + root.mapToItem(null, root.width / 2, root.height / 2).x)
    }

    function togglePopup(anchorX) {
        if (!root.popupController || root.popupKind === 0)
            return
        const x = root.resolvedAnchorX()
        if (root.popupController.setBottomInset)
            root.popupController.setBottomInset(root.popupBottomInset)
        switch (root.popupKind) {
        case 1: root.popupController.toggleAstreaMenu(x); break
        case 3: root.popupController.toggleNetwork(x); break
        case 4: root.popupController.toggleBluetooth(x); break
        case 5: root.popupController.toggleVolume(x); break
        case 8: root.popupController.toggleMicrophone(x); break
        case 9: root.popupController.toggleDisplay(x); break
        default: break
        }
    }

    onClicked: anchorX => {
        if (root.interactive) {
            root.togglePopup(anchorX)
            root.activated(root.resolvedAnchorX())
        }
    }
}
