import QtQuick
import QtQuick.Effects

// A circular avatar with a person glyph while the image is unavailable.
Item {
    id: root
    property string source: ""
    property real size: 32
    property color plateColor: Qt.rgba(1, 1, 1, 0.12)
    property color glyphColor: "white"

    width: size
    height: size

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: root.plateColor
        visible: avatar.status !== Image.Ready
        ShellActionGlyph {
            anchors.centerIn: parent
            name: "user"
            size: root.size * 0.56
            color: root.glyphColor
        }
    }

    Image {
        id: avatar
        anchors.fill: parent
        source: root.source
        sourceSize: Qt.size(root.size * 2, root.size * 2)
        fillMode: Image.PreserveAspectCrop
        visible: false
        smooth: true
    }

    Rectangle {
        id: mask
        anchors.fill: parent
        radius: width / 2
        visible: false
        layer.enabled: true
    }

    MultiEffect {
        anchors.fill: parent
        visible: avatar.status === Image.Ready
        source: avatar
        maskEnabled: true
        maskSource: mask
    }
}
