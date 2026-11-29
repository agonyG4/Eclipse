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
        tryCompare(preview, "ready", true)
    }

    function test_animation_lifetime() {
        verify(!preview.animationRequested)
        verify(!preview.movieReady)
        preview.animate = true
        tryCompare(preview, "movieReady", true)
        verify(preview.displayImage.cache === false)
        preview.animate = false
        tryCompare(preview, "movieReady", false)
        verify(!preview.animationRequested)
        verify(preview.ready)
    }

    function test_hidden_preview_releases_images() {
        preview.animate = true
        tryCompare(preview, "movieReady", true)
        preview.visible = false
        tryCompare(preview, "movieReady", false)
        tryCompare(preview, "ready", false)
        verify(!preview.animationRequested)
    }

    function test_decode_size_bounded() {
        const original = preview.maximumPixelWidth
        preview.maximumPixelWidth = 128
        compare(preview.decodeSize.width, 128)
        compare(preview.decodeSize.height, 72)
        preview.maximumPixelWidth = original
    }
}
