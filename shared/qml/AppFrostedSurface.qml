import QtQuick

// In-window counterpart to ShellCard's compositor-backed material.
// Multiple surfaces sample one shared, prefiltered AppBackdropBlur texture.
Item {
    id: root
    property Item backdrop: null
    property size backdropSize: Qt.size(1, 1)
    property point sampleOrigin: Qt.point(0, 0)
    property real radius: Math.min(material.pillRadius, height / 2)
    property ShellMaterialTheme material: ownMaterial
    property bool blurEnabled: true
    readonly property bool hasBlur: blurEnabled && material.backdropBlurEnabled && !!backdrop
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
            property real saturation: root.material.blurSaturation
            property real noiseAmount: root.material.blurNoise
            fragmentShader: "qrc:/shaders/frosted_surface.frag.qsb"
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: root.material.background
        border.width: root.material.borderWidth
        border.color: root.material.border
    }
}
