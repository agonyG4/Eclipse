import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Astrea.Shared as Shared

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
        Repeater {
            model: root.controller.application ? [] : root.controller.spaces

            delegate: Item {
                id: space
                required property var modelData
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
        // underneath, as macOS shows on hover.
        Repeater {
            model: root.controller.windows

            delegate: Item {
                id: entry
                required property var modelData
                readonly property bool shown: modelData.highlighted && !root.controller.closing

                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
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

                Rectangle {
                    id: titlePill
                    objectName: "overviewWindowTitle-" + entry.modelData.identifier
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height + 12
                    width: Math.min(titleRow.implicitWidth + 20, Math.max(entry.width, 220))
                    height: titleRow.implicitHeight + 10
                    radius: height / 2
                    color: Qt.rgba(0.08, 0.08, 0.1, 0.78)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.12)

                    Row {
                        id: titleRow
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, titlePill.width - 20)
                        spacing: 7

                        Shared.AstreaAppIcon {
                            width: 18
                            height: 18
                            anchors.verticalCenter: parent.verticalCenter
                            iconName: entry.modelData.iconName || ""
                            iconPath: entry.modelData.iconPath || ""
                            appName: entry.modelData.appName || ""
                            iconSize: 18
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, titlePill.width - 45)
                            text: entry.modelData.title || ""
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            color: "white"
                            font: material.typography.font("label")
                            renderType: Text.NativeRendering
                        }
                    }
                }
            }
        }
    }
}
