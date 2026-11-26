import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Effects
import QtQuick.Layouts
import Astrea.Effects
import Astrea.Shared as Shared

// Notification banners and history, built from the Eclipse SDK (Astrea.Shared):
// ShellCard material, AstreaAppIcon, AppButton and the typography roles.
// Banners follow macOS: a glass card per notification that slides in from the
// screen edge, pauses its expiry under the pointer, swipes right to dismiss and
// slides back out when it ends. The model is kept by notification id so a card
// survives updates and can play its exit after the service has dropped it.
Window {
    id: window

    required property var notifications
    required property bool showHistory
    required property int availableWidth
    required property int availableHeight
    property bool surfaceReady: false
    property double now: Date.now()

    // The surface spans from the bar's reserved band to the output's right
    // edge. The cards line up with the Topbar: their right edge with the
    // status pill's, their top with the Topbar popovers.
    property int alignRight: 6
    property int alignTop: 9

    readonly property var cards: showHistory ? notifications.history : notifications.banners
    // Room left of and below the cards for the shadow and the close button.
    readonly property int edge: 14
    readonly property int cardWidth: Math.max(1, Math.min(356, availableWidth - 24 - edge - alignRight))
    readonly property int stackSpacing: 8
    readonly property int panelInset: 12
    // A banner window stays up while any card is on screen, leaving ones included.
    readonly property bool presenting: !showHistory && stackModel.count > 0
    // Card snapshots by id; leaving cards keep theirs until their exit ends.
    property var cardData: ({})
    // Removals animate only after the first sync has populated the stack.
    property bool settled: false
    property real heldExtent: 0

    readonly property bool portuguese: Qt.locale().name.startsWith("pt")
    function tr(english, portuguese) {
        return window.portuguese ? portuguese : english
    }

    function relativeTime(stamp, current) {
        if (!stamp)
            return ""
        const minutes = Math.floor(Math.max(0, current - stamp) / 60000)
        if (minutes < 1)
            return tr("now", "agora")
        if (minutes < 60)
            return tr("%1m ago", "há %1 min").arg(minutes)
        const hours = Math.floor(minutes / 60)
        if (hours < 24)
            return tr("%1h ago", "há %1 h").arg(hours)
        return tr("%1d ago", "há %1 d").arg(Math.floor(hours / 24))
    }

    function rowOf(id) {
        for (let i = 0; i < stackModel.count; ++i) {
            if (stackModel.get(i).nid === id)
                return i
        }
        return -1
    }

    function syncCards() {
        const incoming = window.cards || []
        const animate = window.visible && window.settled
        const data = {}
        for (const card of incoming)
            data[card.notificationId] = card

        for (let i = stackModel.count - 1; i >= 0; --i) {
            const row = stackModel.get(i)
            if (data[row.nid] !== undefined)
                continue
            if (animate && window.cardData[row.nid] !== undefined) {
                data[row.nid] = window.cardData[row.nid]
                if (!row.leaving)
                    stackModel.setProperty(i, "leaving", true)
            } else {
                stackModel.remove(i)
            }
        }

        for (let j = 0; j < incoming.length; ++j) {
            const id = incoming[j].notificationId
            const existing = rowOf(id)
            if (existing >= 0) {
                if (stackModel.get(existing).leaving)
                    stackModel.setProperty(existing, "leaving", false)
                continue
            }
            const at = j === 0 ? 0 : rowOf(incoming[j - 1].notificationId) + 1
            // Banners always slide in; history cards only when added while open.
            stackModel.insert(Math.max(0, at),
                { nid: id, leaving: false, enter: !window.showHistory || animate })
        }
        window.cardData = data
    }

    function finishLeave(id) {
        const row = rowOf(id)
        if (row >= 0 && stackModel.get(row).leaving)
            stackModel.remove(row)
        if (rowOf(id) < 0 && window.cardData[id] !== undefined) {
            const data = Object.assign({}, window.cardData)
            delete data[id]
            window.cardData = data
        }
    }

    function closeCard(card) {
        if (card.active)
            window.notifications.dismiss(card.notificationId)
        else
            window.notifications.removeFromHistory(card.notificationId)
    }

    function activate(card) {
        if (!card.active)
            return
        if (card.defaultAction)
            window.notifications.invokeAction(card.notificationId, "default")
        else if (!window.showHistory)
            window.notifications.dismiss(card.notificationId)
    }

    objectName: showHistory ? "notificationHistory" : "notificationBanners"
    flags: Qt.FramelessWindowHint
    color: "transparent"
    width: cardWidth + edge + alignRight
    height: Math.max(1, showHistory
        ? Math.min(availableHeight - 72, Math.min(640, historyColumn.implicitHeight + panelInset * 2) + alignTop + edge)
        : Math.ceil(Math.max(stack.implicitHeight, heldExtent)) + alignTop + edge)
    visible: surfaceReady && (showHistory ? notifications.historyOpen
                                          : !notifications.historyOpen && presenting)

    onCardsChanged: syncCards()
    Component.onCompleted: {
        syncCards()
        Qt.callLater(() => window.settled = true)
    }
    Component.onDestruction: {
        if (!showHistory)
            notifications.holdBanners(false)
    }

    ListModel { id: stackModel }

    Shared.ShellMaterialTheme {
        id: theme
        typographySurface: "topbar"
    }

    readonly property color controlFill: theme.isLight ? Qt.rgba(0, 0, 0, 0.045) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color controlHoverFill: theme.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.09)
    readonly property color controlBorder: theme.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.07)
    readonly property real cardRadius: theme.radiusLarge + 4

    Timer {
        interval: 30000
        running: window.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: window.now = Date.now()
    }

    // Shrinking waits for the cards below a removed one to glide up first.
    Timer {
        id: shrinkTimer
        interval: Math.max(Shared.Motion.duration("notifications.notificationSurface.stackMove"), Shared.Motion.duration("notifications.notificationSurface.historyMove")) + 20
        onTriggered: window.heldExtent = stack.implicitHeight
    }

    BackdropEffectRegions {
        anchors.fill: parent
        enabled: theme.isFrosted

        BackdropRegion {
            item: historyPanel
            enabled: window.showHistory
            radius: historyPanel.radius
        }
        BackdropRegion {
            readonly property Item slot: bannerRepeater.count > 0 ? bannerRepeater.itemAt(0) : null
            item: slot ? slot.cardItem : null
            enabled: !window.showHistory && item !== null
            radius: window.cardRadius
        }
        BackdropRegion {
            readonly property Item slot: bannerRepeater.count > 1 ? bannerRepeater.itemAt(1) : null
            item: slot ? slot.cardItem : null
            enabled: !window.showHistory && item !== null
            radius: window.cardRadius
        }
        BackdropRegion {
            readonly property Item slot: bannerRepeater.count > 2 ? bannerRepeater.itemAt(2) : null
            item: slot ? slot.cardItem : null
            enabled: !window.showHistory && item !== null
            radius: window.cardRadius
        }
        BackdropRegion {
            readonly property Item slot: bannerRepeater.count > 3 ? bannerRepeater.itemAt(3) : null
            item: slot ? slot.cardItem : null
            enabled: !window.showHistory && item !== null
            radius: window.cardRadius
        }
    }

    // ---- Banners ---------------------------------------------------------

    Item {
        id: bannerArea
        visible: !window.showHistory
        x: window.edge
        y: window.alignTop
        width: window.cardWidth
        height: stack.implicitHeight

        HoverHandler {
            enabled: !window.showHistory
            onHoveredChanged: window.notifications.holdBanners(hovered)
        }

        Column {
            id: stack
            width: parent.width
            spacing: window.stackSpacing

            onImplicitHeightChanged: {
                if (implicitHeight >= window.heldExtent) {
                    shrinkTimer.stop()
                    window.heldExtent = implicitHeight
                } else {
                    shrinkTimer.restart()
                }
            }

            move: Transition {
                NumberAnimation { properties: "y"; duration: Shared.Motion.duration("notifications.notificationSurface.stackMove"); easing: Shared.Motion.curve("notifications.notificationSurface.stackMove") }
            }

            Repeater {
                id: bannerRepeater
                model: window.showHistory ? null : stackModel
                delegate: cardDelegate
            }
        }
    }

    // ---- History ---------------------------------------------------------

    RectangularShadow {
        visible: window.showHistory
        anchors.fill: historyPanel
        radius: historyPanel.radius
        offset.y: 6
        blur: 26
        spread: -4
        color: theme.shadow
        opacity: 0.55
    }

    Shared.ShellCard {
        id: historyPanel
        visible: window.showHistory
        x: window.edge
        y: window.alignTop
        width: window.cardWidth
        height: window.height - window.alignTop - window.edge
        material: theme
        cardRadius: window.cardRadius
    }

    Flickable {
        id: scroller
        visible: window.showHistory
        anchors.fill: historyPanel
        anchors.margins: window.panelInset
        contentHeight: historyColumn.implicitHeight
        clip: true
        focus: window.showHistory
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        interactive: contentHeight > height

        Controls.ScrollBar.vertical: Controls.ScrollBar {}
        Keys.onEscapePressed: window.notifications.historyOpen = false

        Column {
            id: historyColumn
            width: scroller.width
            spacing: window.stackSpacing

            move: Transition {
                NumberAnimation { properties: "y"; duration: Shared.Motion.duration("notifications.notificationSurface.historyMove"); easing: Shared.Motion.curve("notifications.notificationSurface.historyMove") }
            }

            RowLayout {
                width: historyColumn.width
                height: 30
                spacing: 4

                Shared.TypographyText {
                    Layout.fillWidth: true
                    Layout.leftMargin: 4
                    typography: theme.typography
                    typographyRole: "title"
                    text: window.tr("Notifications", "Notificações")
                    color: theme.textActive
                    elide: Text.ElideRight
                }
                Shared.AppButton {
                    visible: stackModel.count > 0
                    flat: true
                    controlHeight: 26
                    horizontalPadding: 10
                    text: window.tr("Clear", "Limpar")
                    onClicked: window.notifications.clearHistory()
                }
                Shared.AppButton {
                    flat: true
                    controlHeight: 26
                    controlWidth: 26
                    text: "✕"
                    mutedForegroundColor: theme.textSecondary
                    Accessible.name: window.tr("Close notifications", "Fechar notificações")
                    onClicked: window.notifications.historyOpen = false
                }
            }

            Shared.CaptionText {
                width: historyColumn.width
                height: 64
                visible: stackModel.count === 0
                typography: theme.typography
                text: window.tr("No notifications", "Nenhuma notificação")
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                color: theme.textSecondary
            }

            Repeater {
                model: window.showHistory ? stackModel : null
                delegate: cardDelegate
            }
        }
    }

    // ---- Card ------------------------------------------------------------

    Component {
        id: cardDelegate

        Item {
            id: slot

            required property int nid
            required property bool leaving
            required property bool enter

            readonly property var card: window.cardData[nid] || ({})
            readonly property bool active: card.active === true
            readonly property bool critical: card.critical === true
            readonly property bool inPanel: window.showHistory
            readonly property bool hasImage: !!card.image
            readonly property var actions: active && card.actions ? card.actions : []
            readonly property string title: card.summary || card.appName || window.tr("Notification", "Notificação")
            readonly property string bodyText: card.summary ? (card.body || "") : ""
            readonly property Item cardItem: body
            // Horizontal travel of the card: entrance, swipe and exit.
            property real offset: enter ? window.cardWidth + window.alignRight : 0
            property bool entered: false
            property bool optionsOpen: false
            readonly property real exitOffset: window.cardWidth + window.alignRight + 8

            function maybeEnter() {
                if (!enter || entered || !window.visible)
                    return
                entered = true
                enterAnimation.start()
            }

            width: inPanel ? historyColumn.width : window.cardWidth
            height: body.height

            Component.onCompleted: maybeEnter()
            onLeavingChanged: {
                if (!leaving)
                    return
                enterAnimation.stop()
                settleAnimation.stop()
                exitAnimation.from = offset
                exitAnimation.start()
            }

            Connections {
                target: window
                function onVisibleChanged() { slot.maybeEnter() }
            }

            NumberAnimation {
                id: enterAnimation
                target: slot
                property: "offset"
                to: 0
                duration: Shared.Motion.duration("notifications.notificationSurface.enter"); easing: Shared.Motion.curve("notifications.notificationSurface.enter")
            }
            NumberAnimation {
                id: settleAnimation
                target: slot
                property: "offset"
                to: 0
                duration: Shared.Motion.duration("notifications.notificationSurface.settle"); easing: Shared.Motion.curve("notifications.notificationSurface.settle")
            }
            NumberAnimation {
                id: exitAnimation
                target: slot
                property: "offset"
                to: slot.exitOffset
                duration: Shared.Motion.duration("notifications.notificationSurface.exit"); easing: Shared.Motion.curve("notifications.notificationSurface.exit")
                onFinished: window.finishLeave(slot.nid)
            }

            RectangularShadow {
                visible: !slot.inPanel
                anchors.fill: body
                radius: body.radius
                offset.y: 5
                blur: 22
                spread: -3
                color: theme.shadow
                opacity: 0.5
            }

            Shared.ShellCard {
                id: body

                objectName: slot.active && slot.card.defaultAction ? "notificationDefaultAction" : ""
                x: slot.offset
                width: parent.width
                height: Math.max(62, content.implicitHeight + 22)
                material: theme
                cardRadius: slot.inPanel ? theme.radiusLarge : window.cardRadius
                color: slot.inPanel ? (cardHover.hovered ? window.controlHoverFill : window.controlFill)
                                    : theme.background
                border.color: slot.inPanel ? window.controlBorder : theme.border
                opacity: slot.active || !slot.inPanel ? 1 : 0.78
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: slot.title
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                            || event.key === Qt.Key_Enter) {
                        window.activate(slot.card)
                        event.accepted = true
                    } else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                        window.closeCard(slot.card)
                        event.accepted = true
                    }
                }

                Behavior on color { ColorAnimation { duration: Shared.Motion.duration("notifications.notificationSurface.hoverColor"); easing: Shared.Motion.curve("notifications.notificationSurface.hoverColor") } }

                HoverHandler { id: cardHover }

                TapHandler {
                    enabled: !slot.leaving && !closeHover.hovered && !pillHover.hovered
                             && !optionsHover.hovered
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: window.activate(slot.card)
                }

                // Swipe right to dismiss; a short pull springs back.
                DragHandler {
                    enabled: !slot.leaving && !closeHover.hovered && !pillHover.hovered
                    target: null
                    yAxis.enabled: false
                    property real startOffset: 0
                    onActiveChanged: {
                        if (active) {
                            enterAnimation.stop()
                            settleAnimation.stop()
                            startOffset = slot.offset
                            return
                        }
                        const fling = centroid.velocity.x > 700
                        if (slot.offset > body.width * 0.32 || (fling && slot.offset > 12))
                            window.closeCard(slot.card)
                        else
                            settleAnimation.start()
                    }
                    onTranslationChanged: {
                        if (!active)
                            return
                        const next = startOffset + translation.x
                        // Pulls to the left resist like a rubber band.
                        slot.offset = next >= 0 ? next : -Math.sqrt(-next) * 2.2
                    }
                }

                // Pointer left the card: fold the options list back.
                Timer {
                    id: foldTimer
                    interval: 700
                    onTriggered: slot.optionsOpen = false
                }
                Connections {
                    target: cardHover
                    function onHoveredChanged() {
                        if (cardHover.hovered)
                            foldTimer.stop()
                        else if (slot.optionsOpen)
                            foldTimer.restart()
                    }
                }

                Column {
                    id: content
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 12
                    anchors.rightMargin: 14
                    anchors.topMargin: 11
                    spacing: 8

                    RowLayout {
                        id: mainRow
                        width: parent.width
                        spacing: 11

                        // App icon, or the hint image with the app icon as a badge;
                        // centred on the text like macOS.
                        Item {
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            Layout.alignment: Qt.AlignVCenter

                            Shared.AstreaAppIcon {
                                visible: !slot.hasImage
                                anchors.fill: parent
                                iconSize: 36
                                fallbackRadius: 9
                                fallbackFontSize: 15
                                fallbackColor: window.controlFill
                                fallbackTextColor: theme.textSecondary
                                appName: slot.card.appName || ""
                                iconSource: slot.hasImage ? "" : (slot.card.appIcon || "")
                            }

                            Shared.AstreaIcon {
                                visible: slot.hasImage
                                anchors.fill: parent
                                iconSize: 36
                                iconRadius: 18
                                mipmap: false
                                showFallbackText: false
                                source: slot.card.image || ""
                            }

                            Shared.AstreaAppIcon {
                                visible: slot.hasImage
                                width: 17
                                height: 17
                                x: parent.width - width + 3
                                y: parent.height - height + 3
                                iconSize: 17
                                showFallbackText: false
                                appName: slot.card.appName || ""
                                iconSource: slot.hasImage ? (slot.card.appIcon || "") : ""
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 1

                            // Urgent notifications carry a small header, like
                            // "Time Sensitive" on macOS.
                            Shared.CaptionText {
                                Layout.fillWidth: true
                                visible: slot.critical
                                typography: theme.typography
                                text: window.tr("URGENT", "URGENTE")
                                font.weight: Font.Medium
                                font.letterSpacing: 0.4
                                color: theme.iconWarning
                                elide: Text.ElideRight
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Shared.TypographyText {
                                    Layout.fillWidth: true
                                    typography: theme.typography
                                    typographyRole: "label"
                                    font.weight: Font.DemiBold
                                    text: slot.title
                                    textFormat: Text.PlainText
                                    color: theme.textActive
                                    elide: Text.ElideRight
                                }
                                Shared.CaptionText {
                                    // The panel's close button takes this corner on hover.
                                    opacity: slot.inPanel && cardHover.hovered ? 0 : 1
                                    Layout.rightMargin: slot.inPanel ? 2 : 0
                                    typography: theme.typography
                                    text: window.relativeTime(slot.card.timestamp, window.now)
                                    color: theme.textDim
                                }
                            }

                            Shared.TypographyText {
                                Layout.fillWidth: true
                                visible: text.length > 0
                                typography: theme.typography
                                typographyRole: "label"
                                text: slot.bodyText
                                textFormat: Text.PlainText
                                color: theme.textMain
                                // The options pill sits on the last line's right end.
                                rightPadding: slot.actions.length > 0 ? optionsPill.width + 8 : 0
                                wrapMode: Text.Wrap
                                maximumLineCount: slot.inPanel ? 8 : 4
                                elide: Text.ElideRight
                            }

                            // Room for the pill when there is no body line.
                            Item {
                                Layout.preferredHeight: optionsPill.height
                                visible: slot.actions.length > 0 && slot.bodyText.length === 0
                            }
                        }
                    }

                    // Actions unfold inside the card, like the macOS Options menu.
                    Column {
                        id: optionsList
                        width: parent.width
                        visible: slot.optionsOpen
                        spacing: 2

                        HoverHandler { id: optionsHover }

                        Rectangle {
                            width: parent.width
                            height: 1
                            color: theme.separator
                        }

                        Repeater {
                            model: slot.optionsOpen ? slot.actions : []

                            delegate: Rectangle {
                                id: option
                                required property var modelData

                                objectName: "notificationAction"
                                width: optionsList.width
                                height: 28
                                radius: theme.radiusMedium
                                color: optionHover.hovered ? theme.hover : "transparent"
                                activeFocusOnTab: true
                                Accessible.role: Accessible.MenuItem
                                Accessible.name: optionLabel.text
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Space || event.key === Qt.Key_Return) {
                                        window.notifications.invokeAction(
                                            slot.card.notificationId, option.modelData.key)
                                        event.accepted = true
                                    }
                                }

                                Shared.LabelText {
                                    id: optionLabel
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    typography: theme.typography
                                    text: option.modelData.label || window.tr("Open", "Abrir")
                                    textFormat: Text.PlainText
                                    color: theme.textActive
                                    elide: Text.ElideRight
                                }
                                Shared.AppPressTint {
                                    anchors.fill: parent
                                    radius: parent.radius
                                    pressed: optionTap.pressed
                                }
                                HoverHandler { id: optionHover; cursorShape: Qt.PointingHandCursor }
                                TapHandler {
                                    id: optionTap
                                    gesturePolicy: TapHandler.ReleaseWithinBounds
                                    onTapped: window.notifications.invokeAction(
                                        slot.card.notificationId, option.modelData.key)
                                }
                            }
                        }
                    }
                }

                // macOS "Options" pill: a single action shows its own label.
                Rectangle {
                    id: optionsPill
                    readonly property bool single: slot.actions.length === 1
                    readonly property bool shown: slot.actions.length > 0 && !slot.leaving
                        && (cardHover.hovered || slot.optionsOpen || slot.inPanel)
                    anchors.right: content.right
                    y: content.y + mainRow.y + mainRow.height - height + 1
                    width: pillRow.implicitWidth + 20
                    height: 22
                    radius: height / 2
                    color: pillHover.hovered || slot.optionsOpen ? window.controlHoverFill : window.controlFill
                    border.width: 1
                    border.color: window.controlBorder
                    opacity: shown ? 1 : 0
                    visible: opacity > 0 && slot.actions.length > 0
                    activeFocusOnTab: slot.actions.length > 0
                    Accessible.role: Accessible.Button
                    Accessible.name: pillLabel.text

                    function trigger() {
                        if (single)
                            window.notifications.invokeAction(slot.card.notificationId, slot.actions[0].key)
                        else
                            slot.optionsOpen = !slot.optionsOpen
                    }
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return) {
                            trigger()
                            event.accepted = true
                        }
                    }

                    Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("notifications.notificationSurface.hoverFade"); easing: Shared.Motion.curve("notifications.notificationSurface.hoverFade") } }
                    Behavior on color { ColorAnimation { duration: Shared.Motion.duration("notifications.notificationSurface.hoverColor"); easing: Shared.Motion.curve("notifications.notificationSurface.hoverColor") } }

                    Row {
                        id: pillRow
                        anchors.centerIn: parent
                        spacing: 5

                        Shared.CaptionText {
                            id: pillLabel
                            anchors.verticalCenter: parent.verticalCenter
                            typography: theme.typography
                            font.weight: Font.Medium
                            text: optionsPill.single
                                ? (slot.actions[0].label || window.tr("Open", "Abrir"))
                                : window.tr("Options", "Opções")
                            textFormat: Text.PlainText
                            color: theme.textActive
                        }
                        // Chevron, flipped while the list is open.
                        Item {
                            visible: !optionsPill.single
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.verticalCenterOffset: slot.optionsOpen ? -1 : 1
                            width: 7
                            height: 4
                            rotation: slot.optionsOpen ? 180 : 0
                            Behavior on rotation { NumberAnimation { duration: Shared.Motion.duration("notifications.notificationSurface.expandRotation"); easing: Shared.Motion.curve("notifications.notificationSurface.expandRotation") } }
                            Repeater {
                                model: 2
                                Rectangle {
                                    required property int index
                                    x: index === 0 ? 0 : 3
                                    y: 1
                                    width: 4.6
                                    height: 1.4
                                    radius: 0.7
                                    rotation: index === 0 ? 40 : -40
                                    color: theme.textActive
                                    antialiasing: true
                                }
                            }
                        }
                    }

                    Shared.AppPressTint {
                        anchors.fill: parent
                        radius: parent.radius
                        pressed: pillTap.pressed
                    }
                    HoverHandler { id: pillHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        id: pillTap
                        gesturePolicy: TapHandler.ReleaseWithinBounds
                        onTapped: optionsPill.trigger()
                    }
                }

                // Close button: overhangs the top-left corner of a banner, sits
                // in the top-right corner inside the panel; shown on hover.
                Rectangle {
                    id: closeButton
                    readonly property bool shown: (cardHover.hovered || closeHover.hovered)
                                                  && !slot.leaving
                    x: slot.inPanel ? body.width - width - 8 : -7
                    y: slot.inPanel ? 9 : -7
                    width: 20
                    height: 20
                    radius: 10
                    color: closeHover.hovered ? theme.surfaceElevated
                                              : Qt.tint(theme.surfaceElevated, Qt.rgba(0, 0, 0, 0.10))
                    border.width: 1
                    border.color: theme.border
                    opacity: shown ? 1 : 0
                    scale: shown ? 1 : 0.6
                    visible: opacity > 0
                    Accessible.role: Accessible.Button
                    Accessible.name: slot.active ? window.tr("Dismiss notification", "Dispensar notificação")
                                                 : window.tr("Remove notification", "Remover notificação")

                    Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("notifications.notificationSurface.hoverFade"); easing: Shared.Motion.curve("notifications.notificationSurface.hoverFade") } }
                    Behavior on scale { NumberAnimation { duration: Shared.Motion.duration("notifications.notificationSurface.actionScale"); easing: Shared.Motion.curve("notifications.notificationSurface.actionScale") } }

                    Repeater {
                        model: 2
                        Rectangle {
                            required property int index
                            anchors.centerIn: parent
                            width: 8
                            height: 1.5
                            radius: 0.75
                            rotation: index === 0 ? 45 : -45
                            color: theme.textSecondary
                            antialiasing: true
                        }
                    }

                    HoverHandler { id: closeHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        gesturePolicy: TapHandler.ReleaseWithinBounds
                        onTapped: window.closeCard(slot.card)
                    }
                }
            }
        }
    }
}
