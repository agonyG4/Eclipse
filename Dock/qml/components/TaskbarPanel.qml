pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared

// Full-width bottom taskbar (Dock style "taskbar"): a Start button and the
// app buttons centred, the clock on the right. It shares DockController's
// app model, launching, pinning and context menus with the Dock.
Item {
    id: root

    Shared.ShellMaterialTheme {
        id: shellMaterial
        typographySurface: "dock"
    }

    property var contextMenuController: null
    property var dockSurfaceGeometry: null
    property var inputRegionBridge: null
    property string outputKey: ""
    property int outputWidth: 1
    property int outputHeight: 1
    property int outputOriginX: 0
    property int outputOriginY: 0

    readonly property int barHeight: DockController.taskbarHeight
    readonly property int buttonSize: 40
    readonly property int iconSize: 24
    readonly property int buttonSpacing: 4
    readonly property int surfaceWidth: Math.max(1, outputWidth)
    readonly property int surfaceHeight: barHeight
    // A hidden taskbar slides below the screen edge.
    readonly property real revealOffset: DockController.revealed ? 0 : barHeight
    readonly property bool lightMaterial: shellMaterial.isLight
    readonly property color plateHover: lightMaterial ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.07)
    readonly property color plateActive: lightMaterial ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.10)
    readonly property color plateBorder: lightMaterial ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color accent: shellMaterial.iconAccent

    width: surfaceWidth
    height: surfaceHeight

    function animationDuration(base) {
        if (!DockController.animationsEnabled)
            return 0
        return Math.round(base / Math.max(0.25, DockController.animationSpeed))
    }

    // Output-local rect of an item, for context menus.
    function outputRect(item) {
        const topLeft = item.mapToItem(root, 0, 0)
        return Qt.rect(Math.round(topLeft.x),
                       Math.round(root.outputHeight - root.height + topLeft.y),
                       Math.round(item.width), Math.round(item.height))
    }

    function publishMinimizeAnchors() {
        if (root.outputKey === "")
            return
        for (var i = 0; i < appRepeater.count; ++i) {
            const item = appRepeater.itemAt(i)
            if (!item)
                continue
            const local = root.outputRect(item.iconItem)
            DockController.setMinimizeAnchor(item.taskKey,
                Qt.rect(local.x + root.outputOriginX, local.y + root.outputOriginY,
                        local.width, local.height))
        }
    }

    function scheduleRefresh() {
        Qt.callLater(root.updateInputRegion)
        Qt.callLater(root.publishMinimizeAnchors)
    }

    function updateInputRegion() {
        if (!inputRegionBridge)
            return
        if (!DockController.revealed) {
            // A thin strip on the edge brings an auto-hidden taskbar back.
            inputRegionBridge.update(DockController.physicalEdgeReveal
                                     ? Qt.rect(0, root.height - 4, root.width, 4) : Qt.rect(),
                                     [], 0)
            return
        }
        inputRegionBridge.update(Qt.rect(0, 0, root.width, root.height), [], 0)
    }

    onWidthChanged: scheduleRefresh()
    onHeightChanged: scheduleRefresh()
    onOutputKeyChanged: scheduleRefresh()
    Component.onCompleted: scheduleRefresh()

    Connections {
        target: root.inputRegionBridge
        function onWindowReady() { root.scheduleRefresh() }
    }

    Connections {
        target: DockController
        function onConfigChanged() { root.scheduleRefresh() }
        function onModelChanged() { root.scheduleRefresh() }
        function onRevealedChanged() { root.scheduleRefresh() }
        function onSurfacePlacementChanged() { root.scheduleRefresh() }
    }

    HoverHandler {
        id: barHover
        onHoveredChanged: DockController.setPointerInside(hovered)
    }

    Rectangle {
        id: bar
        objectName: "taskbarChrome"
        width: root.width
        height: root.barHeight
        y: root.revealOffset
        color: shellMaterial.background
        Behavior on y {
            NumberAnimation { duration: root.animationDuration(200); easing.type: Easing.OutCubic }
        }

        // Hairline along the top edge.
        Rectangle {
            width: parent.width
            height: 1
            color: shellMaterial.border
        }

        Row {
            id: centerRow
            anchors.centerIn: parent
            spacing: root.buttonSpacing
            onXChanged: root.scheduleRefresh()
            onWidthChanged: root.scheduleRefresh()

            // Start: opens the app launcher.
            TaskbarButton {
                id: startButton
                objectName: "taskbarStartButton"
                onClicked: DockController.requestLauncher()

                Grid {
                    anchors.centerIn: parent
                    columns: 3
                    spacing: 3
                    Repeater {
                        model: 9
                        Rectangle {
                            width: 5
                            height: 5
                            radius: 2.5
                            color: root.accent
                        }
                    }
                }
            }

            Repeater {
                id: appRepeater
                model: DockController.appModel
                onCountChanged: root.scheduleRefresh()
                onItemRemoved: function(index, item) {
                    if (item && item.taskKey)
                        DockController.clearMinimizeAnchor(item.taskKey)
                    root.scheduleRefresh()
                }

                delegate: TaskbarButton {
                    id: appButton
                    required property int index
                    required property string taskKey
                    required property string desktopFileName
                    required property string displayName
                    required property string iconName
                    required property string iconPath
                    required property string iconUrl
                    required property bool running
                    required property bool active
                    required property bool launching
                    readonly property alias iconItem: appIcon
                    objectName: "taskbarApp-" + taskKey
                    selected: active
                    onClicked: DockController.activateOrLaunchTask(taskKey)
                    onMiddleClicked: if (desktopFileName !== "")
                        DockController.launchNewWindow(desktopFileName)
                    onContextRequested: {
                        if (!root.contextMenuController)
                            return
                        const rect = root.outputRect(appButton)
                        root.contextMenuController.presentDock(taskKey, rect.x, rect.y,
                            rect.width, rect.height, root.outputKey)
                    }

                    Shared.AstreaAppIcon {
                        id: appIcon
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: -1
                        width: root.iconSize
                        height: root.iconSize
                        iconName: appButton.iconName
                        iconPath: appButton.iconPath
                        iconUrl: appButton.iconUrl
                        appName: appButton.displayName
                        retainWhileLoading: true
                        iconSize: root.iconSize
                        maximumPresentationScale: 1
                        iconRadius: 4
                        fallbackRadius: 4
                        scale: appButton.pressed ? 0.86 : 1
                        opacity: appButton.launching ? 0.6 : 1
                        Behavior on scale {
                            NumberAnimation { duration: root.animationDuration(120); easing.type: Easing.OutCubic }
                        }
                    }

                    // Running pill: short and grey, long and accent-coloured
                    // for the focused app.
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 1
                        height: 3
                        radius: 1.5
                        width: appButton.active ? 16 : 6
                        visible: appButton.running || appButton.launching
                        color: appButton.active ? root.accent : shellMaterial.textSecondary
                        Behavior on width {
                            NumberAnimation { duration: root.animationDuration(180); easing.type: Easing.OutCubic }
                        }
                    }
                }
            }
        }

        // Clock and date on the right.
        TaskbarButton {
            id: clockButton
            objectName: "taskbarClock"
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: clockColumn.implicitWidth + 20

            property date now: new Date()
            Timer {
                interval: 1000
                running: true
                repeat: true
                triggeredOnStart: true
                onTriggered: clockButton.now = new Date()
            }

            Column {
                id: clockColumn
                anchors.centerIn: parent
                spacing: 0
                Text {
                    anchors.right: parent.right
                    text: Qt.formatTime(clockButton.now, Qt.locale().timeFormat(Locale.ShortFormat))
                    color: shellMaterial.textMain
                    font.family: shellMaterial.fontFamily
                    font.pixelSize: 12
                }
                Text {
                    anchors.right: parent.right
                    text: Qt.formatDate(clockButton.now, Qt.locale().dateFormat(Locale.ShortFormat))
                    color: shellMaterial.textMain
                    font.family: shellMaterial.fontFamily
                    font.pixelSize: 12
                }
            }
        }
    }

    component TaskbarButton: Item {
        id: button
        property bool selected: false
        readonly property bool hovered: hover.hovered
        readonly property bool pressed: tap.pressed
        signal clicked()
        signal middleClicked()
        signal contextRequested()

        width: root.buttonSize
        height: root.buttonSize

        Rectangle {
            anchors.fill: parent
            radius: 4
            color: button.pressed || button.selected ? root.plateActive
                 : button.hovered ? root.plateHover : "transparent"
            border.width: button.selected || button.hovered ? 1 : 0
            border.color: root.plateBorder
            Behavior on color {
                ColorAnimation { duration: root.animationDuration(100) }
            }
        }

        HoverHandler { id: hover }
        TapHandler {
            id: tap
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: function(eventPoint, button_) {
                if (button_ === Qt.RightButton)
                    button.contextRequested()
                else if (button_ === Qt.MiddleButton)
                    button.middleClicked()
                else
                    button.clicked()
            }
        }
    }
}
