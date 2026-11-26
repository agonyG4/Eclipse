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
//
// mergeSlotAt optionally turns "drop onto an item" into a merge (Launchpad
// folders): it returns the slot whose centre is under a point, or -1. Held
// there for mergeDelay ms, the item at that slot becomes mergeIndex and the
// drop emits mergeRequested instead of moving. A drop outside every item
// emits releasedOutside.
QtObject {
    id: model

    // Item whose coordinates indexAt and the external target receive.
    required property Item viewport
    // function(point) -> int: the index under a point in viewport
    // coordinates, or -1 outside the items.
    property var indexAt: function(point) { return -1 }
    property bool enabled: true
    property var externalTarget: null
    // function(id) -> bool: whether this item may be handed to externalTarget.
    property var externalAllowed: function(id) { return true }
    // function(point) -> int, see above; null disables merging.
    property var mergeSlotAt: null
    // function(id) -> bool: whether the dragged item may merge at all.
    property var mergeAllowed: function(id) { return true }
    property int mergeDelay: 320
    // How long the pointer must rest on a new slot before the others slide.
    // With merging, this keeps a pass over an item's edge from moving it
    // away before its centre is reached.
    property int reorderDelay: 0
    property int pendingDrop: -1

    property int dragIndex: -1
    property string dragId: ""
    property point dragPoint: Qt.point(0, 0)
    readonly property bool active: dragIndex >= 0
    // The slot the dragged item would land in; it holds still while the
    // pointer rests on another item's centre.
    property int dropIndex: -1
    // The item the dragged one would merge with, once held long enough.
    property int mergeIndex: -1
    property int mergeCandidate: -1
    property bool externalActive: false

    property Timer mergeTimer: Timer {
        interval: model.mergeDelay
        onTriggered: model.mergeIndex = model.mergeCandidate
    }
    property Timer reorderTimer: Timer {
        interval: model.reorderDelay
        onTriggered: model.dropIndex = model.pendingDrop
    }

    signal moveRequested(string id, int target)
    signal mergeRequested(string id, int target)
    signal externalDropped(string id)
    signal releasedOutside(string id)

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

    // The item shown at a slot during the drag (the inverse of slot()).
    function itemAtSlot(s) {
        const from = dragIndex, to = dropIndex
        if (to < 0 || s < 0)
            return s
        if (s === to)
            return from
        if (from < to && from <= s && s < to)
            return s + 1
        if (to < from && to < s && s <= from)
            return s - 1
        return s
    }

    function track(scenePosition) {
        dragPoint = viewport.mapFromItem(null, scenePosition.x, scenePosition.y)
        if (externalActive)
            externalTarget.moveExternalDrag(dragPoint.x, dragPoint.y)
        const mergeSlot = mergeSlotAt && mergeAllowed(dragId) ? mergeSlotAt(dragPoint) : -1
        const candidate = mergeSlot >= 0 ? itemAtSlot(mergeSlot) : -1
        if (candidate >= 0 && candidate !== dragIndex) {
            reorderTimer.stop()
            pendingDrop = -1
            if (candidate !== mergeCandidate) {
                mergeCandidate = candidate
                mergeIndex = -1
                mergeTimer.restart()
            }
            return
        }
        mergeTimer.stop()
        mergeCandidate = -1
        mergeIndex = -1
        const target = indexAt(dragPoint)
        if (reorderDelay <= 0 || target < 0 || target === dropIndex) {
            reorderTimer.stop()
            pendingDrop = -1
            dropIndex = target
        } else if (target !== pendingDrop) {
            pendingDrop = target
            reorderTimer.restart()
        }
    }

    function reset() {
        mergeTimer.stop()
        reorderTimer.stop()
        pendingDrop = -1
        mergeCandidate = -1
        mergeIndex = -1
        externalActive = false
        dropIndex = -1
        dragIndex = -1
        dragId = ""
    }

    function begin(index, id, scenePosition) {
        if (!enabled || active)
            return
        dragId = id
        dragIndex = index
        dropIndex = index
        externalActive = !!externalTarget && !externalTarget.externalDragActive && externalAllowed(id)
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
        const merge = mergeIndex
        const outside = indexAt(dragPoint) < 0
        const from = dragIndex
        const id = dragId
        const external = externalActive && externalTarget.finishExternalDrag()
        reset()
        if (external)
            externalDropped(id)
        else if (!enabled)
            return
        else if (merge >= 0)
            mergeRequested(id, merge)
        else if (outside)
            releasedOutside(id)
        else if (target >= 0 && target !== from)
            moveRequested(id, target)
    }

    function cancel() {
        if (externalActive)
            externalTarget.cancelExternalDrag()
        reset()
    }

    onEnabledChanged: if (!enabled) cancel()
}
