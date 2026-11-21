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

    Shared.AppTheme {
        id: buttonTheme
        typographySurface: "topbar"
    }

    Shared.ShellCard {
        anchors.fill: parent
        visible: window.showHistory
        material: theme
        color: theme.tooltipSurface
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

                Shared.TitleText {
                    Layout.fillWidth: true
                    text: qsTr("Notifications")
                    typography: theme.typography
                    color: theme.textMain
                    elide: Text.ElideRight
                }
                Shared.AppButton {
                    theme: buttonTheme
                    activeFocusOnTab: enabled
                    text: qsTr("Clear")
                    enabled: window.cards.length > 0
                    onClicked: window.notifications.clearHistory()
                }
                Shared.AppButton {
                    theme: buttonTheme
                    activeFocusOnTab: enabled
                    text: "×"
                    Accessible.name: qsTr("Close notifications")
                    onClicked: window.notifications.historyOpen = false
                }
            }

            Shared.BodyText {
                width: content.width
                topPadding: 12
                bottomPadding: 12
                visible: window.showHistory && window.cards.length === 0
                text: qsTr("No notifications")
                horizontalAlignment: Text.AlignHCenter
                typography: theme.typography
                color: theme.textSecondary
            }

            Repeater {
                model: window.cards

                delegate: Shared.ShellCard {
                    id: card
                    required property var modelData

                    width: content.width
                    height: details.implicitHeight + 24
                    material: theme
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

                            Shared.AstreaIcon {
                                Layout.preferredWidth: iconSize
                                Layout.preferredHeight: iconSize
                                iconSize: 20
                                iconRadius: 0
                                showFallbackText: false
                                source: /^[a-zA-Z0-9_.-]+$/.test(card.modelData.appIcon)
                                    ? card.modelData.appIcon : ""
                                visible: ready
                            }
                            Shared.CaptionText {
                                Layout.fillWidth: true
                                text: card.modelData.appName || qsTr("Notification")
                                textFormat: Text.PlainText
                                typography: theme.typography
                                elide: Text.ElideRight
                                color: theme.textSecondary
                            }
                            Shared.AppButton {
                                theme: buttonTheme
                                activeFocusOnTab: enabled
                                visible: card.modelData.active
                                text: "×"
                                Accessible.name: qsTr("Dismiss notification")
                                onClicked: window.notifications.dismiss(card.modelData.notificationId)
                            }
                        }

                        Shared.LabelText {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: card.modelData.summary
                            textFormat: Text.PlainText
                            typography: theme.typography
                            color: theme.textMain
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Shared.BodyText {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: card.modelData.body
                            textFormat: Text.PlainText
                            typography: theme.typography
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

                                delegate: Shared.AppButton {
                                    required property var modelData

                                    objectName: "notificationAction"
                                    theme: buttonTheme
                                    activeFocusOnTab: enabled
                                    textFormat: Text.PlainText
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
