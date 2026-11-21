import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Astrea.Shared as Shared

Window {
    id: window

    required property var notifications
    required property bool showHistory
    required property int availableWidth
    required property int availableHeight
    property bool surfaceReady: false

    readonly property var cards: showHistory ? notifications.history : notifications.banners

    objectName: showHistory ? "notificationHistory" : "notificationBanners"
    flags: Qt.FramelessWindowHint
    color: "transparent"
    width: Math.max(1, Math.min(380, availableWidth - 24))
    height: Math.max(1, Math.min(availableHeight - 72,
        showHistory ? Math.min(620, content.implicitHeight + 24) : content.implicitHeight))
    visible: surfaceReady && (showHistory ? notifications.historyOpen
                                          : !notifications.historyOpen && cards.length > 0)

    Shared.ShellMaterialTheme {
        id: theme
        typographySurface: "topbar"
    }

    component NotificationButton: Controls.Button {
        id: button

        font: theme.typography.font("caption")
        horizontalPadding: 8
        verticalPadding: 4
        contentItem: Text {
            text: button.text
            textFormat: Text.PlainText
            font: button.font
            color: theme.textActive
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: theme.radiusSmall
            color: button.down ? theme.pressed : button.hovered || button.activeFocus
                ? theme.hover : theme.surfaceElevated
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: window.showHistory
        radius: theme.radiusLarge
        color: theme.tooltipSurface
        border.color: theme.border
    }

    Flickable {
        id: scroller

        anchors.fill: parent
        anchors.margins: window.showHistory ? 12 : 0
        contentHeight: content.implicitHeight
        clip: true
        focus: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        interactive: contentHeight > height

        Controls.ScrollBar.vertical: Controls.ScrollBar {}
        Keys.onEscapePressed: window.notifications.historyOpen = false

        Column {
            id: content
            width: scroller.width
            spacing: 8

            RowLayout {
                width: content.width
                visible: window.showHistory

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Notifications")
                    font: theme.typography.font("title")
                    color: theme.textMain
                    elide: Text.ElideRight
                }
                NotificationButton {
                    text: qsTr("Clear")
                    enabled: window.cards.length > 0
                    onClicked: window.notifications.clearHistory()
                }
                NotificationButton {
                    text: "×"
                    Accessible.name: qsTr("Close notifications")
                    onClicked: window.notifications.historyOpen = false
                }
            }

            Text {
                width: content.width
                topPadding: 12
                bottomPadding: 12
                visible: window.showHistory && window.cards.length === 0
                text: qsTr("No notifications")
                horizontalAlignment: Text.AlignHCenter
                font: theme.typography.font("body")
                color: theme.textSecondary
            }

            Repeater {
                model: window.cards

                delegate: Rectangle {
                    id: card
                    required property var modelData

                    width: content.width
                    height: details.implicitHeight + 24
                    radius: theme.radiusLarge
                    color: window.showHistory ? theme.surfaceElevated : theme.tooltipSurface
                    border.color: modelData.critical ? theme.iconWarning : theme.border

                    ColumnLayout {
                        id: details
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true

                            Image {
                                Layout.preferredWidth: 20
                                Layout.preferredHeight: 20
                                source: /^[a-zA-Z0-9_.-]+$/.test(card.modelData.appIcon)
                                    ? "image://astrea-icons/theme/"
                                        + encodeURIComponent(card.modelData.appIcon) + "?size=20"
                                    : ""
                                visible: status === Image.Ready
                            }
                            Text {
                                Layout.fillWidth: true
                                text: card.modelData.appName || qsTr("Notification")
                                textFormat: Text.PlainText
                                font: theme.typography.font("caption")
                                elide: Text.ElideRight
                                color: theme.textSecondary
                            }
                            NotificationButton {
                                visible: card.modelData.active
                                text: "×"
                                Accessible.name: qsTr("Dismiss notification")
                                onClicked: window.notifications.dismiss(card.modelData.notificationId)
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: card.modelData.summary
                            textFormat: Text.PlainText
                            font: theme.typography.font("label")
                            color: theme.textMain
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: card.modelData.body
                            textFormat: Text.PlainText
                            font: theme.typography.font("body")
                            color: theme.textSecondary
                            wrapMode: Text.Wrap
                            maximumLineCount: window.showHistory ? 10 : 3
                            elide: Text.ElideRight
                        }

                        Flow {
                            Layout.fillWidth: true
                            visible: card.modelData.active && card.modelData.actions.length > 0
                            spacing: 6

                            Repeater {
                                model: card.modelData.actions || []

                                delegate: NotificationButton {
                                    required property var modelData

                                    width: Math.min(implicitWidth, details.width)
                                    text: modelData.label || qsTr("Open")
                                    onClicked: window.notifications.invokeAction(
                                        card.modelData.notificationId, modelData.key)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
