import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Astrea.Wallpapers
import Astrea.Shared as Shared

Item {
    id: root
    property var theme
    readonly property alias backdropItem: showcase
    readonly property real backdropScroll: flick.contentY
    property var items: []
    property var recent: []
    property var currentKeys: []
    property string pendingKey: ""
    property string featuredKey: ""
    property bool previewPlaying: true
    readonly property var nativePreview: {
        try { return JSON.parse(Wallpapers.previewJson || "{}") } catch (_) { return ({}) }
    }
    readonly property bool nativeCurrent: current && !!hero && hero.source === "engine"
    readonly property bool homeVisible: visible && !!Window.window && Window.window.visibility !== Window.Minimized
    readonly property bool heroVisible: homeVisible && flick.contentY < showcase.height - 40
    readonly property string previewKey: nativeCurrent && heroVisible ? heroKey : ""
    readonly property bool wantsLive: previewKey !== "" && previewPlaying
    readonly property bool hasNativePreview: nativeCurrent && nativePreview.key === heroKey && !!nativePreview.url
    // A decoded native frame remains the displayed source while subsequent
    // asynchronous decodes are pending. Loading is not a source change.
    property string nativeSessionKey: ""
    property bool nativePresented: false
    property bool nativeFallback: false
    readonly property bool catalogVisible: !nativeCurrent || (nativeFallback && !nativePresented)
    readonly property bool heroReady: nativeCurrent
        ? nativeSessionKey === heroKey && (nativePresented || (nativeFallback && incomingPoster.readyForSource))
        : incomingPoster.readyForSource

    function syncPreview() {
        if (nativeSessionKey !== previewKey) {
            nativeSessionKey = previewKey
            nativePresented = false
            nativeFallback = false
            nativeDeadline.stop()
            nativeImage.source = ""
        }
        Wallpapers.setHomePreview(previewKey, wantsLive)
        if (wantsLive && !nativePresented && !nativeFallback && !nativeDeadline.running)
            nativeDeadline.start()
        if (!wantsLive) {
            nativeDeadline.stop()
            if (previewKey !== "" && !nativePresented) nativeFallback = true
        }
        nativeDecode.restart()
    }
    function decodeLatestNative() {
        if (!hasNativePreview || nativeSessionKey !== heroKey || !heroVisible) return
        if (nativeImage.status === Image.Loading) return
        const next = nativePreview.url
        if (nativeImage.source.toString() !== next) nativeImage.source = next
    }
    Timer { id: previewRequest; interval: 0; onTriggered: root.syncPreview() }
    Timer { id: nativeDecode; interval: 0; onTriggered: root.decodeLatestNative() }
    Timer {
        id: nativeDeadline
        interval: 2000
        onTriggered: if (!root.nativePresented) {
            root.nativeFallback = true
            transitionCheck.restart()
        }
    }
    onPreviewKeyChanged: previewRequest.restart()
    onWantsLiveChanged: previewRequest.restart()
    onNativePreviewChanged: nativeDecode.restart()
    onHeroReadyChanged: transitionCheck.restart()
    Component.onDestruction: Wallpapers.setHomePreview("", false)
    readonly property var featured: {
        const seen = new Set()
        return items.filter(item => currentKeys.includes(item.key)).concat(recent, items).filter(item => {
            if (seen.has(item.key) || !item.preview) return false
            seen.add(item.key)
            return true
        }).slice(0, 5)
    }
    readonly property var hero: featured.find(item => item.key === featuredKey) || featured[0] || items[0] || null
    readonly property bool current: !!hero && currentKeys.includes(hero.key)
    readonly property var browseItems: items.filter(item => !recent.slice(0, 4).some(r => r.key === item.key)).slice(0, 4)
    signal browse()
    signal customize(var item)
    signal apply(var item)
    signal contextRequested(var item, real x, real y)

    // Capture only on a selection change, never on animated frame updates.
    // Keep the actual outgoing frame (including a native preview), not its GIF
    // poster. Retain one grab result until the incoming source is ready.
    property string queuedHeroKey: ""
    property bool capturing: false
    property bool transitioning: false
    property var frozenFrame: null
    property real transitionOpacity: 0
    property int captureGeneration: 0

    function choose(delta) {
        if (!featured.length) return
        const index = featured.findIndex(item => item.key === (queuedHeroKey || heroKey))
        requestHero(featured[(index + delta + featured.length) % featured.length].key)
    }

    function requestHero(key) {
        if (!featured.some(item => item.key === key)) return
        queuedHeroKey = key
        // While waiting for a slow incoming decoder, reuse the retained frame
        // rather than queueing behind a stalled transition or grabbing again.
        if (transitioning && !fadePrevious.running) {
            if (key === heroKey) queuedHeroKey = ""
            else commitSelection(true)
        } else if (!capturing && !transitioning) startSelection()
    }

    function startSelection() {
        if (!queuedHeroKey || queuedHeroKey === heroKey) {
            queuedHeroKey = ""
            return
        }
        if (!heroReady || !heroVisible || theme.animationSlow <= 0) {
            commitSelection(false)
            return
        }
        capturing = true
        const generation = ++captureGeneration
        // The old source stays on screen until its frame has been captured.
        const scale = Math.min(1, 1536 / Math.max(1, heroVisual.width))
        const size = Qt.size(Math.max(1, Math.round(heroVisual.width * scale)),
                             Math.max(1, Math.round(heroVisual.height * scale)))
        captureTimeout.restart()
        if (!heroVisual.grabToImage(result => {
            if (!capturing || generation !== captureGeneration) return
            if (!result || !result.url) { commitSelection(false); return }
            frozenFrame = result
            if (capturing && frozenImage.status === Image.Ready) commitSelection(true)
        }, size)) commitSelection(false)
    }

    function commitSelection(withFrame) {
        captureTimeout.stop()
        capturing = false
        ++captureGeneration
        const next = queuedHeroKey
        queuedHeroKey = ""
        if (!next || next === heroKey || !featured.some(item => item.key === next)) {
            frozenFrame = null
            return
        }
        transitioning = withFrame
        transitionOpacity = withFrame ? 1 : 0
        if (!withFrame) frozenFrame = null
        featuredKey = next
        previewPlaying = true
        if (withFrame) {
            transitionTimeout.restart()
            transitionCheck.restart()
        }
    }

    function maybeFade() {
        if (!transitioning || fadePrevious.running || !heroReady) return
        // If the incoming catalog item is a GIF, wait for its own first
        // animated frame, not the still or the outgoing movie's ready flag.
        if (!nativeCurrent && hero && hero.animatedPreview && previewPlaying
                && !incomingPoster.movieReadyForSource) return
        fadePrevious.start()
    }

    function finishTransition() {
        transitionTimeout.stop()
        transitioning = false
        frozenFrame = null
        if (queuedHeroKey) selectionTimer.restart()
    }

    Timer { id: selectionTimer; interval: 0; onTriggered: root.startSelection() }
    Timer { id: transitionCheck; interval: 0; onTriggered: root.maybeFade() }
    Timer { id: captureTimeout; interval: 600; onTriggered: root.commitSelection(false) }
    Timer {
        id: transitionTimeout
        interval: root.nativeCurrent ? 2500 : 1000
        onTriggered: {
            if (!root.transitioning || fadePrevious.running) return
            // A broken animation may still have a valid poster. If there is
            // no incoming image at all, keep the outgoing frame until ready.
            if (root.heroReady) fadePrevious.start()
            // No polling: readiness signals or a new selection will resume it.
        }
    }
    NumberAnimation {
        id: fadePrevious
        target: root
        property: "transitionOpacity"
        from: 1
        to: 0
        duration: root.theme.animationSlow
        easing: Shared.Motion.curve("curves.standard")
        onFinished: root.finishTransition()
    }
    Component.onCompleted: previewRequest.restart()

    readonly property string heroKey: hero ? hero.key : ""
    onHeroKeyChanged: { previewPlaying = true; previewRequest.restart(); transitionCheck.restart() }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: body.height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        ColumnLayout {
            id: body
            width: flick.width
            spacing: 18

            Item {
                id: showcase
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(320, Math.min(465, flick.height * 0.61))
                Item {
                    id: heroVisual
                    anchors.fill: parent
                    Rectangle {
                        anchors.fill: parent
                        color: root.theme.cardBg
                    }
                    WallpaperPreview {
                        id: incomingPoster
                        anchors.fill: parent
                        onReadyForSourceChanged: transitionCheck.restart()
                        onMovieReadyForSourceChanged: transitionCheck.restart()
                        objectName: "heroCatalogPreview"
                        visible: root.catalogVisible
                        source: root.hero ? root.hero.preview || "" : ""
                        animated: !!root.hero && !!root.hero.animatedPreview
                        animate: root.previewPlaying && root.heroVisible && !root.nativeCurrent
                        radius: 0
                        previewLogicalWidth: 1024
                        maximumPixelWidth: 1536
                    }
                    Image {
                        id: nativeImage
                        anchors.fill: parent
                        objectName: "heroNativePreview"
                        source: ""
                        visible: root.nativeCurrent && root.nativePresented && root.nativeSessionKey === root.heroKey
                        onStatusChanged: {
                            if (status === Image.Ready && root.nativeSessionKey === root.heroKey
                                    && root.hasNativePreview && source.toString() !== "") {
                                root.nativePresented = true
                                nativeDeadline.stop()
                            }
                            // Coalesce arriving frames, not a series of canceled decodes.
                            if (status !== Image.Loading) nativeDecode.restart()
                        }
                        asynchronous: true
                        cache: false
                        retainWhileLoading: true
                        fillMode: Image.PreserveAspectCrop
                        sourceSize: Qt.size(1920,1080)
                        smooth: true
                    }
                }
                Image {
                    id: frozenImage
                    objectName: "heroFrozenFrame"
                    anchors.fill: parent
                    source: root.frozenFrame ? root.frozenFrame.url : ""
                    asynchronous: false
                    cache: false
                    smooth: true
                    fillMode: Image.Stretch
                    visible: root.transitioning
                    opacity: root.transitionOpacity
                    onStatusChanged: if (status === Image.Ready && root.capturing)
                        root.commitSelection(true)
                }
                // Cheap gradients, no shader layer or offscreen blur.
                Rectangle {
                    anchors { left: parent.left; right: parent.right; top: parent.top }
                    height: 100
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#b0000000" }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 0.38; color: "#09000000" }
                        GradientStop { position: 0.79; color: "#c0000000" }
                        GradientStop { position: 1; color: root.theme.isLight ? "#f6f7fa" : "#1c1c1e" }
                    }
                }
                ColumnLayout {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 54; rightMargin: 54; bottomMargin: 51 }
                    spacing: 9
                    Text {
                        Layout.fillWidth: true
                        text: root.current ? qsTr("CURRENT WALLPAPER") : qsTr("FROM YOUR LIBRARY")
                        font.family: root.theme.fontFamily
                        font.pixelSize: 11
                        font.letterSpacing: 1.4
                        font.weight: Font.DemiBold
                        color: "#d6d6dc"
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.hero ? root.hero.name || qsTr("Wallpaper") : qsTr("Make your desktop yours")
                        font.family: root.theme.fontFamily
                        font.pixelSize: 34
                        font.weight: Font.DemiBold
                        color: "white"
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: !root.hero ? qsTr("Add pictures or install an animated wallpaper provider.")
                            : (root.hero.width > 0 && root.hero.height > 0 ? root.hero.width + " × " + root.hero.height + "  ·  " : "")
                                + (root.hero.source === "paper" ? qsTr("Desktop picture") : ({scene:qsTr("Animated scene"),video:qsTr("Video wallpaper"),web:qsTr("Web wallpaper")})[root.hero.type] || qsTr("Animated wallpaper"))
                        color: "#d1d1d6"
                        font.pixelSize: root.theme.fontSizeNormal
                        elide: Text.ElideRight
                    }
                    RowLayout {
                        spacing: 8
                        Rectangle {
                            visible: root.current
                            radius: 18
                            implicitHeight: 34
                            implicitWidth: activeLabel.implicitWidth + 28
                            color: Qt.rgba(0, 0, 0, 0.42)
                            border.width: 1
                            border.color: "#50ffffff"
                            Text {
                                id: activeLabel
                                anchors.centerIn: parent
                                text: qsTr("✓ Active wallpaper")
                                color: "white"
                                font.pixelSize: root.theme.fontSizeNormal
                            }
                        }
                        Shared.AppButton {
                            theme: root.theme
                            visible: !root.current
                            primary: true
                            radius: 18
                            iconText: root.current ? "" : ""
                            text: !root.hero ? qsTr("Open Library") : root.pendingKey === root.hero.key ? qsTr("Applying…") : root.current ? qsTr("Active wallpaper") : qsTr("Set as wallpaper")
                            enabled: !root.hero || (!root.current && root.pendingKey !== root.hero.key)
                            onClicked: root.hero ? root.apply(root.hero) : root.browse()
                        }
                        Shared.AppButton {
                            visible: !!root.hero
                            theme: root.theme
                            radius: 18
                            iconText: ""
                            text: qsTr("Customize")
                            onClicked: if (root.hero) root.customize(root.hero)
                        }
                        Shared.AppButton {
                            visible: !!root.hero && (root.nativeCurrent || !!root.hero.animatedPreview)
                            theme: root.theme
                            radius: 18
                            iconText: root.previewPlaying ? "" : ""
                            text: root.previewPlaying ? qsTr("Pause preview") : qsTr("Play preview")
                            onClicked: root.previewPlaying = !root.previewPlaying
                        }
                    }
                }
                IconButton {
                    anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                    theme: root.theme
                    visible: root.featured.length > 1
                    iconText: ""
                    tip: qsTr("Previous wallpaper")
                    foregroundColor: "white"
                    mutedForegroundColor: "white"
                    onClicked: root.choose(-1)
                }
                IconButton {
                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    theme: root.theme
                    visible: root.featured.length > 1
                    iconText: ""
                    tip: qsTr("Next wallpaper")
                    foregroundColor: "white"
                    mutedForegroundColor: "white"
                    onClicked: root.choose(1)
                }
                Shared.AppDots {
                    objectName: "wallpaperFeaturedDots"
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 18 }
                    theme: root.theme
                    count: root.featured.length
                    labels: root.featured.map(item => item.name || qsTr("Wallpaper"))
                    currentIndex: root.featured.findIndex(item => item.key === root.heroKey)
                    onActivated: index => {
                        const item = root.featured[index]
                        if (!item) return
                        root.requestHero(item.key)
                    }
                }
            }

            Repeater {
                model: [
                    {title:qsTr("Recently used"), items:root.recent.slice(0, 4)},
                    {title:qsTr("Your library"),items:root.browseItems}
                ]
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: 25
                    Layout.rightMargin: 25
                    visible: modelData.items.length > 0
                    spacing: 11
                    RowLayout {
                        Layout.fillWidth: true
                        Shared.TitleText {
                            Layout.fillWidth: true
                            text: modelData.title
                            color: root.theme.textPrimary
                            font.pixelSize: root.theme.fontSizeSubtitle
                        }
                        Shared.AppButton {
                            theme: root.theme
                            flat: true
                            text: qsTr("View library")
                            iconText: ""
                            onClicked: root.browse()
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Repeater {
                            model: modelData.items
                            delegate: WallpaperTile {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.preferredHeight: Math.round(width * 9/16) + 30
                                theme: root.theme
                                item: modelData
                                current: root.currentKeys.includes(item.key)
                                applying: root.pendingKey === item.key && !current
                                onActivated: root.customize(item)
                                onPropertiesRequested: root.customize(item)
                                onContextRequested: (x,y) => root.contextRequested(item,x,y)
                            }
                        }
                        Repeater {
                            model: Math.max(0, 4 - modelData.items.length)
                            delegate: Item { Layout.fillWidth: true; Layout.preferredWidth: 1 }
                        }
                    }
                }
            }
            Item { Layout.preferredHeight: 12 }
        }
    }
}
