import QtQuick
import Astrea.Shared as MotionShared
import QtQuick.Effects

Item {
    id: layout
    objectName: "statusItemLayout"

    property var orderStore: null
    // Keys kept out of this layout (the taskbar's hidden status icons). Their
    // items park in an invisible host so they keep their bindings.
    property var hiddenKeys: []
    // Which side of the bar this layout is, and the builtins placed on the
    // left (the store's leftItems). A builtin shows on exactly one side; app
    // icons always sit on the right.
    property string side: "right"
    property var leftKeys: ["builtin:workspaces"]
    property var centerKeys: []
    property bool allowSideChanges: false
    property string crossSide: ""
    property string crossBefore: ""
    property var popupController: null
    // Menu bar customization (topbar only): `editing` is shared across
    // outputs through the bar controller; right-clicks ask the host for a menu.
    property bool menuBarEditable: false
    property bool editing: false
    signal contextMenuRequested(real anchorX)
    // Emitted whenever the resting slots were recomputed (for geometry sharing).
    signal slotsChanged()
    property int itemSpacing: 0
    property int holdInterval: 500
    property int dragThreshold: 8
    readonly property bool dragActive: draggedItem !== null
    readonly property string draggedKey: draggedItem ? draggedItem.key : ""
    readonly property alias contentItem: itemHost
    default property alias contentData: itemHost.data

    property var entries: []
    property var localOrder: ["builtin:network", "builtin:bluetooth", "builtin:volume", "builtin:clock"]
    property var orderedEntries: []
    property var previewEntries: []
    property var draggedItem: null
    property real dragPointerX: 0
    property real dragGrabOffset: 0
    property bool dragMoved: false
    // Neighbours glide to their new slots while dragging and the dropped item
    // settles into place; ordinary relayouts (clock ticks, tray churn) snap.
    property int slideDuration: MotionShared.Motion.duration("topbar.statusItemLayout.slideSettle")
    property bool settling: false
    readonly property real liftScale: 1.06
    readonly property real liftOpacity: 0.96
    // Pulling an item down out of the bar while editing removes it on
    // release. The overlay draws it under the pointer (see the store's
    // outbound drag), so here it only fades out of its slot.
    property string outputKey: ""
    property real outputOffsetX: 0
    property real outputOffsetY: 0
    property int pullDistance: 30
    property int pullDirection: 1
    property bool pulledOut: false

    // Room held open in the bar. A gallery drag opens a gap of the incoming
    // item's width in front of `gapKey` ("" = at the end), and an item pulled
    // out leaves one behind that closes again. The bar's window is as wide as
    // the content and cannot grow smoothly, so the window follows the target
    // (`gapLayout`) at once while the items and the pill's drawn edge follow the
    // spring (`gapEff`); `gapPending` is the part not yet travelled.
    property string gapKey: ""
    property real gapTarget: 0
    property real gapEff: 0
    property real gapLayout: 0
    readonly property real gapPending: Math.max(0, gapLayout - gapEff)
    readonly property bool gapActive: gapLayout > 0
    // The entry that is out of the bar (pulled down) and no longer takes room.
    property var excludedEntry: null
    // Newly shown items only pop in once the bar has been up for a moment.
    property bool ready: false

    implicitWidth: orderedEntries.reduce((sum, entry) => sum + entry.item.width, 0)
        + Math.max(0, orderedEntries.length - 1) * itemSpacing
    implicitHeight: orderedEntries.reduce((height, entry) => Math.max(height, entry.item.height), 0)
    width: implicitWidth
    height: implicitHeight

    function keyIndex(key) {
        const order = orderStore && orderStore.order ? orderStore.order : localOrder
        const index = order.indexOf(key)
        return index < 0 ? Number.MAX_SAFE_INTEGER : index
    }

    function resolveKey(item, key, addressKey) {
        let candidate = key
        const duplicate = entries.find(entry => entry.item !== item && entry.key === candidate)
        if (duplicate && addressKey) {
            const servicePart = addressKey.split("|")[0]
            candidate += ":" + encodeURIComponent(servicePart)
        }
        return candidate
    }

    function registerItem(item, key, addressKey) {
        if (!item || !key)
            return ""
        let entry = entries.find(candidate => candidate.item === item)
        const resolved = resolveKey(item, key, addressKey || "")
        if (entry) {
            if (entry.key !== resolved) {
                releaseDescription(entry)
                entry.key = resolved
                entry.addressKey = addressKey || ""
                retainDescription(entry)
            }
        } else {
            entry = { item: item, key: resolved, addressKey: addressKey || "" }
            entries = entries.concat([entry])
            retainDescription(entry)
        }
        if (orderStore && orderStore.registerItem)
            orderStore.registerItem(resolved)
        if (!localOrder.includes(resolved)) {
            if (resolved.startsWith("tray:") || resolved.startsWith("tray-fallback:")) {
                let firstBuiltin = localOrder.length
                for (const builtin of ["builtin:network", "builtin:bluetooth",
                                       "builtin:volume", "builtin:clock"]) {
                    const index = localOrder.indexOf(builtin)
                    if (index >= 0)
                        firstBuiltin = Math.min(firstBuiltin, index)
                }
                localOrder.splice(firstBuiltin, 0, resolved)
            } else {
                localOrder.push(resolved)
            }
        }
        rebuild()
        return resolved
    }

    function unregisterItem(item, key) {
        const entry = entries.find(candidate => candidate.item === item
            && (!key || candidate.key === key || candidate.addressKey === key))
        if (!entry)
            return
        if (draggedItem === entry)
            endDrag(item, entry.key, false)
        releaseDescription(entry)
        if (entry.slide)
            entry.slide.destroy()
        if (entry.lift)
            entry.lift.destroy()
        if (entry.shift)
            entry.shift.destroy()
        if (excludedEntry === entry)
            excludedEntry = null
        entries = entries.filter(candidate => candidate !== entry)
        rebuild()
    }

    function describedValue(item, name) {
        return item && item[name] !== undefined ? String(item[name]) : ""
    }

    // Tells the store what a bar item is called so the edit gallery can list
    // it while it is hidden.
    function retainDescription(entry) {
        if (menuBarEditable && orderStore && orderStore.retainItem)
            orderStore.retainItem(entry.key, describedValue(entry.item, "editTitle"),
                                  describedValue(entry.item, "editIcon"),
                                  describedValue(entry.item, "editGlyph"))
    }

    function releaseDescription(entry) {
        if (menuBarEditable && orderStore && orderStore.releaseItem)
            orderStore.releaseItem(entry.key)
    }

    function describeItem(item) {
        const entry = entries.find(candidate => candidate.item === item)
        if (entry && menuBarEditable && orderStore && orderStore.describeItem)
            orderStore.describeItem(entry.key, describedValue(item, "editTitle"),
                                    describedValue(item, "editIcon"),
                                    describedValue(item, "editGlyph"))
    }

    // The chosen display variant of an item (re-evaluated when the choice
    // changes, as `variants` is read here).
    function variantFor(key) {
        if (!orderStore)
            return ""
        const chosen = orderStore.variants
        return chosen && chosen[key] !== undefined ? chosen[key] : orderStore.variantOf(key)
    }

    // App status icons: the only items that reorder without Edit Menu Bar.
    function isTrayKey(key) {
        return !!key && (key.startsWith("tray:") || key.startsWith("tray-fallback:"))
    }

    function isRemovable(key) {
        return !!key && key.startsWith("builtin:") && key !== "builtin:clock"
            && key !== "builtin:astrea" && key !== "builtin:apps"
    }

    function hideItem(key) {
        if (!isRemovable(key) || !orderStore || !orderStore.setHidden)
            return false
        return orderStore.setHidden(key, true)
    }

    function isHidden(key) {
        if (!!hiddenKeys && hiddenKeys.indexOf(key) >= 0)
            return true
        if (allowSideChanges && orderStore && orderStore.sideOf)
            return orderStore.sideOf(key) !== side
        const onLeft = key.startsWith("builtin:") && !!leftKeys && leftKeys.indexOf(key) >= 0
        return (side === "left") !== onLeft
    }

    function rebuild() {
        for (const entry of entries) {
            if (!entry.item)
                continue
            const host = isHidden(entry.key) ? hiddenHost : itemHost
            if (entry.item.parent !== host)
                entry.item.parent = host
        }
        const live = entries.filter(entry => entry.item && !isHidden(entry.key)
            && entry.item.visible && entry.item.width > 0)
        live.sort((a, b) => {
            const ai = keyIndex(a.key)
            const bi = keyIndex(b.key)
            return ai === bi ? a.key.localeCompare(b.key) : ai - bi
        })
        const previous = orderedEntries
        const added = live.filter(entry => !previous.includes(entry))
        const removed = previous.filter(entry => !live.includes(entry))
        const membershipChanged = added.length > 0 || removed.length > 0
        if (dragActive && membershipChanged) {
            draggedItem = null
            dragMoved = false
            excludedEntry = null
            clearGap()
            previewEntries = live.slice(0)
        }
        const animateChange = ready && editing && !dragActive
        if (removed.length > 0 && excludedEntry && removed.includes(excludedEntry)) {
            // The pulled item is gone: its room is already closing.
            excludedEntry = null
        } else if (removed.length > 0 && animateChange && gapLayout <= 0 && removed[0].item) {
            leaveGap(removed[0], nextKeyAfter(removed[0], previous.filter(
                entry => !removed.includes(entry) || entry === removed[0])))
        }
        if (added.length > 0 && gapLayout > 0 && !excludedEntry) {
            // The new item takes the place that was opened for it.
            clearGap()
        }
        for (const entry of added) {
            entry.fresh = true
            if (animateChange)
                popIn(entry)
        }
        orderedEntries = live
        if (!dragActive)
            previewEntries = live.slice(0)
        positionEntries(false)
    }

    function moveItem(entry, x, snap) {
        const animate = !snap && !entry.fresh && (dragActive || settling || gapLayout > 0)
            && slideDuration > 0
        if (!entry.slide && animate)
            entry.slide = slideComponent.createObject(layout, { target: entry.item })
        if (!animate) {
            if (entry.slide)
                entry.slide.stop()
            entry.item.x = x
            return
        }
        if (entry.slide.running && entry.slide.to === x)
            return
        if (!entry.slide.running && entry.item.x === x)
            return
        entry.slide.stop()
        entry.slide.to = x
        entry.slide.start()
    }

    function setLifted(entry, lifted, pop) {
        if (!entry || !entry.item)
            return
        if (!entry.lift)
            entry.lift = liftComponent.createObject(layout, { target: entry.item })
        entry.lift.stop()
        entry.lift.scaleTo = lifted ? liftScale : 1
        entry.lift.opacityTo = lifted ? liftOpacity : 1
        entry.lift.settle = !!pop
        entry.lift.start()
    }

    // A newly placed item fades in and settles from slightly small.
    function popIn(entry) {
        if (!entry || !entry.item)
            return
        entry.item.scale = 0.88
        entry.item.opacity = 0
        setLifted(entry, false, true)
    }

    function followPointer() {
        if (!draggedItem || !draggedItem.item || !dragMoved)
            return
        const item = draggedItem.item
        if (draggedItem.slide)
            draggedItem.slide.stop()
        const maxX = Math.max(0, implicitWidth - item.width)
        item.x = allowSideChanges ? dragPointerX - dragGrabOffset
                                 : Math.max(0, Math.min(maxX, dragPointerX - dragGrabOffset))
    }

    // Moves the layout's items to their slots; `snap` skips the glide (the
    // window itself just resized, so the items must not travel with it).
    function positionEntries(snap) {
        let items = dragActive ? previewEntries : orderedEntries
        if (excludedEntry)
            items = items.filter(entry => entry !== excludedEntry)
        // The height first, so the first pass already centres the items.
        implicitHeight = items.reduce((h, entry) => Math.max(h, entry.item ? entry.item.height : 0), 0)
        const gapWidth = gapLayout
        let gapPlaced = gapWidth <= 0
        let beforeGap = true
        let x = 0
        for (let i = 0; i < items.length; ++i) {
            const entry = items[i]
            if (!entry.item)
                continue
            if (!gapPlaced && entry.key === gapKey) {
                x += gapWidth + itemSpacing
                gapPlaced = true
                beforeGap = false
            }
            entry.slotX = x
            entry.beforeGap = beforeGap
            entry.item.y = Math.round((implicitHeight - entry.item.height) / 2)
            entry.item.z = entry === draggedItem ? 2 : 0
            if (entry !== draggedItem || !dragMoved)
                moveItem(entry, x, snap)
            entry.fresh = false
            x += entry.item.width + itemSpacing
        }
        if (!gapPlaced)
            x += gapWidth + itemSpacing
        implicitWidth = Math.max(0, x - ((items.length || gapWidth > 0) ? itemSpacing : 0))
        applyGapShift()
        followPointer()
        slotsChanged()
    }

    // ── Gap ──────────────────────────────────────────────────────────────────
    // Entries on the side of the gap that stays put on screen are carried by
    // the part of the gap that has not opened (or closed) yet, so they never
    // jump when the window resizes.
    function applyGapShift() {
        const pending = gapPending
        const items = dragActive ? previewEntries : orderedEntries
        for (const entry of items) {
            if (!entry.item)
                continue
            let shift = 0
            if (pending > 0 && entry !== excludedEntry)
                shift = side === "left" ? (entry.beforeGap ? 0 : -pending)
                                        : (entry.beforeGap ? pending : 0)
            if (!entry.shift) {
                if (shift === 0)
                    continue
                entry.shift = translateComponent.createObject(layout)
                entry.item.transform = [entry.shift]
            }
            entry.shift.x = shift
        }
    }

    function retargetGap(width) {
        gapSpring.stop()
        if (!MotionShared.Motion.enabled) { gapEff = width; return }
        gapSpring.to = width
        gapSpring.start()
    }

    function openGap(key, width) {
        if (draggedItem || excludedEntry || width <= 0)
            return
        const resized = gapLayout !== width
        gapKey = key
        gapTarget = width
        gapLayout = width
        retargetGap(width)
        positionEntries(resized)
    }

    function closeGap() {
        if (gapTarget <= 0)
            return
        gapTarget = 0
        retargetGap(0)
    }

    // Drops the gap at once (an item took its place, or it finished closing).
    function clearGap() {
        gapSpring.stop()
        gapTarget = 0
        gapLayout = 0
        gapEff = 0
        gapKey = ""
    }

    // `entry` has left the bar: its room closes like a gap that starts full.
    function leaveGap(entry, nextKey) {
        if (!entry.item || entry.item.width <= 0)
            return
        gapKey = nextKey
        gapTarget = 0
        gapLayout = entry.item.width
        gapEff = gapLayout
        retargetGap(0)
    }

    function nextKeyAfter(entry, list) {
        const index = list.indexOf(entry)
        for (let i = index + 1; index >= 0 && i < list.length; ++i) {
            if (list[i] !== excludedEntry)
                return list[i].key
        }
        return ""
    }

    function syncDropProbe() {
        const store = orderStore
        if (!menuBarEditable || !store || store.dropGapWidth === undefined)
            return
        const mine = store.dropActive && store.dropOutput === outputKey
            && (store.dropSide === side || (store.dropSide === "" && side === "right"))
            && store.dropGapWidth > 0
        if (mine)
            openGap(store.dropBefore, store.dropGapWidth)
        else
            closeGap()
    }

    onGapEffChanged: {
        applyGapShift()
        if (gapTarget <= 0 && gapLayout > 0 && gapEff <= 0.5) {
            clearGap()
            if (!dragActive)
                excludedEntry = null
            positionEntries(true)
        } else if (excludedEntry && gapTarget > 0 && !pulledOut && gapEff >= gapTarget - 0.5) {
            // The pulled item came back and its slot is open again.
            excludedEntry = null
            clearGap()
            positionEntries(true)
        }
    }

    // Resting slots of the visible items, in this layout's coordinates.
    function slotGeometry() {
        const keys = []
        const lefts = []
        const rights = []
        for (const entry of orderedEntries) {
            if (!entry.item || entry.slotX === undefined)
                continue
            keys.push(entry.key)
            lefts.push(entry.slotX)
            rights.push(entry.slotX + entry.item.width)
        }
        return { keys: keys, lefts: lefts, rights: rights }
    }

    function beginDrag(item, key, sceneX) {
        const entry = entries.find(candidate => candidate.item === item
            && (!key || candidate.key === key))
        if (!entry || draggedItem)
            return false
        // A gap held open for a gallery drag or a closing removal ends here.
        if (gapLayout > 0 && !excludedEntry) {
            clearGap()
            positionEntries(true)
        }
        draggedItem = entry
        crossSide = ""
        crossBefore = ""
        dragMoved = false
        previewEntries = orderedEntries.slice(0)
        dragPointerX = sceneX === undefined ? item.x + item.width / 2
                                            : mapFromItem(null, sceneX, 0).x
        dragGrabOffset = Math.max(0, Math.min(item.width, dragPointerX - item.x))
        setLifted(entry, true)
        positionEntries()
        // The edit gallery stays open while items are rearranged.
        if (popupController && popupController.surfaceRequired
                && !(editing && popupController.kind === 7))
            popupController.close()
        return true
    }

    function updateDrag(item, key, sceneX) {
        if (!draggedItem || draggedItem.item !== item || (key && draggedItem.key !== key))
            return false
        // The lifted item is scaled, so mapped pointer positions carry float
        // noise; round it so a pointer resting on a neighbour's centre is a
        // stable tie instead of flipping between slots.
        dragPointerX = Math.round(mapFromItem(null, sceneX, 0).x * 100) / 100
        if (crossSide !== "") {
            dragMoved = true
            followPointer()
            return true
        }
        const others = previewEntries.filter(entry => entry !== draggedItem)
        let targetIndex = 0
        for (const entry of others) {
            // Compare against resting slots, not mid-glide positions.
            const slot = entry.slotX === undefined ? entry.item.x : entry.slotX
            const center = slot + entry.item.width / 2
            if (dragPointerX > center)
                ++targetIndex
        }
        targetIndex = Math.max(0, Math.min(others.length, targetIndex))
        const next = others.slice(0)
        next.splice(targetIndex, 0, draggedItem)
        if (next.some((entry, index) => previewEntries[index] !== entry))
            previewEntries = next
        dragMoved = true
        // An item pulled out and back keeps its slot open where it now is.
        if (excludedEntry)
            gapKey = nextKeyAfter(draggedItem, previewEntries)
        positionEntries()
        return true
    }

    // Follows a drag's vertical travel; returns whether the item is out.
    function trackPull(item, key, sceneX, sceneY, pressSceneY) {
        if (!draggedItem || draggedItem.item !== item || (key && draggedItem.key !== key))
            return false
        if (allowSideChanges && editing && orderStore && orderStore.dropTarget) {
            const target = orderStore.dropTarget(outputKey, sceneX + outputOffsetX, sceneY + outputOffsetY)
            crossSide = target.inside && target.side !== side ? target.side : ""
            crossBefore = crossSide !== "" ? target.before : ""
            if (crossSide !== "")
                orderStore.probeDrop(outputKey, sceneX + outputOffsetX, sceneY + outputOffsetY, item.width)
            else
                orderStore.clearDropProbe()
        }
        const out = crossSide === "" && editing && isRemovable(draggedItem.key)
            && (sceneY - pressSceneY) * pullDirection > pullDistance
        if (out !== pulledOut) {
            pulledOut = out
            setPulled(draggedItem, out)
        }
        if (orderStore && orderStore.updateOutboundDrag)
            orderStore.updateOutboundDrag(outputKey, out ? draggedItem.key : "",
                                          sceneX + outputOffsetX, sceneY + outputOffsetY, out)
        return out
    }

    // Ends a pull: `removed` when the release hid the item.
    function finishPull(removed) {
        const wasOut = pulledOut
        pulledOut = false
        if (orderStore && orderStore.endOutboundDrag)
            orderStore.endOutboundDrag(removed && wasOut)
    }

    function setPulled(entry, out) {
        if (!entry || !entry.item)
            return
        if (!entry.lift)
            entry.lift = liftComponent.createObject(layout, { target: entry.item })
        entry.lift.stop()
        entry.lift.scaleTo = out ? 0.6 : liftScale
        entry.lift.opacityTo = out ? 0 : liftOpacity
        entry.lift.settle = false
        entry.lift.start()
        if (out) {
            // The remaining items close over its slot.
            excludedEntry = entry
            leaveGap(entry, nextKeyAfter(entry, previewEntries))
            positionEntries()
        } else if (excludedEntry === entry) {
            // Back over the bar: its slot opens again; the item rejoins once
            // the room is there.
            gapTarget = entry.item.width
            gapLayout = Math.max(gapLayout, gapTarget)
            gapKey = nextKeyAfter(entry, previewEntries)
            retargetGap(gapTarget)
            positionEntries()
        }
    }

    function endDrag(item, key, commit) {
        if (!draggedItem || draggedItem.item !== item || (key && draggedItem.key !== key))
            return false
        const candidate = previewEntries.map(entry => entry.key)
        const original = orderedEntries.map(entry => entry.key)
        const orderChanged = candidate.length !== original.length
            || candidate.some((key, index) => key !== original[index])
        let committed = false
        const destinationSide = crossSide
        const destinationBefore = crossBefore
        if (commit && destinationSide === "" && dragMoved && orderChanged) {
            if (orderStore && orderStore.commitVisibleOrder)
                committed = orderStore.commitVisibleOrder(candidate)
            else {
                const visibleSet = new Set(orderedEntries.map(entry => entry.key))
                const positions = []
                for (let i = 0; i < localOrder.length; ++i) {
                    if (visibleSet.has(localOrder[i]))
                        positions.push(i)
                }
                for (let i = 0; i < positions.length; ++i)
                    localOrder[positions[i]] = candidate[i]
                committed = true
            }
        }
        const dropped = draggedItem
        if (pulledOut)
            finishPull(false)
        // A pulled item that is let go outside stays out (the caller hides
        // it); one that never made it back is simply put in its slot.
        const leaving = excludedEntry === dropped && gapTarget <= 0 && !commit
        settling = true
        settleTimer.restart()
        draggedItem = null
        dragMoved = false
        if (excludedEntry && !leaving) {
            excludedEntry = null
            clearGap()
        }
        if (leaving)
            leavingGuard.restart()
        setLifted(dropped, false)
        crossSide = ""
        crossBefore = ""
        rebuild()
        if (allowSideChanges && orderStore) {
            orderStore.clearDropProbe()
            if (commit && destinationSide !== "")
                committed = orderStore.showItemAt(dropped.key, destinationBefore, destinationSide)
        }
        return committed
    }

    Timer {
        id: settleTimer
        interval: layout.slideDuration + 120
        onTriggered: layout.settling = false
    }

    // Neighbours glide on a critically damped spring: they start quickly,
    // arrive without overshoot and can be re-aimed mid-flight.
    Component {
        id: slideComponent
        SpringAnimation {
            property: "x"
            spring: MotionShared.Motion.number("topbar.statusItemLayout.slideSpring", "spring")
            damping: MotionShared.Motion.number("topbar.statusItemLayout.slideSpring", "damping")
            epsilon: MotionShared.Motion.number("topbar.statusItemLayout.slideSpring", "epsilon")
        }
    }

    Component {
        id: translateComponent
        Translate {}
    }

    Component {
        id: liftComponent
        ParallelAnimation {
            id: lift
            property Item target: null
            property real scaleTo: 1
            property real opacityTo: 1
            // A newly placed item settles with a tiny overshoot; lifting and
            // putting down are plain decelerations.
            property bool settle: false
            NumberAnimation {
                target: lift.target
                property: "scale"
                to: lift.scaleTo
                duration: MotionShared.Motion.duration(lift.settle ? "topbar.statusItemLayout.settleMove" : "topbar.statusItemLayout.liftMove")
                easing: MotionShared.Motion.curve(lift.settle ? "topbar.statusItemLayout.settleMove" : "topbar.statusItemLayout.liftMove")
            }
            NumberAnimation {
                target: lift.target
                property: "opacity"
                to: lift.opacityTo
                duration: MotionShared.Motion.duration(lift.settle ? "topbar.statusItemLayout.settleFade" : "topbar.statusItemLayout.liftFade")
                easing: MotionShared.Motion.curve(lift.settle ? "topbar.statusItemLayout.settleFade" : "topbar.statusItemLayout.liftFade")
            }
        }
    }

    SpringAnimation {
        id: gapSpring
        target: layout
        property: "gapEff"
        spring: MotionShared.Motion.number("topbar.statusItemLayout.gapSpring", "spring")
        damping: MotionShared.Motion.number("topbar.statusItemLayout.gapSpring", "damping")
        epsilon: MotionShared.Motion.number("topbar.statusItemLayout.gapSpring", "epsilon")
    }

    // Safety net: an item pulled out that never got hidden stops holding room.
    Timer {
        id: leavingGuard
        interval: 600
        onTriggered: {
            if (!layout.dragActive && layout.excludedEntry) {
                layout.excludedEntry = null
                layout.clearGap()
                layout.positionEntries(true)
            }
        }
    }

    Timer {
        id: readyTimer
        interval: 1200
        running: true
        onTriggered: layout.ready = true
    }

    onEditingChanged: {
        if (editing) {
            // Popovers make way for the gallery.
            if (popupController && popupController.surfaceRequired
                    && popupController.kind !== 7)
                popupController.close()
        } else if (draggedItem) {
            endDrag(draggedItem.item, draggedItem.key, false)
        }
    }
    // Changes made while editing (an item placed or taken out) glide.
    function noteStoreChange() {
        if (editing && !dragActive) {
            settling = true
            settleTimer.restart()
        }
    }
    onOrderStoreChanged: rebuild()
    onHiddenKeysChanged: { noteStoreChange(); rebuild() }
    onLeftKeysChanged: { noteStoreChange(); rebuild() }
    onCenterKeysChanged: { noteStoreChange(); rebuild() }
    Connections {
        target: layout.orderStore
        function onOrderChanged() { layout.noteStoreChange(); layout.rebuild() }
        function onCenterItemsChanged() { layout.noteStoreChange(); layout.rebuild() }
        function onLeftItemsChanged() { if (layout.allowSideChanges) { layout.noteStoreChange(); layout.rebuild() } }
        function onDropProbeChanged() { layout.syncDropProbe() }
    }
    Item {
        id: itemHost
        anchors.fill: parent

        // Soft shadow under the lifted item while it is carried.
        RectangularShadow {
            id: dragShadow
            property Item carried: null
            readonly property bool shown: layout.dragMoved && !layout.pulledOut
                && !!layout.draggedItem
            visible: opacity > 0.01 && !!carried
            opacity: shown ? 1 : 0
            z: 1
            width: carried ? carried.width * carried.scale - 6 : 0
            height: carried ? carried.height * carried.scale - 6 : 0
            x: carried ? carried.x + (carried.width - width) / 2 : 0
            y: carried ? carried.y + (carried.height - height) / 2 + 3 : 0
            radius: 9
            blur: 12
            offset.y: 2
            color: Qt.rgba(0, 0, 0, 0.34)
            Behavior on opacity { NumberAnimation { duration: MotionShared.Motion.duration("topbar.statusItemLayout.ms160OutCubic"); easing: MotionShared.Motion.curve("topbar.statusItemLayout.ms160OutCubic") } }
            Connections {
                target: layout
                function onDraggedItemChanged() {
                    if (layout.draggedItem)
                        dragShadow.carried = layout.draggedItem.item
                }
            }
        }
    }
    Item { id: hiddenHost; visible: false }
}
