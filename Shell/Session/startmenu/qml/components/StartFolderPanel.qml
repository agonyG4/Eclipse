pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared

// An open Launchpad/Launcher folder over the app grid: its editable name and
// its apps. Apps reorder inside the folder by dragging; dropping one outside
// the card takes it out of the folder. folderEntry is the folder's current
// record from StartMenuController.launchpadApps ({id, folder, name, apps}).
Item {
    id: panel

    required property Shared.ShellMaterialTheme material
    property var folderEntry: null
    property string fallbackName: "Folder"
    property real iconSize: 60
    property real cardRadius: 28
    // Corner radius of the dimming layer over what is behind the folder.
    property real dimRadius: cardRadius
    property color textMain: material.textMain
    property color textSecondary: material.textSecondary

    // A right-click on an app, in panel coordinates.
    signal appContextRequested(var app, real x, real y)

    readonly property string folderId: folderEntry ? folderEntry.id : ""
    readonly property var apps: folderEntry ? folderEntry.apps : []
    readonly property bool open: folderId !== ""

    function close() {
        reorder.cancel()
        if (nameInput.activeFocus)
            nameInput.focus = false
        panel.closeRequested()
    }
    signal closeRequested()

    visible: opacity > 0
    opacity: open ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

    // Outside the card: dims the grid and closes the folder on a click.
    MouseArea {
        anchors.fill: parent
        enabled: panel.open
        acceptedButtons: Qt.AllButtons
        onPressed: panel.close()
        onWheel: wheel => wheel.accepted = true
    }
    Rectangle {
        anchors.fill: parent
        radius: panel.dimRadius
        color: Qt.rgba(0, 0, 0, panel.material.isLight ? 0.14 : 0.30)
    }

    Shared.ShellCard {
        id: card
        material: panel.material
        cardRadius: panel.cardRadius
        // Nested in an already blurred panel: no blur of its own, so it is
        // close to opaque to keep the grid behind from showing through.
        readonly property color base: panel.material.surfaceElevated
        color: Qt.rgba(base.r, base.g, base.b, Math.max(base.a, 0.94))
        readonly property int count: Math.max(1, panel.apps.length)
        readonly property int columns: Math.min(5, Math.max(3, Math.ceil(Math.sqrt(count))))
        readonly property int rows: Math.min(3, Math.ceil(count / columns))
        readonly property real cellWidth: panel.iconSize + 48
        readonly property real cellHeight: panel.iconSize + 46
        width: columns * cellWidth + 40
        height: 64 + rows * cellHeight + 20
        anchors.centerIn: parent
        scale: panel.open ? 1 : 0.92
        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: nameInput.focus = false
            onWheel: wheel => wheel.accepted = true
        }

        TextInput {
            id: nameInput
            objectName: "startFolderName"
            anchors.horizontalCenter: parent.horizontalCenter
            y: 18
            width: Math.min(parent.width - 40, Math.max(80, contentWidth + 8))
            horizontalAlignment: TextInput.AlignHCenter
            text: panel.folderEntry && panel.folderEntry.name ? panel.folderEntry.name : panel.fallbackName
            color: panel.textMain
            font.family: panel.material.typography.font("title").family
            font.pixelSize: panel.material.typography.font("title").pixelSize
            font.weight: Font.DemiBold
            selectByMouse: true
            selectionColor: panel.material.iconAccent
            maximumLength: 48
            onEditingFinished: {
                if (panel.open)
                    StartMenuController.renameFolder(panel.folderId, text)
            }
            Keys.onEscapePressed: { text = panel.folderEntry.name || panel.fallbackName; focus = false }
            Rectangle {
                z: -1
                anchors.fill: parent
                anchors.margins: -6
                radius: 8
                color: nameInput.activeFocus ? panel.material.surface : "transparent"
            }
        }

        Flickable {
            id: appsArea
            x: 20
            y: 64
            width: card.columns * card.cellWidth
            height: card.rows * card.cellHeight
            contentHeight: Math.ceil(panel.apps.length / card.columns) * card.cellHeight
            clip: true
            interactive: !reorder.active
            boundsBehavior: Flickable.StopAtBounds

            Repeater {
                model: panel.apps
                delegate: Item {
                    id: cell
                    required property var modelData
                    required property int index
                    readonly property int slot: reorder.slot(index)
                    x: (slot % card.columns) * card.cellWidth
                    y: Math.floor(slot / card.columns) * card.cellHeight
                    width: card.cellWidth
                    height: card.cellHeight
                    opacity: cellDrag.active ? 0 : 1
                    Behavior on x { enabled: reorder.active; NumberAnimation { duration: 145; easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: reorder.active; NumberAnimation { duration: 145; easing.type: Easing.OutCubic } }

                    Rectangle {
                        anchors.centerIn: icon
                        width: panel.iconSize + 16
                        height: panel.iconSize + 16
                        radius: 18
                        color: cellAction.hovered && !reorder.active ? panel.material.hover : "transparent"
                    }
                    Shared.ShellAppEntryIcon {
                        id: icon
                        y: 12
                        anchors.horizontalCenter: parent.horizontalCenter
                        app: cell.modelData
                        size: panel.iconSize
                    }
                    Text {
                        anchors.top: icon.bottom
                        anchors.topMargin: 8
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: parent.width - 10
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: cell.modelData.name
                        color: panel.textMain
                        font: panel.material.typography.font("caption")
                    }
                    Shared.ShellActionItem {
                        id: cellAction
                        anchors.fill: parent
                        color: "transparent"
                        acceptsContextMenu: true
                        accessibleName: cell.modelData.name
                        onActivated: StartMenuController.launch(cell.modelData.id)
                        onContextRequested: (x, y) => {
                            const p = cellAction.mapToItem(panel, x, y)
                            panel.appContextRequested(cell.modelData, p.x, p.y)
                        }
                        Shared.ShellReorderDrag {
                            id: cellDrag
                            reorderModel: reorder
                            itemIndex: cell.index
                            itemId: cell.modelData ? cell.modelData.id : ""
                        }
                    }
                }
            }
        }
    }

    Shared.ShellReorderModel {
        id: reorder
        viewport: panel
        enabled: panel.open
        indexAt: function(point) {
            // Outside the card is -1: dropping there takes the app out.
            const inCard = card.mapFromItem(panel, point.x, point.y)
            if (inCard.x < 0 || inCard.x >= card.width || inCard.y < 0 || inCard.y >= card.height)
                return -1
            const local = appsArea.mapFromItem(panel, point.x, point.y)
            const column = Math.max(0, Math.min(card.columns - 1, Math.floor(local.x / card.cellWidth)))
            const row = Math.max(0, Math.floor((local.y + appsArea.contentY) / card.cellHeight))
            return Math.max(0, Math.min(panel.apps.length - 1, row * card.columns + column))
        }
        onMoveRequested: (id, target) => StartMenuController.moveInFolder(panel.folderId, id, target)
        onReleasedOutside: id => StartMenuController.removeFromFolder(id)
    }

    Shared.ShellReorderGhost {
        reorderModel: reorder
        app: reorder.active ? panel.apps[reorder.dragIndex] : null
        size: panel.iconSize
    }
}
