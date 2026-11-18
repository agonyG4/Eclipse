import QtQuick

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
    readonly property bool editing: !!statusLayout && statusLayout.editing
    readonly property bool removable: !!statusLayout && statusLayout.isRemovable(orderKey)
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
        running: control.editing && control.reorderable
        property real amplitude: 1.0
        NumberAnimation {
            target: control.reorderItem || control
            property: "rotation"
            to: jiggle.amplitude
            duration: 95 + (control.orderKey.length % 5) * 7
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: control.reorderItem || control
            property: "rotation"
            to: -jiggle.amplitude
            duration: 105 + (control.orderKey.length % 3) * 9
            easing.type: Easing.InOutSine
        }
        onRunningChanged: {
            if (!running) {
                const item = control.reorderItem || control
                item.rotation = 0
            }
        }
    }

    Rectangle {
        id: removeBadge
        objectName: "editRemoveBadge"
        z: 5
        x: 1
        y: 2
        width: 12
        height: 12
        radius: 6
        visible: control.editing && control.reorderable && control.removable
        color: removeMouse.pressed ? "#b3261e" : "#e5453b"
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.6)

        // Soft ring so the badge reads against any icon beneath it.
        Rectangle {
            z: -1
            anchors.centerIn: parent
            width: parent.width + 2
            height: parent.height + 2
            radius: width / 2
            color: Qt.rgba(0, 0, 0, 0.28)
        }

        Rectangle {
            anchors.centerIn: parent
            width: 6
            height: 1.5
            radius: 1
            color: "white"
        }

        MouseArea {
            id: removeMouse
            objectName: "editRemoveBadgeMouse"
            anchors.fill: parent
            anchors.margins: -3
            enabled: parent.visible
            cursorShape: Qt.PointingHandCursor
            onClicked: control.statusLayout.hideItem(control.orderKey)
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
                if (mouseArea.pressed && control.reorderable && control.statusLayout) {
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
            if (mouse.button === Qt.LeftButton && control.reorderable && control.statusLayout) {
                const point = control.mapToItem(null, mouse.x, mouse.y)
                pressSceneX = point.x
                pressSceneY = point.y
                lastSceneY = point.y
                // Super-drag (and any drag while editing) reorders at once,
                // like Command-drag on macOS.
                if (control.editing || (mouse.modifiers & Qt.MetaModifier)) {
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
            if (!dragging)
                return
            const threshold = control.statusLayout ? control.statusLayout.dragThreshold : 8
            if (!dragThresholdCrossed && Math.abs(point.x - pressSceneX) >= threshold)
                dragThresholdCrossed = true
            if (dragThresholdCrossed) {
                const item = control.reorderItem || control
                control.statusLayout.updateDrag(item, control.orderKey, point.x)
            }
        }

        onReleased: {
            holdTimer.stop()
            if (dragging) {
                const item = control.reorderItem || control
                // Dragging an item down out of the bar removes it while editing.
                const pulledOut = control.editing && control.removable
                    && lastSceneY - pressSceneY > 36
                control.statusLayout.endDrag(item, control.orderKey, !pulledOut)
                if (pulledOut)
                    control.statusLayout.hideItem(control.orderKey)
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
            if (holdConsumed || control.editing)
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
