import QtQuick
import QtQuick.Effects
import Astrea.Shared as Shared

// The visual of a minimized window in the Dock, after macOS: just the
// window scaled into the icon square, badged with its app icon. No frame,
// shadow or extra rounding around the window image.
//
// Sample the capture directly at the tile's physical size, using the same
// linear filtering as the Genie. The badge follows the usual app icon path.
Item {
    id: root

    property url source
    // Pixel size of the captured window image; sets the tile's aspect.
    property size sourceSize: Qt.size(0, 0)
    property string iconName: ""
    property string iconPath: ""
    property string appName: ""
    property real maximumPresentationScale: 1
    property bool pressed: false
    // The current magnification scale (kept for callers).
    property real presentationScale: 1
    // Pop of the app badge when the tile arrives; 1 at rest.
    property real badgePopScale: 1
    readonly property bool imageReady: windowImage.ready
    readonly property real fitScale: sourceSize.width > 0 && sourceSize.height > 0
        ? Math.min(width / sourceSize.width, height / sourceSize.height) : 0
    readonly property real paintedWidth: Math.round(sourceSize.width * fitScale)
    readonly property real paintedHeight: Math.round(sourceSize.height * fitScale)
    // As on macOS the tile is the window itself shrunk into the slot, so its
    // corners are the window's own radius at that scale (about a pixel), not
    // an icon-style rounding; the Genie lands on the same shape.
    readonly property int cornerRadius: Math.max(1, Math.round(Math.min(paintedWidth, paintedHeight) * 0.02))

    Shared.AstreaAppIcon {
        id: windowImage
        objectName: root.objectName.length > 0 ? root.objectName + "-image" : ""
        anchors.centerIn: parent
        width: Math.max(1, root.paintedWidth)
        height: Math.max(1, root.paintedHeight)
        iconUrl: root.fitScale > 0 ? String(root.source) : ""
        sourceSize: root.sourceSize
        mipmap: false
        iconRadius: root.cornerRadius
        showFallbackText: false
        appearanceOverride: "default"
        // In-memory capture: swap synchronously so a refresh never flashes.
        asynchronous: false
        visible: root.imageReady
        opacity: root.pressed ? 0.72 : 1
        Behavior on opacity { NumberAnimation { duration: Shared.Motion.duration("dock.dockMinimizedWindowTile.ms90Linear"); easing: Shared.Motion.curve("dock.dockMinimizedWindowTile.ms90Linear") } }
    }

    Shared.AstreaAppIcon {
        anchors.centerIn: parent
        width: parent.width * 0.78
        height: width
        iconName: root.iconName
        iconPath: root.iconPath
        appName: root.appName
        iconSize: width
        maximumPresentationScale: root.maximumPresentationScale
        iconRadius: 10
        fallbackRadius: 10
        opacity: 0.85
        visible: !root.imageReady
    }

    RectangularShadow {
        anchors.fill: badge
        visible: badge.visible
        radius: badge.iconRadius
        scale: root.badgePopScale
        blur: 4
        offset.y: 1
        color: Qt.rgba(0, 0, 0, 0.4)
    }

    Shared.AstreaAppIcon {
        id: badge
        objectName: root.objectName.length > 0 ? root.objectName + "-badge" : ""
        width: Math.round(root.width * 0.36)
        height: width
        x: Math.round(root.width / 2 + root.paintedWidth / 2 - width * 0.78)
        y: Math.round(root.height / 2 + root.paintedHeight / 2 - height * 0.78)
        iconName: root.iconName
        iconPath: root.iconPath
        appName: root.appName
        iconSize: width
        maximumPresentationScale: root.maximumPresentationScale
        iconRadius: Math.round(width * 0.225)
        fallbackRadius: Math.round(width * 0.225)
        visible: root.imageReady
        scale: root.badgePopScale
    }
}
