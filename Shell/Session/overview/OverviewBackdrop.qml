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

    // 0 → 1 as Typhon opens the overview, back to 0 as it closes.
    property real presence: entered && !controller.closing ? 1 : 0
    Behavior on presence {
        NumberAnimation {
            duration: Math.max(1, root.controller.durationMs)
            easing.type: Easing.OutCubic
        }
    }
    property real barPresence: controller.barExpanded && !controller.application ? 1 : 0
    Behavior on barPresence {
        NumberAnimation {
            duration: Math.max(1, root.controller.barDurationMs)
            easing.type: Easing.OutCubic
        }
    }

    Component.onCompleted: Qt.callLater(function() { root.entered = true })

    Item {
        id: desktop
        anchors.fill: parent
        opacity: root.presence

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
            blur: 1.0
            blurMax: 48
            saturation: -0.1
            brightness: -0.08
            autoPaddingEnabled: false
        }

        Rectangle {
            anchors.fill: parent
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
                z: modelData.highlighted ? 1 : 0
                objectName: "overviewSpaceCard-" + modelData.workspace
                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
                opacity: root.presence * root.barPresence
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
