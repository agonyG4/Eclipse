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

    property double now: Date.now()

    function relativeTime(stamp, current) {
        if (!stamp)
            return ""
        const minutes = Math.floor(Math.max(0, current - stamp) / 60000)
        if (minutes < 1)
            return qsTr("now")
        if (minutes < 60)
            return qsTr("%1 min ago").arg(minutes)
        const hours = Math.floor(minutes / 60)
        return hours < 24 ? qsTr("%1 h ago").arg(hours) : qsTr("%1 d ago").arg(Math.floor(hours / 24))
    }

    Timer {
        interval: 30000
        running: window.visible
        repeat: true
        onTriggered: window.now = Date.now()
    }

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
                    flat: true
                    controlHeight: 28
                    text: qsTr("Clear")
                    enabled: window.cards.length > 0
                    onClicked: window.notifications.clearHistory()
                }
                Shared.AppButton {
                    theme: buttonTheme
                    activeFocusOnTab: enabled
                    flat: true
                    controlHeight: 28
                    controlWidth: 28
                    text: "\u00d7"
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
                    readonly property bool critical: modelData.critical
                    readonly property bool hasIcon: iconView.ready

                    width: content.width
                    height: details.implicitHeight + 28
                    cardRadius: 18
                    material: theme
                    color: window.showHistory ? theme.surfaceElevated
                                              : Qt.rgba(theme.tooltipSurface.r, theme.tooltipSurface.g,
                                                        theme.tooltipSurface.b, Math.max(0.92, theme.tooltipSurface.a))
                    border.color: theme.border
                    opacity: modelData.active || window.showHistory ? 1 : 0.72

                    HoverHandler { id: cardHover }

                    // Urgent notifications get a quiet accent edge instead of a loud outline.
                    Rectangle {
                        visible: card.critical
                        x: 2
                        y: 16
                        width: 3
                        height: parent.height - 32
                        radius: 2
                        color: theme.iconWarning
                    }

                    ColumnLayout {
                        id: details
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 14
                        anchors.leftMargin: card.critical ? 17 : 14
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 32
                                Layout.alignment: Qt.AlignTop
                                radius: 8
                                color: card.hasIcon ? "transparent" : theme.hover
                                border.width: card.hasIcon ? 0 : 1
                                border.color: theme.border

                                Shared.AstreaIcon {
                                    id: iconView
                                    anchors.fill: parent
                                    iconSize: 32
                                    iconRadius: 7
                                    showFallbackText: false
                                    source: /^[a-zA-Z0-9_.-]+$/.test(card.modelData.appIcon)
                                        ? card.modelData.appIcon : ""
                                    visible: ready
                                }
                                Shared.LabelText {
                                    anchors.centerIn: parent
                                    visible: !card.hasIcon
                                    text: (card.modelData.appName || "?").charAt(0).toUpperCase()
                                    textFormat: Text.PlainText
                                    typography: theme.typography
                                    color: card.critical ? theme.iconWarning : theme.textSecondary
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignTop
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Shared.CaptionText {
                                        Layout.fillWidth: true
                                        text: (card.modelData.appName || qsTr("Notification")).toUpperCase()
                                        textFormat: Text.PlainText
                                        typography: theme.typography
                                        font.letterSpacing: 0.6
                                        elide: Text.ElideRight
                                        color: card.critical ? theme.iconWarning : theme.textSecondary
                                    }
                                    Shared.CaptionText {
                                        visible: !(card.modelData.active && cardHover.hovered)
                                        text: window.relativeTime(card.modelData.timestamp, window.now)
                                        typography: theme.typography
                                        color: theme.textDim
                                    }
                                    Shared.AppButton {
                                        id: dismissButton
                                        theme: buttonTheme
                                        visible: card.modelData.active && cardHover.hovered
                                        flat: true
                                        controlWidth: 22
                                        controlHeight: 22
                                        minWidth: 22
                                        horizontalPadding: 0
                                        text: "\u00d7"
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
                                    font.weight: Font.DemiBold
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
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            Layout.leftMargin: 42
                            visible: card.modelData.active && card.modelData.actions.length > 0
                            spacing: 6

                            Repeater {
                                model: card.modelData.actions || []

                                delegate: Shared.AppButton {
                                    required property var modelData
                                    required property int index

                                    objectName: "notificationAction"
                                    theme: buttonTheme
                                    activeFocusOnTab: enabled
                                    textFormat: Text.PlainText
                                    primary: index === 0
                                    controlHeight: 28
                                    horizontalPadding: 14
                                    width: Math.min(implicitWidth, details.width - 42)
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
