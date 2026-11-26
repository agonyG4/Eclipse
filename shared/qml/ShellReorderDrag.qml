import QtQuick

Item {
    id: root
    anchors.fill: parent

    property bool pointerEnabled: true
    property int dragThreshold: 8
    property alias grabPermissions: handler.grabPermissions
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
        if (active && track(scenePosition))
            moved(translation, tracking.scenePosition)
    }

    function finish(scenePosition: point) {
        if (!active)
            return
        track(scenePosition)
        tracking.active = false
        dropped(translation, tracking.scenePosition)
    }

    function cancel() {
        if (!active)
            return
        tracking.active = false
        canceled(tracking.scenePosition)
    }

    function startTracking(scenePosition: point, pressPosition: point) {
        if (!enabled || active || !Number.isFinite(pressPosition.x) || !Number.isFinite(pressPosition.y))
            return
        tracking.pressPosition = pressPosition
        if (!track(scenePosition))
            return
        tracking.active = true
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
        enabled: root.pointerEnabled
        acceptedButtons: Qt.LeftButton
        dragThreshold: root.dragThreshold
        onGrabChanged: (transition, point) => root.handleGrabTransition(
            transition, point.scenePosition, point.scenePressPosition)
        onTranslationChanged: if (active) root.update(centroid.scenePosition)
    }
}
