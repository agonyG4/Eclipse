import QtQuick
import QtQuick.Window

// One shared, separable Gaussian backdrop for any number of material surfaces.
// The theme controls sigma. Sampling density is a renderer implementation detail.
Item {
    id: root
    property Item sourceItem: null
    property rect sourceRect: Qt.rect(0, 0, 0, 0)
    property ShellMaterialTheme material: ownMaterial
    ShellMaterialTheme { id: ownMaterial }
    // Standalone callers inherit the global material without wiring each knob.
    property real sigma: material.blurSigma / pixelRatio // logical pixels
    property bool live: true
    readonly property bool active: !!sourceItem && sigma > 0
        && sourceRect.width > 0 && sourceRect.height > 0
        && GraphicsInfo.api !== GraphicsInfo.Software
    readonly property Item texture: pipeline.item ? pipeline.item.texture : null
    // Full resolution for weak blur. Reduce only for wide kernels, keeping
    // the texel-space Gaussian within the shader's 16-texel support.
    readonly property real pixelRatio: Math.max(1, Screen.devicePixelRatio)
    readonly property real reduction: Math.pow(2, Math.max(0, Math.ceil(Math.log2(Math.max(1, sigma * pixelRatio / 5)))))
    readonly property size textureSize: Qt.size(
        Math.max(1, Math.ceil(sourceRect.width * pixelRatio / reduction)),
        Math.max(1, Math.ceil(sourceRect.height * pixelRatio / reduction)))

    Loader {
        id: pipeline
        active: root.active
        sourceComponent: Item {
            width: root.textureSize.width
            height: root.textureSize.height
            readonly property alias texture: result
            ShaderEffectSource {
                id: inputTexture
                visible: false
                sourceItem: root.sourceItem
                sourceRect: root.sourceRect
                textureSize: root.textureSize
                live: root.live
                hideSource: false
                smooth: true
            }
            ShaderEffect {
                id: horizontal
                anchors.fill: parent
                property variant source: inputTexture
                property vector2d direction: Qt.vector2d(1 / width, 0)
                property real sigma: root.sigma * width / root.sourceRect.width
                fragmentShader: "qrc:/shaders/backdrop_gaussian.frag.qsb"
            }
            ShaderEffectSource {
                id: horizontalTexture
                visible: false
                sourceItem: horizontal
                textureSize: root.textureSize
                hideSource: true
                live: root.live
                smooth: true
            }
            ShaderEffect {
                id: vertical
                anchors.fill: parent
                property variant source: horizontalTexture
                property vector2d direction: Qt.vector2d(0, 1 / height)
                property real sigma: root.sigma * height / root.sourceRect.height
                fragmentShader: "qrc:/shaders/backdrop_gaussian.frag.qsb"
            }
            ShaderEffectSource {
                id: result
                visible: false
                sourceItem: vertical
                textureSize: root.textureSize
                hideSource: true
                live: root.live
                smooth: true
            }
        }
    }
}
