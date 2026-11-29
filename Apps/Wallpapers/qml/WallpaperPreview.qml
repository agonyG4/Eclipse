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
    property int previewLogicalWidth: Math.ceil(width)
    readonly property bool activePreview: visible && !!Window.window
        && Window.window.visibility !== Window.Minimized
    readonly property bool shadersAvailable: GraphicsInfo.api !== GraphicsInfo.Software
    // Bucket requested sizes to avoid decoding on every one-pixel resize.
    // Resolution follows the output DPR, including fractional scaling.
    readonly property int pixelWidth: Math.max(32, Math.min(maximumPixelWidth,
        Math.ceil(previewLogicalWidth * Screen.devicePixelRatio / 32) * 32))
    readonly property size decodeSize: Qt.size(pixelWidth, Math.max(1, Math.ceil(pixelWidth * 9 / 16)))
    // AnimatedImage forwards sourceSize to QMovie as an exact scaled size,
    // unlike Image, which preserves the aspect ratio when decoding. Derive
    // the movie size from the decoded still, not the 16:9 tile dimensions.
    readonly property size movieDecodeSize: {
        const w = still.implicitWidth
        const h = still.implicitHeight
        if (still.status !== Image.Ready || w <= 0 || h <= 0) return Qt.size(0, 0)
        const scale = Math.min(1, maximumPixelWidth / Math.max(w, h))
        return Qt.size(Math.max(1, Math.round(w * scale)), Math.max(1, Math.round(h * scale)))
    }
    readonly property bool movieReady: !!movie.item && movie.item.status === AnimatedImage.Ready
    readonly property var displayImage: movieReady ? movie.item : still
    readonly property bool ready: !!displayImage && displayImage.status === Image.Ready
    property bool animationRequested: false
    function updateAnimation() {
        if (!activePreview || !animated || !animate || !source.toString()) {
            hoverDelay.stop()
            animationRequested = false
        } else if (!animationRequested && !hoverDelay.running) {
            hoverDelay.start()
        }
    }
    onActivePreviewChanged: updateAnimation()
    onAnimateChanged: updateAnimation()
    onAnimatedChanged: updateAnimation()
    onSourceChanged: {
        animationRequested = false
        hoverDelay.stop()
        updateAnimation()
    }
    Component.onCompleted: updateAnimation()

    Timer {
        id: hoverDelay
        interval: 150
        onTriggered: root.animationRequested = root.activePreview && root.animated && root.animate
    }
    Image {
        id: still
        anchors.fill: parent
        source: root.activePreview ? root.source : ""
        sourceSize: root.decodeSize
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: false
        smooth: true
        visible: !root.shadersAvailable && !root.movieReady
    }
    Loader {
        id: movie
        anchors.fill: parent
        active: root.animationRequested && root.activePreview && still.status === Image.Ready
        sourceComponent: AnimatedImage {
            source: root.source
            sourceSize: root.movieDecodeSize
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
            smooth: true
            playing: root.activePreview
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
