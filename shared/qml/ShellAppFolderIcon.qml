import QtQuick

// A Launchpad-style folder: a rounded glass tile with its apps' icons, 2x2
// for up to four apps and 3x3 (the first nine) beyond. apps holds launcher app records ({name, icon}).
Rectangle {
    id: root

    property var apps: []
    property real size: 60
    // Highlight while an app is held over the folder (about to drop in).
    property bool targeted: false

    width: size
    height: size
    radius: Math.round(size * 0.22)
    color: Qt.rgba(1, 1, 1, targeted ? 0.32 : 0.22)
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, targeted ? 0.45 : 0.22)
    scale: targeted ? 1.12 : 1
    Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
    Behavior on color { ColorAnimation { duration: 160 } }

    readonly property int columns: (apps || []).length <= 4 ? 2 : 3
    readonly property real pad: size * (columns === 2 ? 0.14 : 0.12)
    readonly property real gap: size * (columns === 2 ? 0.08 : 0.05)
    readonly property real mini: (size - 2 * pad - (columns - 1) * gap) / columns

    Repeater {
        model: (root.apps || []).slice(0, root.columns * root.columns)
        delegate: ShellAppEntryIcon {
            required property var modelData
            required property int index
            x: root.pad + (index % root.columns) * (root.mini + root.gap)
            y: root.pad + Math.floor(index / root.columns) * (root.mini + root.gap)
            app: modelData
            size: root.mini
        }
    }
}
