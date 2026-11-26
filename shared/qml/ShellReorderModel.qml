import QtQuick

// Drag-to-reorder state for a grid or list of apps. The dragged item follows
// the pointer while the others slide toward the slot it would land in:
// lay each item out at slot(index). Consumers map a pointer position to an
// index with indexAt and persist the order in moveRequested.
//
// externalTarget optionally hands the drag to another surface as it runs,
// such as the Dock: an object with beginExternalDrag(id),
// moveExternalDrag(x, y), finishExternalDrag() -> bool and
// cancelExternalDrag(). Points are in viewport coordinates, which should be
// the surface's window coordinates. When the target accepts the drop,
// externalDropped is emitted instead of moveRequested.
QtObject {
    id: model

    // Item whose coordinates indexAt and the external target receive.
    required property Item viewport
    // function(point) -> int: the index under a point in viewport
    // coordinates, or -1 outside the items.
    property var indexAt: function(point) { return -1 }
    property bool enabled: true
    property var externalTarget: null

    property int dragIndex: -1
    property string dragId: ""
    property point dragPoint: Qt.point(0, 0)
    readonly property bool active: dragIndex >= 0
    readonly property int dropIndex: active ? indexAt(dragPoint) : -1
    property bool externalActive: false

    signal moveRequested(string id, int target)
    signal externalDropped(string id)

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
        if (externalActive)
            externalTarget.moveExternalDrag(dragPoint.x, dragPoint.y)
    }

    function begin(index, id, scenePosition) {
        if (!enabled || active)
            return
        dragId = id
        dragIndex = index
        externalActive = !!externalTarget && !externalTarget.externalDragActive
        if (externalActive)
            externalTarget.beginExternalDrag(id)
        track(scenePosition)
    }

    function move(scenePosition) {
        if (active)
            track(scenePosition)
    }

    function finish(scenePosition) {
        if (!active)
            return
        track(scenePosition)
        const target = dropIndex
        const from = dragIndex
        const id = dragId
        const external = externalActive && externalTarget.finishExternalDrag()
        externalActive = false
        dragIndex = -1
        dragId = ""
        if (external)
            externalDropped(id)
        else if (enabled && target >= 0 && target !== from)
            moveRequested(id, target)
    }

    function cancel() {
        if (externalActive)
            externalTarget.cancelExternalDrag()
        externalActive = false
        dragIndex = -1
        dragId = ""
    }

    onEnabledChanged: if (!enabled) cancel()
}
