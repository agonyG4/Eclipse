.pragma library

function entriesByWindowId(entries) {
    const byId = Object.create(null)
    for (const entry of entries)
        byId[entry.windowId] = entry
    return byId
}

function windowRowsMatch(rows, entries) {
    if (rows.count !== entries.length)
        return false
    for (var index = 0; index < entries.length; ++index) {
        if (rows.get(index).windowId !== entries[index].windowId)
            return false
    }
    return true
}

// Keep delegates attached to their window when a snapshot changes metadata
// or moves a window to a different position.
function updateWindowRows(rows, entries) {
    const byId = entriesByWindowId(entries)
    for (var index = rows.count - 1; index >= 0; --index) {
        const windowId = rows.get(index).windowId
        if (byId[windowId] === undefined)
            rows.remove(index)
    }
    for (var row = 0; row < entries.length; ++row) {
        const windowId = entries[row].windowId
        var current = row
        while (current < rows.count && rows.get(current).windowId !== windowId)
            ++current
        if (current === rows.count)
            rows.insert(row, { windowId })
        else if (current !== row)
            rows.move(current, row, 1)
    }
}

// Lays the trailing group (tiles in slotOrder, then the Trash) out for the
// given growths. Each cell sits behind the spacing it owns, which grows
// with it, so a half-open slot costs half a slot. Returns the cell starts,
// the group's extent and how many slots it holds in total.
function layoutTrailing(order, growth, trash, cell, spacing) {
    var starts = ({})
    var before = 0
    var cursor = 0
    for (var index = 0; index < order.length; ++index) {
        const id = order[index]
        const open = growth[id] === undefined ? 1 : growth[id]
        const start = cursor + spacing * open * Math.min(1, before)
        starts[id] = start
        cursor = start + open * cell
        before += open
    }
    const trashStart = cursor + spacing * trash * Math.min(1, before)
    starts["trash"] = trashStart
    cursor = trashStart + trash * cell
    before += trash
    return { starts: starts, extent: cursor, slots: before }
}

function finalTrailing(tileCount, trash, cell, spacing, gap) {
    var order = []
    for (var index = 0; index < tileCount; ++index)
        order.push(String(index))
    const layout = layoutTrailing(order, ({}), trash, cell, spacing)
    layout.gap = gap * Math.min(1, layout.slots)
    return layout
}


// Where a resting slot's item sits while sourceIndex is lifted toward targetIndex.
function slotPreviewIndex(originalIndex, sourceIndex, targetIndex) {
    if (originalIndex === sourceIndex)
        return targetIndex
    if (sourceIndex < targetIndex
        && originalIndex > sourceIndex && originalIndex <= targetIndex)
        return originalIndex - 1
    if (sourceIndex > targetIndex
        && originalIndex >= targetIndex && originalIndex < sourceIndex)
        return originalIndex + 1
    return originalIndex
}


// Compute the shared magnification wave and hit targets in primary-axis coordinates.
function hoverLayout(count, itemAt, restingCenter, geometry) {
    const scales = []
    const extras = []
    const prefixes = []
    let totalExtra = 0
    let hoveredIndex = -1
    let closestIndex = -1
    let closestDistance = Number.POSITIVE_INFINITY
    const localPointer = geometry.pointer + geometry.halfExtent

    for (let index = 0; index < count; ++index) {
        const item = itemAt(index)
        if (!item)
            continue

        const center = restingCenter(item)
        const extent = geometry.vertical ? item.height : item.width
        const start = center - extent / 2
        const slotHovered = geometry.pointerInside && localPointer >= start
            && localPointer < start + extent
        if (slotHovered)
            hoveredIndex = index

        let scale = geometry.liftActive && slotHovered ? geometry.liftScale : 1
        if (geometry.magnificationActive) {
            const distance = Math.abs(geometry.pointer - (center - geometry.halfExtent))
            const t = Math.min(distance / geometry.radius, 1)
            const influence = t < 1 ? 0.5 * (1 + Math.cos(Math.PI * t)) : 0
            scale = 1 + (geometry.maximumScale - 1) * influence
            if (distance < closestDistance) {
                closestDistance = distance
                closestIndex = index
            }
        }
        const extra = geometry.magnificationActive ? geometry.iconSize * (scale - 1) : 0
        scales[index] = scale
        extras[index] = extra
        prefixes[index] = totalExtra
        totalExtra += extra
    }

    return { scales, extras, prefixes, totalExtra, hoveredIndex, closestIndex }
}
