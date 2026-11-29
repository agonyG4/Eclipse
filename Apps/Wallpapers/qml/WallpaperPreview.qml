import QtQuick
import QtQuick.Window

// Direct texture sampling: no layer, mask FBO or per-tile intermediate texture.
Item {
    id: root
    property url source: ""
    property bool animated: false
    property bool animate: false
    property real radius: 9
    property int maximumPixelWidth: 1024
    // Fixed decode class per presentation role, independent of live geometry.
    property int previewLogicalWidth: 320
    readonly property bool activePreview: visible && !!Window.window
        && Window.window.visibility !== Window.Minimized
    readonly property bool shadersAvailable: GraphicsInfo.api !== GraphicsInfo.Software
    // The decode class only changes with DPR or an explicit quality change.
    // Resizing a tile only changes the shader geometry.
    readonly property int pixelWidth: Math.max(32, Math.min(maximumPixelWidth,
        Math.ceil(previewLogicalWidth * Screen.devicePixelRatio / 32) * 32))
    readonly property size decodeSize: Qt.size(pixelWidth, Math.max(1, Math.ceil(pixelWidth * 9 / 16)))
    // AnimatedImage forwards sourceSize to QMovie as an exact scaled size,
    // unlike Image, which preserves the aspect ratio when decoding. Derive
    // the movie size from the decoded still, not the 16:9 tile dimensions.
    readonly property size movieDecodeSize: movieSpec ? movieSpec.size : Qt.size(0, 0)
    readonly property bool movieReady: !!movie.item && movie.item.status === AnimatedImage.Ready
    readonly property var displayImage: movieReady ? movie.item : still
    readonly property bool ready: !!displayImage && displayImage.status === Image.Ready
    // A ready decoder can still belong to the preceding source while its
    // deferred reconciliation is pending. Never admit it for a crossfade.
    readonly property bool movieReadyForSource: movieReady && !!movieSpec
        && movieSpec.url === source.toString()
    readonly property bool readyForSource: ready && (movieReady
        ? movieReadyForSource : still.source.toString() === source.toString())

    readonly property bool animationRequested: movieSpec !== null
    property var movieSpec: null

    function wantsMovie() {
        return activePreview && animated && animate && source.toString() !== ""
    }
    // Reconcile outside image/QMovie signal delivery. Changing a movie's
    // sourceSize or destroying it from its own callbacks can reenter Qt.
    function updateAnimation() {
        if (!wantsMovie()) {
            hoverDelay.stop()
            movieSpec = null
            return
        }
        if (movieSpec && movieSpec.url !== source.toString())
            movieSpec = null
        if (!movieSpec && !hoverDelay.running && still.status === Image.Ready)
            hoverDelay.start()
    }
    function scheduleAnimation() { reconcileTimer.restart() }
    // Object-owned timer is cancelled automatically when a page or tile is destroyed.
    Timer { id: reconcileTimer; interval: 0; onTriggered: root.updateAnimation() }
    onActivePreviewChanged: scheduleAnimation()
    onAnimateChanged: scheduleAnimation()
    onAnimatedChanged: scheduleAnimation()
    onSourceChanged: {
        hoverDelay.stop()
        scheduleAnimation()
    }
    Component.onCompleted: scheduleAnimation()

    Timer {
        id: hoverDelay
        interval: 150
        onTriggered: {
            if (!root.wantsMovie() || root.movieSpec || still.status !== Image.Ready) return
            const w = still.implicitWidth, h = still.implicitHeight
            if (w <= 0 || h <= 0) return
            const scale = Math.min(1, root.maximumPixelWidth / Math.max(w, h))
            root.movieSpec = {url: root.source.toString(),
                              size: Qt.size(Math.max(1, Math.round(w * scale)),
                                            Math.max(1, Math.round(h * scale)))}
        }
    }
    Image {
        id: still
        anchors.fill: parent
        source: root.activePreview ? root.source : ""
        sourceSize: root.decodeSize
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        // Qt can reuse a poster when the GridView recycles a row. There is
        // only one stable size per role; never cache GIF frames.
        cache: true
        retainWhileLoading: true
        smooth: true
        visible: !root.shadersAvailable && !root.movieReady
        onStatusChanged: root.scheduleAnimation()
    }
    Loader {
        id: movie
        anchors.fill: parent
        active: root.movieSpec !== null
        sourceComponent: AnimatedImage {
            // Set the immutable decoder size before opening the movie. Do not
            // bind either property to a changing image, frame or geometry.
            Component.onCompleted: {
                const spec = root.movieSpec
                if (!spec) return
                sourceSize = spec.size
                source = spec.url
            }
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
            smooth: true
            playing: root.wantsMovie()
            visible: !root.shadersAvailable && status === AnimatedImage.Ready
        }
    }
    Loader {
        anchors.fill: parent
        active: root.shadersAvailable && root.ready && root.activePreview
        sourceComponent: ShaderEffect {
            property variant source: root.displayImage
            property real radius: root.radius
            property vector2d extent: Qt.vector2d(width, height)
            property vector2d cropScale: {
                const image = root.displayImage
                if (!image) return Qt.vector2d(1,1)
                return Qt.vector2d(Math.min(1, width / Math.max(1,image.paintedWidth)),
                                   Math.min(1, height / Math.max(1,image.paintedHeight)))
            }
            // qt_SubRect_source allows direct sampling of an atlas subrect
            // while qt_TexCoord0 stays in local [0,1] coordinates.
            supportsAtlasTextures: false
            blending: true
            fragmentShader: "qrc:/astrea/wallpapers/rounded_preview.frag.qsb"
        }
    }
}
