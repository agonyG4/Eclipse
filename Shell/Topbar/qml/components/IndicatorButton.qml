import QtQuick
import Astrea.Shared as MotionShared

Item {
    id: control

    ShellBarTheme { id: theme }

    property bool active: false
    property bool interactive: true
    property bool reorderable: false
    property var statusLayout: null
    property string orderKey: ""
    property Item reorderItem: control
    property string mouseAreaObjectName: ""
    property string backgroundObjectName: ""
    // How the item is named in the menu bar gallery while hidden.
    property string editTitle: ""
    property string editIcon: ""
    property string editGlyph: ""
    // Right-click asks the layout for the menu bar menu instead of clicking.
    property bool rightClickOpensBarMenu: true
    // A left click still acts while the menu bar is edited (items with a
    // popover open it); a press and move drags instead.
    property bool clickableWhileEditing: false
    readonly property bool editing: !!statusLayout && statusLayout.editing
    // Outside edit mode only app (tray) icons can be dragged; the built-in
    // items need Edit Menu Bar.
    readonly property bool draggable: control.reorderable && !!statusLayout
        && (statusLayout.editing || statusLayout.isTrayKey(orderKey))
    readonly property bool removable: !!statusLayout && statusLayout.isRemovable(orderKey)
    property int dragStartDistance: 6
    property int acceptedButtons: Qt.LeftButton | Qt.RightButton
    property int fixedWidth: 0
    property int horizontalPadding: theme.spacingContainer
    property int backgroundMargin: theme.spacingTiny
    property real backgroundRadius: theme.shellRadiusMedium - 2
    property color activeColor: theme.shellActive
    property color pressedColor: theme.shellPressed
    property color hoverColor: theme.shellHover
    property color idleColor: "transparent"
    property alias spacing: contentRow.spacing
    readonly property bool hovered: hoverHandler.hovered
    readonly property bool pressed: mouseArea.pressed
    readonly property bool dragging: mouseArea.dragging

    default property alias contentData: contentRow.data
    // Raise the content above the item's own click area when it takes clicks
    // itself (the workspace dots).
    property alias contentZ: contentRow.z

    signal clicked(real anchorX)
    signal buttonClicked(int button, real anchorX)
    signal wheel(var event)
    signal reorderStarted()

    onEditTitleChanged: if (statusLayout) statusLayout.describeItem(reorderItem || control)
    onEditIconChanged: if (statusLayout) statusLayout.describeItem(reorderItem || control)
    onEditGlyphChanged: if (statusLayout) statusLayout.describeItem(reorderItem || control)

    // Edit mode: the item wiggles like on macOS. The animation turns the
    // reorder item (which may be an ancestor of this button) back to rest
    // when it stops.
    SequentialAnimation {
        id: jiggle
        objectName: "editJiggle"
        loops: Animation.Infinite
        running: control.editing && control.reorderable && !mouseArea.dragging && MotionShared.Motion.enabled
            && (MotionShared.Motion.duration("topbar.indicatorButton.wiggleForward") + MotionShared.Motion.duration("topbar.indicatorButton.wiggleBack") > 0)
        property real amplitude: MotionShared.Motion.number("topbar.indicatorButton.wiggleForward", "amplitude")
        NumberAnimation {
            target: control.reorderItem || control
            property: "rotation"
            to: jiggle.amplitude
            duration: MotionShared.Motion.adjust(MotionShared.Motion.rawDuration("topbar.indicatorButton.wiggleForward") + (control.orderKey.length % 5) * MotionShared.Motion.number("topbar.indicatorButton.wiggleForward", "variation"), 1, "topbar")
            easing: MotionShared.Motion.curve("topbar.indicatorButton.wiggleForward")
        }
        NumberAnimation {
            target: control.reorderItem || control
            property: "rotation"
            to: -jiggle.amplitude
            duration: MotionShared.Motion.adjust(MotionShared.Motion.rawDuration("topbar.indicatorButton.wiggleBack") + (control.orderKey.length % 3) * MotionShared.Motion.number("topbar.indicatorButton.wiggleBack", "variation"), 1, "topbar")
            easing: MotionShared.Motion.curve("topbar.indicatorButton.wiggleBack")
        }
        onRunningChanged: {
            if (!running) {
                const item = control.reorderItem || control
                item.rotation = 0
            }
        }
    }

    width: fixedWidth > 0 ? fixedWidth : contentRow.implicitWidth + horizontalPadding
    height: 34

    Rectangle {
        objectName: control.backgroundObjectName
        anchors.fill: parent
        anchors.margins: control.backgroundMargin
        radius: control.backgroundRadius
        color: control.active ? control.activeColor
             : control.pressed ? control.pressedColor
             : control.hovered ? control.hoverColor
             : control.idleColor

        Behavior on color { ColorAnimation { duration: theme.animationMicro } }
    }

    HoverHandler { id: hoverHandler }

    Row {
        id: contentRow
        anchors.centerIn: parent
        spacing: theme.spacingMicro
    }

    MouseArea {
        id: mouseArea
        objectName: control.mouseAreaObjectName
        anchors.fill: parent
        property bool holdConsumed: false
        property bool dragging: false
        property bool dragThresholdCrossed: false
        property real pressSceneX: 0
        property real pressSceneY: 0
        property real lastSceneY: 0
        enabled: control.interactive || control.reorderable
        acceptedButtons: control.acceptedButtons
        hoverEnabled: control.interactive || control.reorderable
        cursorShape: control.reorderable && dragging ? Qt.ClosedHandCursor
            : control.interactive ? Qt.PointingHandCursor : Qt.ArrowCursor

        Timer {
            id: holdTimer
            interval: control.statusLayout ? control.statusLayout.holdInterval : 500
            repeat: false
            onTriggered: {
                if (mouseArea.pressed && control.draggable) {
                    mouseArea.holdConsumed = true
                    const item = control.reorderItem || control
                    mouseArea.dragging = control.statusLayout.beginDrag(item, control.orderKey,
                                                                        mouseArea.pressSceneX)
                    if (mouseArea.dragging)
                        control.reorderStarted()
                }
            }
        }

        onPressed: mouse => {
            holdConsumed = false
            dragging = false
            dragThresholdCrossed = false
            if (mouse.button === Qt.LeftButton && control.draggable) {
                const point = control.mapToItem(null, mouse.x, mouse.y)
                pressSceneX = point.x
                pressSceneY = point.y
                lastSceneY = point.y
                // Super-drag reorders at once, like Command-drag on macOS.
                // While editing, an item that takes clicks waits for the
                // pointer to move; the others lift at once.
                if ((control.editing && !control.clickableWhileEditing)
                        || (mouse.modifiers & Qt.MetaModifier)) {
                    holdTimer.stop()
                    holdTimer.triggered()
                } else {
                    holdTimer.start()
                }
            }
        }

        onPositionChanged: mouse => {
            if (!pressed)
                return
            const point = control.mapToItem(null, mouse.x, mouse.y)
            lastSceneY = point.y
            const holdMoveThreshold = control.statusLayout
                ? control.statusLayout.dragThreshold : 8
            if (holdTimer.running && (Math.abs(point.x - pressSceneX) >= holdMoveThreshold
                                      || Math.abs(point.y - pressSceneY) >= holdMoveThreshold))
                holdTimer.stop()
            // Press-and-drag on a tray icon outside edit mode: a short click
            // keeps its action, a horizontal move past the threshold reorders.
            // While editing, an item that takes clicks starts its drag the
            // same way, and a downward pull counts too.
            const editDrag = control.editing && control.clickableWhileEditing
            if (!dragging && !holdConsumed && control.draggable
                    && (!control.editing || editDrag)
                    && (mouse.buttons & Qt.LeftButton)
                    && (Math.abs(point.x - pressSceneX) >= control.dragStartDistance
                        || (editDrag
                            && Math.abs(point.y - pressSceneY) >= control.dragStartDistance))) {
                holdTimer.stop()
                dragging = control.statusLayout.beginDrag(control.reorderItem || control,
                                                          control.orderKey, pressSceneX)
                if (dragging) {
                    holdConsumed = true
                    dragThresholdCrossed = true
                    control.reorderStarted()
                }
            }
            if (!dragging)
                return
            const item = control.reorderItem || control
            if (control.statusLayout.trackPull(item, control.orderKey, point.x, point.y,
                                               pressSceneY))
                return
            const threshold = control.statusLayout ? control.statusLayout.dragThreshold : 8
            if (!dragThresholdCrossed && Math.abs(point.x - pressSceneX) >= threshold)
                dragThresholdCrossed = true
            if (dragThresholdCrossed)
                control.statusLayout.updateDrag(item, control.orderKey, point.x)
        }

        onReleased: {
            holdTimer.stop()
            if (dragging) {
                const item = control.reorderItem || control
                // Dragging an item down out of the bar removes it while editing.
                const pulledOut = control.editing && control.statusLayout.pulledOut
                if (pulledOut) {
                    control.statusLayout.finishPull(true)
                    control.statusLayout.endDrag(item, control.orderKey, false)
                    control.statusLayout.hideItem(control.orderKey)
                } else {
                    control.statusLayout.endDrag(item, control.orderKey, true)
                }
                dragging = false
                holdConsumed = true
            }
            dragThresholdCrossed = false
        }

        onCanceled: {
            holdTimer.stop()
            if (dragging && control.statusLayout) {
                const item = control.reorderItem || control
                control.statusLayout.endDrag(item, control.orderKey, false)
            }
            dragging = false
            holdConsumed = true
            dragThresholdCrossed = false
        }

        onClicked: mouse => {
            if (holdConsumed)
                return
            if (control.editing && (!control.clickableWhileEditing
                                    || mouse.button !== Qt.LeftButton))
                return
            const point = control.mapToItem(null, control.width / 2, control.height / 2)
            if (mouse.button === Qt.RightButton && control.rightClickOpensBarMenu
                    && control.statusLayout && control.statusLayout.menuBarEditable) {
                control.statusLayout.contextMenuRequested(point.x)
                return
            }
            control.clicked(point.x)
            control.buttonClicked(mouse.button, point.x)
        }

        onWheel: event => {
            if (control.editing)
                event.accepted = true
            else
                control.wheel(event)
        }
    }
}
