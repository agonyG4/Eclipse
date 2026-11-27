import QtQuick
import Astrea.Shared as MotionShared
import QtQuick.Window
import Astrea.Effects
import Astrea.System
import "../components"
import "../popups"
import "../menus"
import "../editing"

Window {
    id: window

    property var barController: null
    property string outputKey: ""
    property var clockService: null
    property var audioService: null
    property var networkService: null
    property var bluetoothService: null
    property var statusNotifierService: null
    property var popupController: null
    property var barGeometry: null
    property int outputWidth: 1
    property int outputHeight: 1
    property int sidePadding: barGeometry ? barGeometry.popupSidePadding : 8
    property int topOffset: barGeometry ? barGeometry.popupTop : 54
    // Attached popups hang from the bottom edge of the bar pills.
    property int attachedTop: barGeometry ? barGeometry.topMargin + barGeometry.pillHeight : 41
    property string popupStyle: preferences.popupStyle
    // Opened from the taskbar: the cards rise from above the bottom edge and
    // always float.
    readonly property int bottomInset: popupController ? popupController.bottomInset : 0
    readonly property bool fromBottom: bottomInset > 0
    readonly property bool attachedStyle: popupStyle === "attached" && !fromBottom
    readonly property real hiddenScale: 0.94
    readonly property int floatingLift: 8
    readonly property int enterDuration: MotionShared.Motion.duration(attachedStyle ? "topbar.popup.attachedEnter" : "topbar.popup.floatingEnter")
    readonly property int exitDuration: MotionShared.Motion.duration(attachedStyle ? "topbar.popup.attachedExit" : "topbar.popup.floatingExit")
    // 0 = hidden, 1 = presented. Every visual of the active popup derives
    // from this one value so an interrupted enter/exit reverses in place.
    property real presentation: 0
    property bool entering: true
    readonly property Item activePopup: panelLoader.item
    visible: false
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowStaysOnTopHint
    width: outputWidth
    height: outputHeight

    TopbarPreferences { id: preferences }

    function cardProgress(card) {
        return card === window.activePopup ? window.presentation : 0
    }

    function cardOpacity(card) {
        const p = cardProgress(card)
        if (window.attachedStyle)
            return Math.max(0, Math.min(1, p * 4))
        // Fade in quickly, fade out along the whole exit.
        return Math.max(0, Math.min(1, window.entering ? p * 1.8 : p))
    }

    function cardScale(card) {
        if (window.attachedStyle)
            return 1
        return window.hiddenScale + (1 - window.hiddenScale) * cardProgress(card)
    }

    function cardY(card) {
        const p = cardProgress(card)
        if (window.fromBottom)
            return window.outputHeight - window.bottomInset - window.sidePadding - card.height
                + (1 - p) * window.floatingLift
        if (window.attachedStyle)
            return -(1 - Math.max(0, Math.min(1, p))) * card.height
        return window.topOffset - (1 - p) * window.floatingLift
    }

    function cardX(card) {
        if (panelLoader.sourceComponent === galleryPanel)
            return Math.max(sidePadding, Math.round((outputWidth - card.width) / 2))
        if (popupController && barGeometry)
            return barGeometry.popupX(outputWidth, card.width, popupController.anchorX, sidePadding)
        return sidePadding
    }

    // The compositor blur is all-or-nothing per region, so a fading card
    // would leave a full-strength frosted rectangle behind it until the very
    // last frame. The blur region instead tracks the card's visible extent and
    // shrinks with it.
    Item {
        id: blurProxy
        objectName: "popupBlurProxy"
        readonly property Item card: window.activePopup
        readonly property real progress: card
            ? Math.max(0, Math.min(1, window.attachedStyle ? window.presentation
                                                           : window.cardOpacity(card)))
            : 0
        readonly property real cardScaleValue: card ? card.scale : 1
        x: card ? card.x + card.width * (1 - cardScaleValue) / 2 : 0
        y: !card ? 0 : window.attachedStyle ? window.attachedTop : card.y
        width: card ? card.width * cardScaleValue : 0
        height: card ? card.height * cardScaleValue * progress : 0
        visible: card !== null && card.visible && height >= 1
        readonly property bool blurred: visible && !!card && card.blurBacked !== false
        readonly property real radius: card
            ? Math.min(card.radius * cardScaleValue, width / 2, height / 2) : 0
    }

    Item {
        id: blurTopStrip
        objectName: "popupBlurTopStrip"
        x: blurProxy.x
        y: blurProxy.y
        width: blurProxy.width
        height: Math.min(blurProxy.height, blurProxy.radius)
        visible: window.attachedStyle && blurProxy.blurred && height >= 1
    }

    BackdropEffectRegions {
        id: backdropRegions
        anchors.fill: parent
        enabled: !!blurProxy.card && blurProxy.card.useBackdrop

        analyticCoverage: RoundedBackdropCoverage {
            item: blurProxy
            cornerRadius: blurProxy.radius
            active: blurProxy.blurred && !blurTopStrip.visible
        }

        BackdropRegion {
            item: blurProxy
            enabled: blurProxy.blurred
            radius: blurProxy.radius
        }
        BackdropRegion {
            item: blurTopStrip
            enabled: blurTopStrip.visible
            radius: 0
        }
    }

    MouseArea {
        objectName: "popupClickShield"
        anchors.fill: parent
        enabled: popupController && popupController.surfaceRequired
            && window.activePopup !== null
        z: 0
        onClicked: popupController.close()
    }

    Item {
        objectName: "popupFrame"
        x: 0
        width: window.width
        y: window.attachedStyle ? window.attachedTop : 0
        height: Math.max(0, window.height - y)
        clip: window.attachedStyle
        z: 2

        Loader {
            id: panelLoader
            focus: true

            onLoaded: {
                const card = item
                card.width = Qt.binding(() => window.barGeometry
                    ? window.barGeometry.popupWidth(window.outputWidth, card.implicitWidth,
                                                    window.sidePadding)
                    : card.implicitWidth)
                card.x = Qt.binding(() => window.cardX(card))
                card.y = Qt.binding(() => window.cardY(card))
                card.attachedTop = Qt.binding(() => window.attachedStyle)
                card.transformOrigin = Qt.binding(() => window.fromBottom ? Item.Bottom : Item.Top)
                card.opacity = Qt.binding(() => window.cardOpacity(card))
                card.scale = Qt.binding(() => window.cardScale(card))
            }
        }
    }

    Component {
        id: astreaPanel
        AstreaMenu {
            objectName: "astreaMenu"
            barController: window.barController
            popupController: window.popupController
        }
    }
    Component {
        id: networkPanel
        NetworkPopup {
            objectName: "networkPopup"
            networkService: window.networkService
        }
    }
    Component {
        id: bluetoothPanel
        BluetoothPopup {
            objectName: "bluetoothPopup"
            bluetoothService: window.bluetoothService
        }
    }
    Component {
        id: volumePanel
        VolumePopup {
            objectName: "volumePopup"
            audioService: window.audioService
        }
    }
    Component {
        id: barMenuPanel
        BarContextMenu {
            objectName: "barContextMenu"
            barController: window.barController
            popupController: window.popupController
        }
    }
    Component {
        id: microphonePanel
        MicrophonePopup {
            audioService: window.audioService
            meterRequested: !!window.popupController && window.popupController.popupOpen
                            && window.popupController.kind === 8
            accentColor: preferences.microphoneColor
        }
    }
    Component {
        id: displayPanel
        DisplayPopup {
            displayControls: typeof DisplayControls !== "undefined" ? DisplayControls : null
            themeController: typeof ThemeController !== "undefined" ? ThemeController : null
        }
    }
    Component {
        id: galleryPanel
        EditMenuBarGallery {
            objectName: "editMenuBarGallery"
            barController: window.barController
            popupController: window.popupController
            orderStore: window.fromBottom && window.barController
                && window.barController.taskbarOrderStore !== undefined
                ? window.barController.taskbarOrderStore : null
            outputKey: window.outputKey
            ghostHost: dragGhostHost
            clockService: window.clockService
            maxHeight: Math.max(280, window.fromBottom
                ? window.outputHeight - window.bottomInset - 2 * window.sidePadding
                : window.outputHeight - window.topOffset - window.sidePadding)
        }
    }

    // Window-sized layer the edit gallery's drag ghost floats in, above every
    // card and outside their clipping.
    Item {
        id: dragGhostHost
        objectName: "dragGhostHost"
        anchors.fill: parent
        z: 20
    }

    function componentForKind(kind) {
        switch (kind) {
        case 1: return astreaPanel
        case 3: return networkPanel
        case 4: return bluetoothPanel
        case 5: return volumePanel
        case 6: return barMenuPanel
        case 7: return galleryPanel
        case 8: return microphonePanel
        case 9: return displayPanel
        default: return null
        }
    }

    NumberAnimation {
        id: popupEnter
        objectName: "popupEnter"
        target: window
        property: "presentation"
        to: 1
        duration: window.enterDuration
        // Floating cards settle with a slight spring; attached sheets glide
        // out from under the bar and must not overshoot past its edge.
        easing: MotionShared.Motion.curve(window.attachedStyle ? "topbar.popup.attachedEnter" : "topbar.popup.floatingEnter")
    }

    NumberAnimation {
        id: popupExit
        objectName: "popupExit"
        target: window
        property: "presentation"
        to: 0
        duration: window.exitDuration
        easing: MotionShared.Motion.curve(window.attachedStyle ? "topbar.popup.attachedExit" : "topbar.popup.floatingExit")
        onFinished: {
            if (popupController && popupController.closing
                    && panelLoader.sourceComponent === window.componentForKind(popupController.kind))
                popupController.completeClose()
        }
    }

    function syncPopupPresentation() {
        // The controller holds surfaceRequired through the exit animation.
        const next = popupController && popupController.surfaceRequired
            ? componentForKind(popupController.kind) : null
        if (next !== panelLoader.sourceComponent) {
            popupEnter.stop()
            popupExit.stop()
            presentation = 0
            panelLoader.sourceComponent = next
        }

        if (!next)
            return
        if (popupController.closing) {
            popupEnter.stop()
            entering = false
            popupExit.restart()
        } else if (popupController.popupOpen) {
            popupExit.stop()
            entering = true
            popupEnter.restart()
        }
    }

    Connections {
        target: popupController
        function onChanged() { window.syncPopupPresentation() }
    }

    Component.onCompleted: syncPopupPresentation()
}
