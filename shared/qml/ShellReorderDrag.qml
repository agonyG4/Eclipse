import QtQuick

Item {
    id: root
    anchors.fill: parent

    property bool pointerEnabled: true
    property int dragThreshold: 8
    // Optional ShellReorderModel this item reports to, with the item's index
    // and id in it. With a model, a running drag is never stolen by a
    // surrounding scroll view.
    property ShellReorderModel reorderModel: null
    property int itemIndex: -1
    property string itemId: ""
    readonly property bool active: tracking.active
    readonly property point translation: tracking.translation

    signal started(point scenePosition)
    signal moved(point translation, point scenePosition)
    signal dropped(point translation, point scenePosition)
    signal canceled(point scenePosition)

    // Manual input lets a surface keep ownership of an existing press-and-hold gesture.
    function begin(scenePosition: point) {
        startTracking(scenePosition, scenePosition)
    }

    function update(scenePosition: point) {
        if (active && track(scenePosition)) {
            if (reorderModel)
                reorderModel.move(tracking.scenePosition)
            moved(translation, tracking.scenePosition)
        }
    }

    function finish(scenePosition: point) {
        if (!active)
            return
        track(scenePosition)
        tracking.active = false
        if (reorderModel)
            reorderModel.finish(tracking.scenePosition)
        dropped(translation, tracking.scenePosition)
    }

    function cancel() {
        if (!active)
            return
        tracking.active = false
        if (reorderModel)
            reorderModel.cancel()
        canceled(tracking.scenePosition)
    }

    function startTracking(scenePosition: point, pressPosition: point) {
        if (!enabled || active || !Number.isFinite(pressPosition.x) || !Number.isFinite(pressPosition.y))
            return
        tracking.pressPosition = pressPosition
        if (!track(scenePosition))
            return
        tracking.active = true
        if (reorderModel)
            reorderModel.begin(itemIndex, itemId, tracking.scenePosition)
        started(tracking.scenePosition)
    }

    function track(scenePosition: point): bool {
        if (!Number.isFinite(scenePosition.x) || !Number.isFinite(scenePosition.y))
            return false
        tracking.scenePosition = scenePosition
        tracking.translation = Qt.point(scenePosition.x - tracking.pressPosition.x,
                                        scenePosition.y - tracking.pressPosition.y)
        return true
    }

    function handleGrabTransition(transition: int, scenePosition: point, pressPosition: point) {
        if (transition === PointerDevice.GrabExclusive)
            startTracking(scenePosition, pressPosition)
        else if (transition === PointerDevice.UngrabExclusive)
            finish(scenePosition)
        else if (transition === PointerDevice.CancelGrabExclusive)
            cancel()
    }

    QtObject {
        id: tracking
        property bool active: false
        property point pressPosition
        property point scenePosition
        property point translation
    }

    DragHandler {
        id: handler
        target: null
        grabPermissions: root.reorderModel
            ? PointerHandler.CanTakeOverFromAnything
            : PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfDifferentType
              | PointerHandler.ApprovesTakeOverByAnything
        enabled: root.pointerEnabled
        acceptedButtons: Qt.LeftButton
        dragThreshold: root.dragThreshold
        onGrabChanged: (transition, point) => root.handleGrabTransition(
            transition, point.scenePosition, point.scenePressPosition)
        onTranslationChanged: if (active) root.update(centroid.scenePosition)
    }
}
