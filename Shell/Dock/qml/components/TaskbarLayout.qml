pragma ComponentBehavior: Bound

import QtQuick
import "../../../Bar/qml/components" as Bar

Item {
    id: root

    property var panel: null
    property Item startItem: null
    property Item appsItem: null
    property Item workspaceItem: null
    property Item clockItem: null
    readonly property var store: typeof BarController !== "undefined" && BarController
        ? BarController.taskbarOrderStore : null
    readonly property bool editing: typeof BarController !== "undefined" && BarController
        && BarController.menuBarEditing
    readonly property real iconScale: panel ? panel.textScale : 1
    readonly property int barHeight: panel ? panel.barHeight : 48

    function layoutFor(key) {
        const side = root.store ? root.store.sideOf(key) : "center"
        return side === "left" ? leftArea.layout
             : side === "center" ? centerArea.layout : rightArea.layout
    }

    function alignApplications(alignment) {
        if (!root.store)
            return
        const side = alignment === "left" ? "left" : "center"
        root.store.showItemAt("builtin:apps", "", side)
        root.store.showItemAt("builtin:astrea", "builtin:apps", side)
    }

    function routeSlots() {
        for (const slot of [astreaSlot, appsSlot, workspaceSlot, clockSlot])
            slot.route()
        Qt.callLater(root.syncGeometry)
    }

    function syncGeometry() {
        if (!root.panel)
            return
        for (const area of [leftArea, centerArea, rightArea]) {
            const origin = area.mapToItem(root.panel, 0, 0)
            area.originX = Math.round(origin.x)
            area.originY = Math.round(root.panel.outputHeight - root.panel.height + origin.y)
            area.publishSlots()
        }
        root.panel.publishMinimizeAnchors()
    }

    Connections {
        target: root.store
        function onLeftItemsChanged() { root.routeSlots() }
        function onCenterItemsChanged() { root.routeSlots() }
    }
    Component.onCompleted: Qt.callLater(root.routeSlots)

    // Empty zones remain valid drop targets while editing.
    Repeater {
        model: root.editing ? ["Left", "Center", "Right"] : []
        delegate: Rectangle {
            required property int index
            required property string modelData
            x: index * root.width / 3
            width: root.width / 3
            height: root.height
            color: Qt.rgba(1, 1, 1, index === 1 ? 0.035 : 0.015)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.12)
            Text {
                anchors.centerIn: parent
                visible: (index === 0 ? leftArea.width : index === 1 ? centerArea.width : rightArea.width) === 0
                text: modelData
                color: root.panel ? root.panel.accent : "white"
                opacity: 0.6
            }
        }
    }

    component Area: TaskbarStatusArea {
        orderStore: root.store
        showStatus: DockController.taskbarShowStatus
        popupController: root.panel ? root.panel.barPopupController : null
        contextMenuController: root.panel ? root.panel.contextMenuController : null
        outputKey: root.panel ? root.panel.outputKey : ""
        outputWidth: root.panel ? root.panel.outputWidth : 1
        outputHeight: root.panel ? root.panel.outputHeight : 1
        outputOriginX: root.panel ? root.panel.outputOriginX : 0
        outputOriginY: root.panel ? root.panel.outputOriginY : 0
        bottomInset: root.barHeight
        hiddenKeys: DockController.taskbarHiddenStatus
        iconScale: root.iconScale
        anchors.verticalCenter: parent.verticalCenter
        onXChanged: Qt.callLater(root.syncGeometry)
        onYChanged: Qt.callLater(root.syncGeometry)
        onWidthChanged: Qt.callLater(root.syncGeometry)
    }

    Area {
        id: leftArea
        objectName: "taskbarZone-left"
        side: "left"
        x: 8
        zoneLeft: 0
        zoneRight: root.width / 3
    }
    Area {
        id: centerArea
        objectName: "taskbarZone-center"
        side: "center"
        x: Math.max(leftArea.x + leftArea.width + (leftArea.width > 0 ? 8 : 0),
            Math.min(Math.round((root.width - width) / 2),
                     rightArea.x - width - (rightArea.width > 0 ? 8 : 0)))
        zoneLeft: root.width / 3
        zoneRight: root.width * 2 / 3
    }
    Area {
        id: rightArea
        objectName: "taskbarZone-right"
        side: "right"
        x: root.width - width - 8
        zoneLeft: root.width * 2 / 3
        zoneRight: root.width
    }

    component Slot: Bar.IndicatorButton {
        id: slot
        property Item contentItem: null
        property bool enabledInBar: true
        property var registeredLayout: null
        fixedWidth: contentItem ? contentItem.width / root.iconScale : 0
        height: root.barHeight / root.iconScale
        horizontalPadding: 0
        backgroundMargin: 0
        hoverColor: "transparent"
        pressedColor: "transparent"
        activeColor: "transparent"
        interactive: false
        reorderable: true
        statusLayout: registeredLayout
        contentZ: root.editing ? 0 : 1
        visible: !!contentItem && enabledInBar && contentItem.width > 0

        function route() {
            if (!contentItem)
                return
            contentItem.parent = contentHost
            contentItem.x = 0
            const destination = root.layoutFor(orderKey)
            if (registeredLayout === destination)
                return
            if (registeredLayout)
                registeredLayout.unregisterItem(slot, orderKey)
            registeredLayout = destination
            registeredLayout.registerItem(slot, orderKey)
        }
        onContentItemChanged: Qt.callLater(slot.route)
        onVisibleChanged: if (registeredLayout) registeredLayout.rebuild()
        // A slot turns visible before its width settles, so the layout that
        // ran on the visibility change skipped it. Rebuild once it has room.
        onWidthChanged: if (registeredLayout && visible) registeredLayout.rebuild()
        Component.onDestruction: if (registeredLayout) registeredLayout.unregisterItem(slot, orderKey)

        Item {
            width: slot.fixedWidth
            height: slot.height
            Item {
                id: contentHost
                width: slot.contentItem ? slot.contentItem.width : 0
                height: slot.contentItem ? slot.contentItem.height : 0
                scale: 1 / root.iconScale
                transformOrigin: Item.TopLeft
                y: (parent.height - height * scale) / 2
            }
        }
    }

    Slot {
        id: astreaSlot
        objectName: "taskbarAstreaSlot"
        orderKey: "builtin:astrea"
        editTitle: "Astrea"
        editIcon: "qrc:/qt/qml/Astrea/Shell/Bar/assets/astrea.png"
        contentItem: root.startItem
    }
    Slot {
        id: appsSlot
        objectName: "taskbarAppsSlot"
        orderKey: "builtin:apps"
        editTitle: "Applications"
        editGlyph: "󰀻"
        contentItem: root.appsItem
    }
    Slot {
        id: workspaceSlot
        objectName: "taskbarWorkspacesSlot"
        orderKey: "builtin:workspaces"
        editTitle: "Workspaces"
        editGlyph: "󰍹"
        contentItem: root.workspaceItem
        // One workspace still draws its active pill; only an empty model hides the slot.
        enabledInBar: DockController.taskbarShowWorkspaces
            && !!root.workspaceItem && !!root.workspaceItem.item
            && root.workspaceItem.item.workspaceCount > 0
    }
    Slot {
        id: clockSlot
        objectName: "taskbarClockSlot"
        orderKey: "builtin:clock"
        editTitle: "Clock"
        editGlyph: "󰥔"
        contentItem: root.clockItem
        enabledInBar: DockController.taskbarShowClock
    }
}
