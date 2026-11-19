import QtQuick

Timer {
    id: timer
    objectName: "dockTooltipDelay"
    interval: 420
    repeat: false

    required property bool eligible
    required property string taskKey
    required property var tooltipSurface
    property int lifecycleEpoch: 0
    property int queuedEpoch: -1
    property string queuedTaskKey: ""

    signal presentationRequested()
    onTriggered: presentationRequested()

    function cancel() {
        ++lifecycleEpoch
        stop()
        if (tooltipSurface)
            tooltipSurface.hideTooltip()
    }

    function refresh() {
        if (!tooltipSurface || !tooltipSurface.tooltipVisible || !eligible)
            return

        const refreshEpoch = lifecycleEpoch
        const refreshTaskKey = taskKey
        if (queuedEpoch === refreshEpoch && queuedTaskKey === refreshTaskKey)
            return

        queuedEpoch = refreshEpoch
        queuedTaskKey = refreshTaskKey
        Qt.callLater(function() {
            if (timer.queuedEpoch === refreshEpoch && timer.queuedTaskKey === refreshTaskKey) {
                timer.queuedEpoch = -1
                timer.queuedTaskKey = ""
            }

            if (timer.lifecycleEpoch !== refreshEpoch
                || timer.taskKey !== refreshTaskKey
                || !timer.tooltipSurface
                || !timer.tooltipSurface.tooltipVisible
                || !timer.eligible)
                return

            timer.presentationRequested()
        })
    }
}
