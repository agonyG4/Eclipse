import QtQuick
import QtTest
import "../qml" as Wallpapers

TestCase {
    name: "WallpaperPreview"
    when: windowShown
    visible: true
    width: 400
    height: 300

    Wallpapers.WallpaperPreview {
        id: preview
        width: 240
        height: 135
        source: Qt.resolvedUrl("fixtures/preview.gif")
        animated: true
    }

    function init() {
        preview.visible = true
        preview.animate = false
        tryCompare(preview, "movieReady", false)
        preview.source = Qt.resolvedUrl("fixtures/preview.gif")
        tryCompare(preview, "ready", true)
    }

    function test_animation_lifetime() {
        tryCompare(preview, "animationRequested", false)
        verify(!preview.movieReady)
        preview.animate = true
        tryCompare(preview, "movieReady", true)
        verify(preview.displayImage.cache === false)
        preview.animate = false
        tryCompare(preview, "movieReady", false)
        verify(!preview.animationRequested)
        verify(preview.ready)
    }

    function test_ready_decoder_belongs_to_current_source() {
        preview.animate = true
        tryCompare(preview, "movieReadyForSource", true)
        preview.source = Qt.resolvedUrl("fixtures/wide.gif")
        verify(!preview.movieReadyForSource)
        tryCompare(preview, "movieReadyForSource", true)
        verify(preview.readyForSource)
        compare(preview.movieSpec.url, preview.source.toString())
    }

    function test_hidden_preview_releases_images() {
        preview.animate = true
        tryCompare(preview, "movieReady", true)
        preview.visible = false
        tryCompare(preview, "movieReady", false)
        tryCompare(preview, "ready", false)
        verify(!preview.animationRequested)
    }

    function test_movie_preserves_source_aspect() {
        const cases = [["square", 1], ["wide", 2], ["tall", 0.5]]
        for (const entry of cases) {
            preview.animate = false
            tryCompare(preview, "movieReady", false)
            preview.source = Qt.resolvedUrl("fixtures/" + entry[0] + ".gif")
            tryCompare(preview, "ready", true)
            tryVerify(() => Math.abs(preview.displayImage.paintedWidth / preview.displayImage.paintedHeight - entry[1]) < 0.02)
            const stillRatio = preview.displayImage.paintedWidth / preview.displayImage.paintedHeight
            verify(Math.abs(stillRatio - entry[1]) < 0.02)
            preview.animate = true
            tryCompare(preview, "movieReady", true)
            const movieRatio = preview.displayImage.paintedWidth / preview.displayImage.paintedHeight
            verify(Math.abs(movieRatio - stillRatio) < 0.02, entry[0] + " stretched")
            verify(preview.movieDecodeSize.width <= preview.maximumPixelWidth)
            verify(preview.movieDecodeSize.height <= preview.maximumPixelWidth)
        }
    }

    function test_resize_keeps_same_poster_and_movie() {
        preview.source = Qt.resolvedUrl("fixtures/square.gif")
        tryCompare(preview, "ready", true)
        const poster = preview.displayImage
        const size = preview.decodeSize
        let changes = 0
        const changed = () => ++changes
        poster.statusChanged.connect(changed)
        preview.animate = true
        tryCompare(preview, "movieReady", true)
        const movie = preview.displayImage
        const movieSize = movie.sourceSize
        const spec = preview.movieSpec
        for (let i = 0; i < 150; ++i) {
            preview.width = 180 + (i * 37) % 320
            preview.height = Math.round(preview.width * 9 / 16)
            wait(5)
            compare(preview.decodeSize, size)
            compare(preview.displayImage, movie)
            compare(movie.sourceSize, movieSize)
            compare(preview.movieSpec, spec)
            verify(preview.movieReady)
        }
        compare(changes, 0)
        poster.statusChanged.disconnect(changed)
        preview.animate = false
        tryCompare(preview, "movieReady", false)
        compare(preview.displayImage, poster)
        preview.width = 240
        preview.height = 135
    }

    function test_decode_size_bounded() {
        const original = preview.maximumPixelWidth
        preview.maximumPixelWidth = 128
        compare(preview.decodeSize.width, 128)
        compare(preview.decodeSize.height, 72)
        preview.maximumPixelWidth = original
    }
}
