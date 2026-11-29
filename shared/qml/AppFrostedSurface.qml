import QtQuick

// In-window counterpart to ShellCard's compositor-backed material.
// Multiple surfaces can sample one small, shared ShaderEffectSource.
Item {
    id: root
    property Item backdrop: null
    property size backdropSize: Qt.size(1, 1)
    property point sampleOrigin: Qt.point(0, 0)
    property real radius: height / 2
    property real blurRadius: 18
    property ShellMaterialTheme material: ownMaterial
    property bool blurEnabled: true
    readonly property bool hasBlur: blurEnabled && !!backdrop
        && backdropSize.width > 0 && backdropSize.height > 0
        && GraphicsInfo.api !== GraphicsInfo.Software

    ShellMaterialTheme { id: ownMaterial }

    Loader {
        anchors.fill: parent
        active: root.hasBlur
        sourceComponent: ShaderEffect {
            property variant source: root.backdrop
            property vector2d extent: Qt.vector2d(width, height)
            property real cornerRadius: root.radius
            property vector4d sampleRect: Qt.vector4d(
                root.sampleOrigin.x / root.backdropSize.width,
                root.sampleOrigin.y / root.backdropSize.height,
                width / root.backdropSize.width, height / root.backdropSize.height)
            property vector2d blurStep: Qt.vector2d(
                root.blurRadius / root.backdropSize.width,
                root.blurRadius / root.backdropSize.height)
            fragmentShader: "qrc:/shaders/frosted_surface.frag.qsb"
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        // Keep the same hue and hairline as shell menus. Cap the opaque
        // default shell wash so the internal backdrop remains visible.
        color: {
            const c = root.material.background
            return root.hasBlur
                ? Qt.rgba(c.r, c.g, c.b, Math.min(0.36, Math.max(0.16, c.a)))
                : root.material.background
        }
        border.width: 1
        border.color: root.material.border
    }
}
