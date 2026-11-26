import QtQuick

// Drag-to-reorder state shared by the Start menu grids (W11 and W10 pinned
// tiles, the Launcher grid), after Launchpad: the dragged item follows the
// pointer, the others slide toward the slot it would land in, and the drop
// asks the style to move the item. Each style lays items out at
// slot(index) and maps a pointer position to an index through indexAt.
QtObject {
    id: reorder

    // Item whose coordinates indexAt receives (normally the style root).
    required property Item viewport
    // function(point) -> int: the index under a point in viewport
    // coordinates, or -1 outside the grid.
    property var indexAt: function(point) { return -1 }
    property bool enabled: true

    property int dragIndex: -1
    property point dragPoint: Qt.point(0, 0)
    readonly property bool active: dragIndex >= 0
    readonly property int dropIndex: active ? indexAt(dragPoint) : -1

    signal moveRequested(string id, int target)

    // Where an item is shown while a drag is in progress.
    function slot(index) {
        const from = dragIndex, to = dropIndex
        if (to < 0 || index === from)
            return index
        if (from < index && index <= to)
            return index - 1
        if (to <= index && index < from)
            return index + 1
        return index
    }

    function track(scenePosition) {
        dragPoint = viewport.mapFromItem(null, scenePosition.x, scenePosition.y)
    }

    function begin(index, scenePosition) {
        if (!enabled || active)
            return
        track(scenePosition)
        dragIndex = index
    }

    function move(scenePosition) {
        if (active)
            track(scenePosition)
    }

    function finish(id, scenePosition) {
        if (!active)
            return
        track(scenePosition)
        const target = dropIndex
        const from = dragIndex
        dragIndex = -1
        if (enabled && target >= 0 && target !== from)
            moveRequested(id, target)
    }

    function cancel() {
        dragIndex = -1
    }

    onEnabledChanged: if (!enabled) cancel()
}
