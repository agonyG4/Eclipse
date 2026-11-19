import QtQuick
import QtQuick.Window

Window {
    id: root

    color: "#10131a"
    visible: false
    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus
        | (desktopInteraction ? 0 : Qt.WindowTransparentForInput)

    // Set by the shell: receives presentDesktop(x, y, outputKey) for
    // right-clicks on the bare desktop. Null keeps the wallpaper input-transparent.
    property var desktopInteraction: null
    property string outputKey: ""

    property string wallpaperSource: ""
    property string wallpaperFit: "cover"
    property string pendingSource: ""
    property int pendingGeneration: -1
    property int activeSlot: 0
    property int outputWidth: 1
    property int outputHeight: 1
    property int wallpaperGeneration: 0
    property bool debugEnabled: false
    property int loadStartCount: 0
    property int loadReadyCount: 0
    property int loadErrorCount: 0
    property int promotionCount: 0
    property int visibleGeneration: -1
    readonly property int frontSlotGeneration: front.requestedGeneration
    readonly property int backSlotGeneration: back.requestedGeneration
    // Decode scaled fits at the output's pixel size instead of the file's: a
    // 4K wallpaper on a 1080p head otherwise costs 32 MiB of RAM for the
    // decoded image plus the same again as a GPU texture. Pad and Tile show
    // the image at its native pixel size, so they keep the full decode.
    readonly property bool scaledFit: wallpaperFit !== "center" && wallpaperFit !== "tile"
    readonly property real decodeScale: Math.max(1, Screen.devicePixelRatio)
    readonly property size decodeSize: scaledFit
        ? Qt.size(Math.ceil(outputWidth * decodeScale), Math.ceil(outputHeight * decodeScale))
        : Qt.size(-1, -1)

    function fillModeFor(fit) {
        switch (fit) {
        case "contain": return Image.PreserveAspectFit
        case "stretch": return Image.Stretch
        case "center": return Image.Pad
        case "tile": return Image.Tile
        default: return Image.PreserveAspectCrop
        }
    }

    function rendererSource(source, generation) {
        if (source.length === 0)
            return ""
        var separator = source.indexOf("?") >= 0 ? "&" : "?"
        return source + separator + "astreaGeneration=" + generation
    }

    function beginLoad() {
        if (wallpaperSource.length === 0)
            return
        pendingSource = wallpaperSource
        pendingGeneration = wallpaperGeneration
        var slot = activeSlot === 0 ? back : front
        if (slot.status === Image.Loading)
            return
        slot.requestedSource = wallpaperSource
        slot.requestedGeneration = wallpaperGeneration
        slot.source = root.rendererSource(wallpaperSource, wallpaperGeneration)
        loadStartCount += 1
    }

    function completeLoad(slot, slotIndex) {
        loadReadyCount += 1
        if (slot.requestedSource !== wallpaperSource
                || slot.requestedGeneration !== wallpaperGeneration) {
            beginLoad()
            return
        }
        activeSlot = slotIndex
        releaseSlot(slotIndex === 0 ? back : front)
        visibleGeneration = slot.requestedGeneration
        promotionCount += 1
        pendingSource = ""
        pendingGeneration = -1
    }

    // The hidden slot only matters while a new image loads into it; once the
    // other slot is promoted, drop its decoded image and texture.
    function releaseSlot(slot) {
        if (slot.status === Image.Loading)
            return
        slot.source = ""
        slot.requestedSource = ""
        slot.requestedGeneration = -1
    }

    function failedLoad(slot) {
        loadErrorCount += 1
        if (slot.requestedSource !== wallpaperSource
                || slot.requestedGeneration !== wallpaperGeneration)
            beginLoad()
    }

    onWallpaperSourceChanged: beginLoad()
    onWallpaperGenerationChanged: beginLoad()

    Image {
        id: front
        objectName: "front"
        anchors.fill: parent
        asynchronous: true
        // Every load carries a unique generation query, so the pixmap cache
        // can never hit; it would only keep released images resident.
        cache: false
        sourceSize: root.decodeSize
        property string requestedSource: ""
        property int requestedGeneration: -1
        fillMode: root.fillModeFor(root.wallpaperFit)
        visible: root.activeSlot === 0

        onStatusChanged: {
            if (status === Image.Ready)
                root.completeLoad(front, 0)
            else if (status === Image.Error)
                root.failedLoad(front)
        }
    }

    Image {
        id: back
        objectName: "back"
        anchors.fill: parent
        asynchronous: true
        // Every load carries a unique generation query, so the pixmap cache
        // can never hit; it would only keep released images resident.
        cache: false
        sourceSize: root.decodeSize
        property string requestedSource: ""
        property int requestedGeneration: -1
        fillMode: root.fillModeFor(root.wallpaperFit)
        visible: root.activeSlot === 1

        onStatusChanged: {
            if (status === Image.Ready)
                root.completeLoad(back, 1)
            else if (status === Image.Error)
                root.failedLoad(back)
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.desktopInteraction !== null
        acceptedButtons: Qt.RightButton
        onPressed: function(mouse) {
            if (mouse.button !== Qt.RightButton || !root.desktopInteraction)
                return
            root.desktopInteraction.presentDesktop(Math.round(mouse.x), Math.round(mouse.y),
                                                   root.outputKey)
            mouse.accepted = true
        }
    }

    Component.onCompleted: beginLoad()
}
