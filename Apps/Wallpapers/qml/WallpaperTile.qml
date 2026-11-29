import QtQuick
import QtQuick.Effects
import Astrea.Shared as Shared

Item {
    id: root

    property var theme
    property var item: ({})
    property bool current: !!item.current
    property bool selected: false
    property bool applying: false
    Accessible.role: Accessible.Button
    Accessible.name: item.name || ""
    Accessible.description: applying ? qsTr("Applying wallpaper") : current ? qsTr("Active wallpaper") : selected ? qsTr("Selected wallpaper") : ""
    readonly property bool hovered: mouse.containsMouse
    signal activated()
    signal contextRequested(real x, real y)
    signal propertiesRequested()

    readonly property string badge: item.type === "scene" ? "Scene"
        : item.type === "video" ? "Video"
        : item.type === "web" ? "Web"
        : item.source === "engine" ? "Workshop" : ""

    Rectangle {
        id: frame
        width: parent.width
        height: Math.round(width * 9 / 16)
        radius: 10
        color: root.theme.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.05)
        border.width: root.current || root.selected ? 2 : 1
        border.color: root.current || root.selected ? root.theme.accent : root.theme.hairline
        scale: mouse.pressed ? 0.98 : root.hovered ? 1.015 : 1
        Behavior on scale { NumberAnimation { duration: root.theme.animationFast; easing.type: Easing.OutCubic } }

        Item {
            id: thumb
            anchors { fill: parent; margins: root.current || root.selected ? 2 : 1 }
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: maskShape
            }

            Image {
                anchors.fill: parent
                visible: !animated.visible
                source: root.item.preview || ""
                sourceSize: Qt.size(480, 270)
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: true
                smooth: true
            }
            // Animated previews play only while hovered, so a full grid
            // does not decode dozens of GIFs at once.
            AnimatedImage {
                id: animated
                anchors.fill: parent
                visible: !!root.item.animatedPreview && root.hovered && status === AnimatedImage.Ready
                source: root.item.animatedPreview && root.hovered ? root.item.preview : ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                playing: visible
            }
            Text {
                anchors.centerIn: parent
                visible: !root.item.preview
                text: root.item.source === "engine" ? "" : ""
                font.family: root.theme.iconFontFamily
                font.pixelSize: 30
                color: root.theme.textTertiary
            }
        }
        Rectangle {
            id: maskShape
            anchors.fill: thumb
            radius: frame.radius - 1
            visible: false
            layer.enabled: true
        }

        Rectangle {
            visible: root.badge !== ""
            anchors { left: parent.left; top: parent.top; margins: 8 }
            height: 20
            width: badgeText.implicitWidth + 14
            radius: 10
            color: Qt.rgba(0, 0, 0, 0.55)
            Text {
                id: badgeText
                anchors.centerIn: parent
                text: root.badge
                color: "white"
                font.pixelSize: root.theme.fontSizeTiny
                font.weight: root.theme.fontWeightMedium
            }
        }

        Shared.ShellCheckBadge {
            anchors { right: parent.right; top: parent.top; margins: 8 }
            theme: root.theme
            visible: !root.applying && (root.current || !!root.item.playingInGroup)
            checked: true
        }

        Rectangle {
            anchors { right: parent.right; top: parent.top; margins: 8 }
            visible: root.applying
            height: 24
            width: pendingText.implicitWidth + 16
            radius: 12
            color: Qt.rgba(0, 0, 0, 0.75)
            Text {
                id: pendingText
                anchors.centerIn: parent
                text: qsTr("Applying…")
                color: "white"
                font.pixelSize: root.theme.fontSizeTiny
            }
        }

        Rectangle {
            visible: !!root.item.missing
            anchors.fill: parent
            radius: parent.radius
            color: Qt.rgba(0, 0, 0, 0.55)
            Text {
                anchors.centerIn: parent
                text: "Unavailable"
                color: "white"
                font.pixelSize: root.theme.fontSizeSmall
            }
        }

        Rectangle {
            visible: root.hovered && root.item.source === "engine" && !root.item.missing
            anchors { right: parent.right; bottom: parent.bottom; margins: 8 }
            width: 28
            height: 28
            radius: 14
            color: gear.containsMouse ? Qt.rgba(0, 0, 0, 0.75) : Qt.rgba(0, 0, 0, 0.55)
            Text {
                anchors.centerIn: parent
                text: ""
                font.family: root.theme.iconFontFamily
                font.pixelSize: 13
                color: "white"
            }
            MouseArea {
                id: gear
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.propertiesRequested()
            }
            z: 2
        }
    }

    Text {
        anchors { top: frame.bottom; topMargin: 8; left: parent.left; right: parent.right; leftMargin: 2 }
        text: root.item.name || ""
        elide: Text.ElideRight
        color: root.current ? root.theme.textPrimary : root.theme.textSecondary
        font.pixelSize: root.theme.fontSizeNormal
        font.weight: root.current ? root.theme.fontWeightMedium : root.theme.fontWeightNormal
    }

    MouseArea {
        id: mouse
        anchors.fill: frame
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: event => {
            const scenePoint = mapToItem(null, event.x, event.y)
            if (event.button === Qt.RightButton)
                root.contextRequested(scenePoint.x, scenePoint.y)
            else if (!root.item.missing)
                root.activated()
        }
        onPressAndHold: event => {
            const scenePoint = mapToItem(null, event.x, event.y)
            root.contextRequested(scenePoint.x, scenePoint.y)
        }
    }
}
