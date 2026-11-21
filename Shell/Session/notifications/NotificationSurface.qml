import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Astrea.Effects
import Astrea.Shared as Shared

// Notification banners and history. Visual language follows the Topbar popups
// (PopupCard): shell material background and hairline border, the large shell
// radius, 14-18 px insets, rgba control fills, NativeRendering text and the
// compositor blur whenever the frosted style is active.
Window {
    id: window

    required property var notifications
    required property bool showHistory
    required property int availableWidth
    required property int availableHeight
    property bool surfaceReady: false
    property double now: Date.now()

    readonly property var cards: showHistory ? notifications.history : notifications.banners
    readonly property int panelInset: 14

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

    // Typography role at a given weight (a grouped `font.weight` cannot follow `font:`).
    function role(name, weight) {
        const f = theme.typography.font(name)
        f.weight = weight
        return f
    }

    objectName: showHistory ? "notificationHistory" : "notificationBanners"
    flags: Qt.FramelessWindowHint
    color: "transparent"
    width: Math.max(1, Math.min(360, availableWidth - 24))
    height: Math.max(1, Math.min(availableHeight - 72,
        showHistory ? Math.min(620, content.implicitHeight + panelInset * 2) : content.implicitHeight))
    visible: surfaceReady && (showHistory ? notifications.historyOpen
                                          : !notifications.historyOpen && cards.length > 0)

    Shared.ShellMaterialTheme {
        id: theme
        typographySurface: "topbar"
    }

    readonly property color controlFill: theme.isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.07)
    readonly property color controlHoverFill: theme.isLight ? Qt.rgba(0, 0, 0, 0.09) : Qt.rgba(1, 1, 1, 0.12)
    readonly property color controlBorder: theme.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.08)

    Timer {
        interval: 30000
        running: window.visible
        repeat: true
        onTriggered: window.now = Date.now()
    }

    BackdropEffectRegions {
        anchors.fill: parent
        enabled: theme.isFrosted

        analyticCoverage: RoundedBackdropCoverage {
            item: historyPanel
            cornerRadius: historyPanel.radius
            active: window.showHistory
        }

        BackdropRegion {
            item: historyPanel
            enabled: window.showHistory
            radius: historyPanel.radius
        }
        BackdropRegion {
            readonly property Item card: bannerCards.itemAt(0)
            item: card
            enabled: !window.showHistory && card !== null
            radius: theme.radiusLarge
        }
        BackdropRegion {
            readonly property Item card: bannerCards.itemAt(1)
            item: card
            enabled: !window.showHistory && card !== null
            radius: theme.radiusLarge
        }
        BackdropRegion {
            readonly property Item card: bannerCards.itemAt(2)
            item: card
            enabled: !window.showHistory && card !== null
            radius: theme.radiusLarge
        }
    }

    Rectangle {
        id: historyPanel
        anchors.fill: parent
        visible: window.showHistory
        radius: theme.radiusLarge
        color: theme.background
        border.width: 1
        border.color: theme.border
    }

    // Small flat control used for dismiss/close/clear, like the popup header buttons.
    component GlyphButton: Rectangle {
        id: glyph
        property string label: ""
        property string accessibleName: ""
        signal clicked()

        implicitWidth: Math.max(24, text.implicitWidth + 16)
        implicitHeight: 24
        radius: theme.controlRadius
        color: glyphMouse.containsMouse ? window.controlHoverFill : window.controlFill
        border.width: 1
        border.color: window.controlBorder
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: accessibleName || label
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return) {
                glyph.clicked()
                event.accepted = true
            }
        }
        Behavior on color { ColorAnimation { duration: 120 } }

        Text {
            id: text
            anchors.centerIn: parent
            text: glyph.label
            color: theme.textActive
            font: theme.typography.font("caption")
            renderType: Text.NativeRendering
        }
        MouseArea {
            id: glyphMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: glyph.clicked()
        }
    }

    Flickable {
        id: scroller

        anchors.fill: parent
        anchors.margins: window.showHistory ? window.panelInset : 0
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
            spacing: window.showHistory ? 8 : 8

            RowLayout {
                width: content.width
                height: 28
                visible: window.showHistory
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Notifications")
                    color: theme.textActive
                    opacity: 0.85
                    elide: Text.ElideRight
                    font: theme.typography.font("title")
                    renderType: Text.NativeRendering
                }
                GlyphButton {
                    label: qsTr("Clear")
                    visible: window.cards.length > 0
                    onClicked: window.notifications.clearHistory()
                }
                GlyphButton {
                    label: "×"
                    accessibleName: qsTr("Close notifications")
                    onClicked: window.notifications.historyOpen = false
                }
            }

            Text {
                width: content.width
                height: 56
                visible: window.showHistory && window.cards.length === 0
                text: qsTr("No notifications")
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                color: theme.textSecondary
                font: theme.typography.font("caption")
                renderType: Text.NativeRendering
            }

            Repeater {
                id: bannerCards
                model: window.cards

                delegate: Rectangle {
                    id: card
                    required property var modelData
                    readonly property bool critical: modelData.critical
                    readonly property bool inactive: !modelData.active

                    width: content.width
                    height: details.implicitHeight + window.panelInset * 2
                    radius: window.showHistory ? theme.radiusMedium + 2 : theme.radiusLarge
                    color: window.showHistory ? window.controlFill : theme.background
                    border.width: 1
                    border.color: window.showHistory ? window.controlBorder : theme.border
                    opacity: inactive ? 0.72 : 1

                    HoverHandler { id: cardHover }

                    ColumnLayout {
                        id: details
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: window.panelInset
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 30
                                Layout.preferredHeight: 30
                                Layout.alignment: Qt.AlignTop
                                radius: theme.radiusMedium
                                color: card.critical ? Qt.rgba(1, 0.23, 0.19, 0.25)
                                                     : iconView.ready ? "transparent" : window.controlFill
                                border.width: iconView.ready ? 0 : 1
                                border.color: card.critical ? Qt.rgba(1, 0.23, 0.19, 0.40)
                                                            : window.controlBorder

                                Shared.AstreaIcon {
                                    id: iconView
                                    anchors.fill: parent
                                    iconSize: 30
                                    iconRadius: 7
                                    showFallbackText: false
                                    source: /^[a-zA-Z0-9_.-]+$/.test(card.modelData.appIcon)
                                        ? card.modelData.appIcon : ""
                                    visible: ready
                                }
                                Text {
                                    anchors.centerIn: parent
                                    visible: !iconView.ready
                                    text: (card.modelData.appName || "?").charAt(0).toUpperCase()
                                    textFormat: Text.PlainText
                                    color: card.critical ? theme.iconWarning : theme.textSecondary
                                    font: theme.typography.font("label")
                                    renderType: Text.NativeRendering
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignTop
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Text {
                                        Layout.fillWidth: true
                                        text: card.modelData.appName || qsTr("Notification")
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: card.critical ? theme.iconWarning : theme.textSecondary
                                        font: theme.typography.font("caption")
                                        renderType: Text.NativeRendering
                                    }
                                    Text {
                                        visible: !(card.modelData.active && cardHover.hovered)
                                        text: window.relativeTime(card.modelData.timestamp, window.now)
                                        color: theme.textDim
                                        font: theme.typography.font("caption")
                                        renderType: Text.NativeRendering
                                    }
                                    GlyphButton {
                                        visible: card.modelData.active && cardHover.hovered
                                        Layout.preferredHeight: 18
                                        implicitHeight: 18
                                        label: "×"
                                        accessibleName: qsTr("Dismiss notification")
                                        onClicked: window.notifications.dismiss(card.modelData.notificationId)
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    visible: text.length > 0
                                    text: card.modelData.summary
                                    textFormat: Text.PlainText
                                    color: theme.textActive
                                    font: window.role("label", Font.DemiBold)
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    renderType: Text.NativeRendering
                                }

                                Text {
                                    Layout.fillWidth: true
                                    visible: text.length > 0
                                    text: card.modelData.body
                                    textFormat: Text.PlainText
                                    color: theme.textSecondary
                                    font: theme.typography.font("caption")
                                    wrapMode: Text.Wrap
                                    maximumLineCount: window.showHistory ? 10 : 3
                                    elide: Text.ElideRight
                                    renderType: Text.NativeRendering
                                }
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            Layout.leftMargin: 40
                            visible: card.modelData.active && card.modelData.actions.length > 0
                            spacing: 6

                            Repeater {
                                model: card.modelData.actions || []

                                delegate: Rectangle {
                                    id: action
                                    required property var modelData
                                    required property int index
                                    readonly property bool primary: index === 0

                                    objectName: "notificationAction"
                                    width: Math.min(label.implicitWidth + 24, details.width - 40)
                                    height: 26
                                    radius: theme.controlRadius
                                    activeFocusOnTab: true
                                    color: primary ? Qt.rgba(0.20, 0.60, 1.0, actionMouse.containsMouse ? 0.42 : 0.30)
                                                   : actionMouse.containsMouse ? window.controlHoverFill
                                                                               : window.controlFill
                                    border.width: 1
                                    border.color: primary ? Qt.rgba(0.20, 0.60, 1.0, 0.50) : window.controlBorder
                                    Accessible.role: Accessible.Button
                                    Accessible.name: label.text
                                    Behavior on color { ColorAnimation { duration: 120 } }

                                    function trigger() {
                                        window.notifications.invokeAction(
                                            card.modelData.notificationId, modelData.key)
                                    }
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return) {
                                            trigger()
                                            event.accepted = true
                                        }
                                    }

                                    Text {
                                        id: label
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        text: action.modelData.label || qsTr("Open")
                                        textFormat: Text.PlainText
                                        color: theme.textActive
                                        font: window.role("caption", Font.Medium)
                                        elide: Text.ElideRight
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        renderType: Text.NativeRendering
                                    }
                                    MouseArea {
                                        id: actionMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: action.trigger()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
