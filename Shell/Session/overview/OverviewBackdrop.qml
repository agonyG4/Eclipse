import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Astrea.Shared as Shared

// Mission Control backdrop, on the bottom layer: under the live windows
// Typhon lays out, above the wallpaper. It darkens and blurs the desktop and
// paints the wallpaper of each desktop card in the Spaces bar; Typhon draws
// the card's live windows on top of it.
Window {
    id: root
    objectName: "overviewBackdrop"

    readonly property var controller: OverviewController
    property bool entered: false
    readonly property real cardRadius: 7

    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus

    // Animation style from the workspace.overview effect. With "motion" the
    // chrome samples Typhon's own springs every frame, so the backdrop and
    // the Spaces bar move with the windows; "fade" fades it over Typhon's
    // duration; "none" shows it at once.
    readonly property bool motion: controller.style === "motion"
    readonly property real frameLeadMs: 1000 / Math.max(30, Screen.refreshRate || 60)
    property real openProgress: 0
    property real barProgress: 0
    property bool sampling: true

    function sampleTracks() {
        const open = root.controller.sampleOpen(root.frameLeadMs)
        const bar = root.controller.sampleBar(root.frameLeadMs)
        root.openProgress = open[0]
        root.barProgress = bar[0]
        if (open[1] && bar[1])
            root.sampling = false
    }

    FrameAnimation {
        running: root.motion && root.sampling
        onTriggered: root.sampleTracks()
    }

    Connections {
        target: root.controller
        function onStateChanged() {
            root.sampling = true
            if (root.motion)
                root.sampleTracks()
        }
    }

    property real fadePresence: entered && !controller.closing ? 1 : 0
    Behavior on fadePresence {
        NumberAnimation {
            duration: Math.max(1, root.controller.durationMs)
            easing.type: Easing.OutCubic
        }
    }
    property real fadeBarPresence: controller.barExpanded && !controller.application ? 1 : 0
    Behavior on fadeBarPresence {
        NumberAnimation {
            duration: Math.max(1, root.controller.barDurationMs)
            easing.type: Easing.OutCubic
        }
    }
    // 0 → 1 as Typhon opens the overview, back to 0 as it closes.
    readonly property real presence: motion ? openProgress
        : controller.style === "none" ? (controller.closing ? 0 : 1) : fadePresence
    readonly property real barPresence: controller.application ? 0
        : motion ? barProgress
        : controller.style === "none" ? (controller.barExpanded ? 1 : 0) : fadeBarPresence
    // How far the Spaces bar sits above its place (Typhon's bar_slide_offset).
    function barSlideOffset(cardY, cardHeight) {
        return root.motion ? -(1 - root.presence) * (cardY + cardHeight + 40) : 0
    }

    Component.onCompleted: {
        Qt.callLater(function() { root.entered = true })
        if (root.motion)
            root.sampleTracks()
    }

    Item {
        id: desktop
        anchors.fill: parent
        // With motion the blur and dim grow with the spring; the copy of
        // the wallpaper only needs to cover the first frames.
        opacity: root.motion ? Math.min(1, root.presence * 4) : root.presence

        Image {
            id: wallpaper
            anchors.fill: parent
            source: root.controller.wallpaperSource
            fillMode: Image.PreserveAspectCrop
            sourceSize: Qt.size(Math.max(1, root.width / 2), Math.max(1, root.height / 2))
            asynchronous: true
            visible: false
        }

        MultiEffect {
            objectName: "overviewBackdropBlur"
            anchors.fill: parent
            source: wallpaper
            blurEnabled: true
            blur: root.motion ? root.presence : 1.0
            blurMax: 48
            saturation: -0.1 * (root.motion ? root.presence : 1)
            brightness: -0.08 * (root.motion ? root.presence : 1)
            autoPaddingEnabled: false
        }

        Rectangle {
            anchors.fill: parent
            opacity: root.motion ? root.presence : 1
            color: Qt.rgba(0, 0, 0, root.controller.application ? 0.38 : 0.24)
        }
    }

    // Cards of the expanded Spaces bar.
    Item {
        anchors.fill: parent

        Repeater {
            // A counted model keeps the cards while Typhon republishes their
            // geometry every frame of a slide.
            model: root.controller.application ? 0 : root.controller.spaces.length

            delegate: Item {
                id: card
                required property int index
                readonly property var modelData: root.controller.spaces[index] || ({})
                // The dragged card passes over the others.
                z: modelData.lifted ? 2 : modelData.highlighted ? 1 : 0
                objectName: "overviewSpaceCard-" + modelData.workspace
                x: modelData.x
                y: (modelData.y || 0)
                   + root.barSlideOffset(modelData.y || 0, modelData.height || 0)
                width: modelData.width
                height: modelData.height
                opacity: root.motion ? root.barPresence : root.presence * root.barPresence
                visible: opacity > 0.001

                RectangularShadow {
                    anchors.fill: parent
                    radius: root.cardRadius
                    blur: 18
                    offset.y: 4
                    color: Qt.rgba(0, 0, 0, 0.35)
                    visible: !card.modelData.isNew
                }

                Item {
                    id: cardMask
                    anchors.fill: parent
                    visible: false
                    layer.enabled: true
                    layer.smooth: true

                    Rectangle {
                        anchors.fill: parent
                        radius: root.cardRadius
                        color: "black"
                    }
                }

                Image {
                    anchors.fill: parent
                    visible: !card.modelData.isNew
                    source: root.controller.wallpaperSource
                    fillMode: Image.PreserveAspectCrop
                    sourceSize: Qt.size(Math.max(1, card.width * 2), Math.max(1, card.height * 2))
                    asynchronous: true
                    smooth: true
                    mipmap: true
                    layer.enabled: true
                    layer.smooth: true
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: cardMask
                        maskThresholdMin: 0.4
                        maskSpreadAtMin: 0.6
                    }
                }

                // The shown desktop's windows live in the main area, so its
                // card draws them as captures at their place on the desktop.
                Item {
                    id: cardWindows
                    objectName: "overviewSpaceWindows-" + card.modelData.workspace
                    anchors.fill: parent
                    visible: card.modelData.active === true && !card.modelData.isNew
                    clip: true
                    readonly property real windowScale: card.width / Math.max(1, root.controller.output.width)

                    Repeater {
                        model: cardWindows.visible ? root.controller.cardWindows.length : 0
                        delegate: Image {
                            required property int index
                            readonly property var entry: root.controller.cardWindows[index] || ({})
                            readonly property real cardScale: cardWindows.windowScale
                            objectName: "overviewSpaceWindow-" + entry.identifier
                            x: (entry.x || 0) * cardScale
                            y: (entry.y || 0) * cardScale
                            width: (entry.width || 0) * cardScale
                            height: (entry.height || 0) * cardScale
                            source: entry.image || ""
                            visible: source !== ""
                            fillMode: Image.Stretch
                            asynchronous: true
                            smooth: true
                            mipmap: true
                        }
                    }
                }

                // macOS offers a new desktop as a translucent "+" tile.
                Rectangle {
                    anchors.fill: parent
                    visible: card.modelData.isNew
                    radius: root.cardRadius
                    color: Qt.rgba(1, 1, 1, card.modelData.highlighted ? 0.28 : 0.14)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.22)
                }
            }
        }
    }
}
