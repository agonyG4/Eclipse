import QtQuick

// The app icon that follows the pointer during a ShellReorderModel drag.
// Place it as a child of the model's viewport, above any clipped view, so a
// dragged app can leave its grid (for example toward the Dock). Consumers
// hide the dragged item itself and pass the dragged app; a folder record
// ({folder: true, apps}) is drawn as a ShellAppFolderIcon.
Item {
    id: ghost

    required property ShellReorderModel reorderModel
    property var app: null
    property real size: 48

    width: size
    height: size
    visible: reorderModel.active && !!app
    x: Math.round(reorderModel.dragPoint.x - width / 2)
    y: Math.round(reorderModel.dragPoint.y - height / 2)
    z: 1000
    scale: 1.08

    ShellAppEntryIcon {
        visible: !(ghost.app && ghost.app.folder)
        app: ghost.app && !ghost.app.folder ? ghost.app : null
        size: ghost.size
    }
    ShellAppFolderIcon {
        visible: !!(ghost.app && ghost.app.folder)
        apps: ghost.app && ghost.app.folder ? ghost.app.apps : []
        size: ghost.size
    }
}
