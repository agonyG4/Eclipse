import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Astrea.Shared as Shared

Item {
    id: root
    objectName: "dock-trash"
    required property QtObject controller
    required property string label
    required property bool pointerTarget
    required property bool lightMaterial
    required property var animationDuration

    readonly property string hoverKey: "trash"
    readonly property Item tile: trashCard
    readonly property bool dropHovered: trashDrop.dropAcceptable
    property real magnificationScale: 1.0
    property real visualOffsetX: 0
    property real visualOffsetY: 0
    readonly property real pressStrength: root.controller.pressEffectStrength / 100
    property real pressAmount: trashTap.pressed
        && root.controller.pressEffect === "darken" ? 1 : 0
    property real pressScale: trashTap.pressed && (root.controller.pressEffect === "shrink"
        || root.controller.pressEffect === "frosted") ? 1 - pressStrength / 3 : 1.0
    property real dropScale: dropHovered ? 1.12 : 1.0
    readonly property real visualScale: magnificationScale * dropScale

    signal menuRequested(var eventPoint)

    z: magnificationScale
    transform: Translate {
        x: root.visualOffsetX
        y: root.visualOffsetY
    }

    Behavior on pressAmount {
        NumberAnimation {
            duration: root.animationDuration(trashTap.pressed ? 90 : 200)
            easing: Shared.Motion.curve("curves.outCubic")
        }
    }
    Behavior on pressScale {
        NumberAnimation {
            duration: root.animationDuration(trashTap.pressed ? 90 : 200)
            easing: Shared.Motion.curve("curves.outCubic")
        }
    }
    Behavior on dropScale {
        NumberAnimation {
            duration: root.animationDuration(140)
            easing: Shared.Motion.curve("curves.outCubic")
        }
    }
    Behavior on visualOffsetX {
        NumberAnimation {
            duration: root.animationDuration(110)
            easing: Shared.Motion.curve("curves.outCubic")
        }
    }
    Behavior on visualOffsetY {
        NumberAnimation {
            duration: root.animationDuration(110)
            easing: Shared.Motion.curve("curves.outCubic")
        }
    }
    Behavior on magnificationScale {
        NumberAnimation {
            duration: root.animationDuration(110)
            easing: Shared.Motion.curve("curves.outCubic")
        }
    }

    // Hover plate, as behind an app icon.
    Rectangle {
        objectName: "dock-trash-plate"
        readonly property real inset: Math.round(root.controller.iconSize * 0.08)
        readonly property real shade: root.lightMaterial ? 0 : 1
        property real alpha: root.dropHovered ? 0.28
            : (root.controller.hoverIndicator === "plate" && root.pointerTarget
               ? root.controller.hoverIndicatorStrength / 100 : 0)
        x: trashCard.x - inset
        y: trashCard.y - inset
        width: trashCard.width + inset * 2
        height: trashCard.height + inset * 2
        scale: trashCard.scale
        transformOrigin: trashCard.transformOrigin
        radius: 10 + inset
        color: Qt.rgba(shade, shade, shade, alpha)
        border.width: 1
        border.color: Qt.rgba(shade, shade, shade, alpha * 0.8)
        visible: alpha > 0.001
        Behavior on alpha {
            NumberAnimation {
                duration: root.animationDuration(120)
                easing: Shared.Motion.curve("curves.outCubic")
            }
        }
    }

    Item {
        id: trashCard
        objectName: "dock-trash-card"
        anchors.centerIn: parent
        width: root.controller.iconSize
        height: root.controller.iconSize
        scale: root.visualScale * root.pressScale
        transformOrigin: !root.controller.vertical ? Item.Bottom
                         : root.controller.position === "left" ? Item.Left : Item.Right

        Shared.AstreaAppIcon {
            objectName: "dock-trash-icon"
            anchors.fill: parent
            iconName: root.controller.trashEmpty ? "user-trash" : "user-trash-full"
            appName: root.label
            appTileVariant: ""
            retainWhileLoading: true
            iconSize: root.controller.iconSize
            maximumPresentationScale: Math.max(1, root.controller.magnificationScale)
            iconRadius: 10
            fallbackRadius: 10
            layer.enabled: root.pressAmount > 0.001
            layer.textureSize: Qt.size(
                Math.ceil(width * Math.max(1, trashCard.scale) * Screen.devicePixelRatio),
                Math.ceil(height * Math.max(1, trashCard.scale) * Screen.devicePixelRatio))
            layer.smooth: true
            layer.effect: MultiEffect {
                brightness: -root.pressStrength * root.pressAmount
            }
        }

        TapHandler {
            id: trashTap
            acceptedButtons: Qt.LeftButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: root.controller.openTrash()
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: function(eventPoint) { root.menuRequested(eventPoint) }
        }

        // Files dropped from the file manager or any other app move
        // to the trash; the tile lights up while a valid drag is over it.
        DropArea {
            id: trashDrop
            objectName: "dock-trash-drop"
            anchors.fill: parent
            property bool dropAcceptable: false
            onEntered: function(drag) {
                dropAcceptable = drag.hasUrls
                drag.accepted = drag.hasUrls
            }
            onExited: dropAcceptable = false
            onDropped: function(drop) {
                dropAcceptable = false
                if (!drop.hasUrls)
                    return
                var urls = []
                for (var index = 0; index < drop.urls.length; ++index)
                    urls.push(String(drop.urls[index]))
                drop.accept(Qt.MoveAction)
                root.controller.moveUrlsToTrash(urls)
            }
        }
    }
}
