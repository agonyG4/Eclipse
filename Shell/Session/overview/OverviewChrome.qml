import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Astrea.Effects
import Astrea.Shared as Shared
import "../Dock/qml/components"

// Mission Control chrome, on the top layer above the live windows: desktop
// names, card highlight, the "+" of a new desktop, and the frame and title of
// the highlighted window. Typhon owns all input while the overview is shown,
// so this surface takes none.
Window {
    id: root
    objectName: "overviewChrome"

    readonly property var controller: OverviewController
    property bool entered: false
    readonly property real cardRadius: 7

    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus

    Shared.ShellMaterialTheme {
        id: material
        typographySurface: "dock"
    }

    readonly property color accent: material.tokens.value("accent", "#0a84ff")

    FontMetrics {
        id: titleMetrics
        font: material.typography.font("label")
    }

    property real presence: entered && !controller.closing ? 1 : 0
    Behavior on presence {
        NumberAnimation {
            duration: Math.max(1, root.controller.durationMs)
            easing.type: Easing.OutCubic
        }
    }
    property real barPresence: controller.barExpanded ? 1 : 0
    Behavior on barPresence {
        NumberAnimation {
            duration: Math.max(1, root.controller.barDurationMs)
            easing.type: Easing.OutCubic
        }
    }

    Component.onCompleted: Qt.callLater(function() { root.entered = true })

    Item {
        anchors.fill: parent
        opacity: root.presence

        // Spaces bar: names alone while collapsed, names under the
        // thumbnails once the pointer reaches the bar.
        // Counted models keep the delegates while Typhon republishes the
        // geometry every frame of a card slide.
        Repeater {
            model: root.controller.application ? 0 : root.controller.spaces.length

            delegate: Item {
                id: space
                required property int index
                readonly property var modelData: root.controller.spaces[index] || ({})
                readonly property real barTop: modelData.y - 14
                readonly property real collapsedY: barTop + 22 - label.height / 2
                readonly property real expandedY: modelData.y + modelData.height + 8

                x: modelData.x
                y: 0
                width: modelData.width
                height: root.height

                Rectangle {
                    objectName: "overviewSpaceHighlight-" + space.modelData.workspace
                    x: -3
                    y: space.modelData.y - 3
                    width: space.width + 6
                    height: space.modelData.height + 6
                    radius: root.cardRadius + 3
                    color: "transparent"
                    border.width: 3
                    border.color: "white"
                    opacity: root.barPresence * (space.modelData.highlighted ? 1 : 0)
                    Behavior on opacity { NumberAnimation { duration: 120 } }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: space.modelData.y + (space.modelData.height - height) / 2
                    visible: space.modelData.isNew
                    opacity: root.barPresence
                    text: "+"
                    color: "white"
                    font.family: material.fontFamily
                    font.pixelSize: Math.min(36, space.modelData.height * 0.42)
                    font.weight: Font.Light
                }

                Rectangle {
                    id: pill
                    anchors.horizontalCenter: label.horizontalCenter
                    anchors.verticalCenter: label.verticalCenter
                    width: label.implicitWidth + 20
                    height: label.implicitHeight + 8
                    radius: height / 2
                    color: Qt.rgba(1, 1, 1, space.modelData.highlighted ? 0.26 : 0.14)
                    opacity: (1 - root.barPresence)
                             * (space.modelData.highlighted || space.modelData.active ? 1 : 0)
                    Behavior on color { ColorAnimation { duration: 120 } }
                }

                Text {
                    id: label
                    objectName: "overviewSpaceLabel-" + space.modelData.workspace
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: space.collapsedY + (space.expandedY - space.collapsedY) * root.barPresence
                    width: Math.min(implicitWidth, space.width + 24)
                    horizontalAlignment: Text.AlignHCenter
                    text: space.modelData.isNew ? (root.barPresence < 0.5 ? "+" : "") : space.modelData.name
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: "white"
                    font: material.typography.font("label")
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.25)
                    renderType: Text.NativeRendering
                }
            }
        }

        // The highlighted window: a frame in the accent colour and its title
        // in the Dock's tooltip bubble underneath, as macOS shows on hover.
        Repeater {
            model: root.controller.windows.length

            delegate: Item {
                id: entry
                required property int index
                readonly property var modelData: root.controller.windows[index] || ({})
                readonly property bool shown: !!modelData.highlighted && !root.controller.closing
                readonly property string title: modelData.title || ""

                x: modelData.x || 0
                y: modelData.y || 0
                width: modelData.width || 0
                height: modelData.height || 0
                Behavior on x { NumberAnimation { duration: root.controller.barDurationMs; easing.type: Easing.OutCubic } }
                Behavior on y { NumberAnimation { duration: root.controller.barDurationMs; easing.type: Easing.OutCubic } }
                Behavior on width { NumberAnimation { duration: root.controller.barDurationMs; easing.type: Easing.OutCubic } }
                Behavior on height { NumberAnimation { duration: root.controller.barDurationMs; easing.type: Easing.OutCubic } }

                opacity: shown ? 1 : 0
                visible: opacity > 0.001
                Behavior on opacity { NumberAnimation { duration: 110 } }

                Rectangle {
                    objectName: "overviewWindowFrame-" + entry.modelData.identifier
                    anchors.fill: parent
                    anchors.margins: -4
                    radius: 12
                    color: "transparent"
                    border.width: 4
                    border.color: root.accent
                }

                // Same card geometry as the Dock tooltip, pointing up at the
                // window and kept on the output.
                readonly property int textPadding: 16
                readonly property int cardWidth: Math.max(72, Math.min(420,
                    Math.ceil(titleMetrics.advanceWidth(title)) + 2 * textPadding))
                readonly property int cardHeight: Math.max(DockSurfaceGeometry.tooltipBodyHeight,
                    Math.ceil(Math.max(titleMetrics.height, titleMetrics.font.pixelSize
                        * material.typography.role("label").lineHeight)) + 12)
                readonly property real cardX: Math.max(8 - x, Math.min(
                    (width - cardWidth) / 2, root.width - 8 - x - cardWidth))
                readonly property real cardY: height + 10 + DockSurfaceGeometry.tooltipPointerDepth

                BackdropEffectRegions {
                    anchors.fill: parent
                    enabled: material.isFrosted && entry.shown

                    BackdropRegion {
                        item: titleBubble
                        enabled: titleBubble.visible
                        localRectangles: titleBubble.backdropRectangles
                        radius: 0
                    }
                }

                DockTooltipBubble {
                    id: titleBubble
                    objectName: "overviewWindowTitle-" + entry.modelData.identifier
                    x: entry.cardX - renderPadding
                    y: entry.cardY - DockSurfaceGeometry.tooltipPointerDepth - renderPadding
                    cardWidth: entry.cardWidth
                    bodyHeight: entry.cardHeight
                    pointerEdge: "top"
                    pointerCenter: Math.max(bodyRadius, Math.min(cardWidth - bodyRadius,
                        entry.width / 2 - entry.cardX))
                    fillColor: material.tooltipSurface
                    borderColor: material.tooltipBorder
                    shadowColor: material.tooltipShadow
                    visible: entry.title.length > 0
                }

                Text {
                    objectName: "overviewWindowTitleText-" + entry.modelData.identifier
                    x: entry.cardX + entry.textPadding
                    y: entry.cardY
                    width: entry.cardWidth - 2 * entry.textPadding
                    height: entry.cardHeight
                    visible: titleBubble.visible
                    text: entry.title
                    textFormat: Text.PlainText
                    color: material.textActive
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    maximumLineCount: 1
                    font: titleMetrics.font
                    renderType: Text.NativeRendering
                }
            }
        }
    }
}
