import QtQuick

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
    property int slideDuration: 220
    property bool settling: false
    readonly property real liftScale: 1.12
    readonly property real liftOpacity: 0.85
    // Pulling an item down out of the bar while editing removes it on
    // release. The overlay draws it under the pointer (see the store's
    // outbound drag), so here it only fades out of its slot.
    property string outputKey: ""
    property real outputOffsetX: 0
    property real outputOffsetY: 0
    property int pullDistance: 30
    property bool pulledOut: false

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
    }

    function hideItem(key) {
        if (!isRemovable(key) || !orderStore || !orderStore.setHidden)
            return false
        return orderStore.setHidden(key, true)
    }

    function isHidden(key) {
        if (!!hiddenKeys && hiddenKeys.indexOf(key) >= 0)
            return true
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
        const membershipChanged = live.length !== orderedEntries.length
            || live.some(entry => !orderedEntries.includes(entry))
        if (dragActive && membershipChanged) {
            draggedItem = null
            dragMoved = false
            previewEntries = live.slice(0)
        }
        orderedEntries = live
        if (!dragActive)
            previewEntries = live.slice(0)
        positionEntries()
    }

    function moveItem(entry, x) {
        const animate = (dragActive || settling) && slideDuration > 0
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

    function setLifted(entry, lifted) {
        if (!entry || !entry.item)
            return
        if (!entry.lift)
            entry.lift = liftComponent.createObject(layout, { target: entry.item })
        entry.lift.stop()
        entry.lift.scaleTo = lifted ? liftScale : 1
        entry.lift.opacityTo = lifted ? liftOpacity : 1
        entry.lift.start()
    }

    function followPointer() {
        if (!draggedItem || !draggedItem.item || !dragMoved)
            return
        const item = draggedItem.item
        if (draggedItem.slide)
            draggedItem.slide.stop()
        const maxX = Math.max(0, implicitWidth - item.width)
        item.x = Math.max(0, Math.min(maxX, dragPointerX - dragGrabOffset))
    }

    function positionEntries() {
        const items = dragActive ? previewEntries : orderedEntries
        // The height first, so the first pass already centres the items.
        implicitHeight = items.reduce((h, entry) => Math.max(h, entry.item ? entry.item.height : 0), 0)
        let x = 0
        for (let i = 0; i < items.length; ++i) {
            const entry = items[i]
            if (!entry.item)
                continue
            entry.slotX = x
            entry.item.y = Math.round((implicitHeight - entry.item.height) / 2)
            entry.item.z = entry === draggedItem ? 2 : 0
            if (entry !== draggedItem || !dragMoved)
                moveItem(entry, x)
            x += entry.item.width + itemSpacing
        }
        implicitWidth = Math.max(0, x - (items.length ? itemSpacing : 0))
        followPointer()
        slotsChanged()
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
        draggedItem = entry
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
        positionEntries()
        return true
    }

    // Follows a drag's vertical travel; returns whether the item is out.
    function trackPull(item, key, sceneX, sceneY, pressSceneY) {
        if (!draggedItem || draggedItem.item !== item || (key && draggedItem.key !== key))
            return false
        const out = editing && isRemovable(draggedItem.key)
            && sceneY - pressSceneY > pullDistance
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
        entry.lift.start()
    }

    function endDrag(item, key, commit) {
        if (!draggedItem || draggedItem.item !== item || (key && draggedItem.key !== key))
            return false
        const candidate = previewEntries.map(entry => entry.key)
        const original = orderedEntries.map(entry => entry.key)
        const orderChanged = candidate.length !== original.length
            || candidate.some((key, index) => key !== original[index])
        let committed = false
        if (commit && dragMoved && orderChanged) {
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
        settling = true
        settleTimer.restart()
        draggedItem = null
        dragMoved = false
        setLifted(dropped, false)
        rebuild()
        return committed
    }

    Timer {
        id: settleTimer
        interval: layout.slideDuration + 40
        onTriggered: layout.settling = false
    }

    Component {
        id: slideComponent
        NumberAnimation {
            property: "x"
            duration: layout.slideDuration
            easing.type: Easing.OutCubic
        }
    }

    Component {
        id: liftComponent
        ParallelAnimation {
            id: lift
            property Item target: null
            property real scaleTo: 1
            property real opacityTo: 1
            NumberAnimation {
                target: lift.target
                property: "scale"
                to: lift.scaleTo
                duration: 160
                easing.type: Easing.OutBack
                easing.overshoot: 2
            }
            NumberAnimation {
                target: lift.target
                property: "opacity"
                to: lift.opacityTo
                duration: 140
                easing.type: Easing.OutCubic
            }
        }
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
    onOrderStoreChanged: rebuild()
    onHiddenKeysChanged: rebuild()
    onLeftKeysChanged: rebuild()
    Connections {
        target: layout.orderStore
        function onOrderChanged() { layout.rebuild() }
    }
    Item { id: itemHost; anchors.fill: parent }
    Item { id: hiddenHost; visible: false }
}
