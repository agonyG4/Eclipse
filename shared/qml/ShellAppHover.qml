import QtQuick

QtObject {
    id: root

    required property var windowEntries
    property var tooltipSurface: null
    property var previewSurface: null
    property bool previewsEnabled: false
    property int minimumEntries: 1
    property string edge: "bottom"
    property rect outputGeometry: Qt.rect(0, 0, 1, 1)
    property string previewTaskKey: ""

    function entriesForPreview(taskKey) {
        if (!root.previewsEnabled || !root.previewSurface || !taskKey)
            return null
        const entries = root.windowEntries(taskKey)
        return entries && entries.length >= Math.max(1, root.minimumEntries) ? entries : null
    }

    function showPreview(taskKey, entries, anchor) {
        root.previewTaskKey = taskKey
        const output = root.outputGeometry
        root.previewSurface.showPreview(taskKey, entries, anchor, root.edge,
                                        output.width, output.height, output.x, output.y)
    }

    function hidePreview() {
        if (root.previewSurface)
            root.previewSurface.hidePreview()
        root.previewTaskKey = ""
    }

    function present(taskKey, label, anchor) {
        const entries = root.entriesForPreview(taskKey)
        if (entries) {
            if (root.tooltipSurface)
                root.tooltipSurface.hideTooltip()
            root.showPreview(taskKey, entries, anchor)
            return
        }
        root.hidePreview()
        if (root.tooltipSurface) {
            if (label)
                root.tooltipSurface.showTooltip(label, anchor, root.edge)
            else
                root.tooltipSurface.hideTooltip()
        }
    }

    // The panel owns dismissal because its hover timers are style-specific.
    function refreshPreview() {
        const entries = root.entriesForPreview(root.previewTaskKey)
        if (!entries)
            return false
        root.showPreview(root.previewTaskKey, entries, root.previewSurface.anchorRect)
        return true
    }

    function liveWindowIds(apps) {
        const ids = []
        for (let row = 0; row < apps.count; ++row) {
            const item = apps.itemAt(row)
            if (!item)
                continue
            const entries = root.windowEntries(item.taskKey) || []
            for (let index = 0; index < entries.length; ++index)
                ids.push(entries[index].windowId)
        }
        return ids
    }
}
