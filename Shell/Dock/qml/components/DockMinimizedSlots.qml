pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as MotionShared

Item {
    id: root
    required property var entries
    required property var animationDuration
    required property int genieRestoreMs

    readonly property int slotOpenBaseMs: 220
    readonly property int slotCloseBaseMs: 200
    readonly property real slotRestoreHoldShare: 0.45

    // A window that leaves keeps its slot until the close animation finishes.
    property var slotGrowth: ({})
    property var slotOrder: []
    property var collapsingIds: []
    property var arrivalStarts: ({})
    property bool arrivalsArmed: false
    property var slotsTilesMode: null

    // Let already minimized windows settle before animating new arrivals.
    function armArrivals() {
        arrivalsArmed = false
        arrivalArmTimer.restart()
    }

    Timer {
        id: arrivalArmTimer
        interval: 600
        repeat: false
        onTriggered: root.arrivalsArmed = true
    }

    // The moment a window's slot started opening, or 0 for one that appears
    // in place. Registered once, by whichever of the reconcile or the tile
    // delegate gets there first.
    function noteArrival(windowId) {
        if (root.arrivalStarts[windowId] === undefined)
            root.arrivalStarts[windowId] = root.arrivalsArmed
                && root.animationDuration(root.slotOpenBaseMs) > 0 ? Date.now() : 0
        return root.arrivalStarts[windowId]
    }

    function setSlotGrowth(windowId, value) {
        if (root.slotGrowth[windowId] === value)
            return
        var next = Object.assign({}, root.slotGrowth)
        next[windowId] = value
        root.slotGrowth = next
    }

    // Brings the slot bookkeeping in line with the minimized entries: new
    // windows get a closed slot to open, departed ones a slot to collapse.
    function reconcileSlots(minimizedEntries, tilesEnabled) {
        if (root.slotsTilesMode !== null && root.slotsTilesMode !== tilesEnabled)
            root.armArrivals()
        root.slotsTilesMode = tilesEnabled

        const entries = minimizedEntries || []
        var live = ({})
        var ids = []
        for (var index = 0; index < entries.length; ++index) {
            ids.push(entries[index].windowId)
            live[entries[index].windowId] = true
        }
        var order = ids.slice()
        var growth = Object.assign({}, root.slotGrowth)
        var starts = root.arrivalStarts
        var collapsing = []
        const previous = root.slotOrder
        for (var k = 0; k < previous.length; ++k) {
            const id = previous[k]
            if (live[id])
                continue
            delete starts[id]
            if ((growth[id] === undefined ? 0 : growth[id]) <= 0.001) {
                delete growth[id]
                continue
            }
            // A departed window's slot closes where it was.
            var at = 0
            for (var j = k - 1; j >= 0; --j) {
                const found = order.indexOf(previous[j])
                if (found >= 0) {
                    at = found + 1
                    break
                }
            }
            order.splice(at, 0, id)
            collapsing.push(id)
        }
        for (var n = 0; n < ids.length; ++n) {
            if (growth[ids[n]] === undefined)
                growth[ids[n]] = root.noteArrival(ids[n]) === 0 ? 1 : 0
        }
        for (const key in growth) {
            if (order.indexOf(key) < 0)
                delete growth[key]
        }
        root.slotGrowth = growth
        root.slotOrder = order
        root.collapsingIds = collapsing
    }

    function dropCollapsedSlot(windowId) {
        if (root.entries && root.entries.some(entry => entry && entry.windowId === windowId))
            return
        var growth = Object.assign({}, root.slotGrowth)
        delete growth[windowId]
        root.slotGrowth = growth
        root.slotOrder = root.slotOrder.filter(function(id) { return id !== windowId })
        root.collapsingIds = root.collapsingIds.filter(function(id) { return id !== windowId })
    }

    // Closes the slot of a window that left: shrinks it from where it is.
    Repeater {
        model: root.collapsingIds
        delegate: Item {
            id: collapser
            required property string modelData
            property real progress: 1
            onProgressChanged: root.setSlotGrowth(modelData, progress)
            // A restored window leaves through the Genie, which starts in this
            // very slot: keep the slot open until the window's near edge has
            // left the Dock (45 % of the Genie), then close it.
            SequentialAnimation {
                id: collapse
                PauseAnimation { id: collapseHold }
                NumberAnimation {
                    id: collapseShrink
                    target: collapser
                    property: "progress"
                    to: 0
                    easing: MotionShared.Motion.curve("curves.outCubic")
                }
                onFinished: root.dropCollapsedSlot(collapser.modelData)
            }
            Component.onCompleted: {
                const start = root.slotGrowth[modelData] === undefined ? 0 : root.slotGrowth[modelData]
                const duration = root.animationDuration(root.slotCloseBaseMs)
                if (duration <= 0 || start <= 0.001) {
                    Qt.callLater(root.dropCollapsedSlot, modelData)
                    return
                }
                progress = start
                collapseHold.duration = Math.round(root.genieRestoreMs * root.slotRestoreHoldShare)
                collapseShrink.duration = Math.max(1, Math.round(duration * start))
                collapse.start()
            }
        }
    }
}
