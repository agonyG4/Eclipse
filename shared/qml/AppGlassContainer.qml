import QtQuick

// Two material capsules with a continuous signed-distance-field union.
// Geometry is separate from content/hit testing; the backdrop is shared.
Item {
    id: glass
    property rect firstRect: Qt.rect(0, 0, 0, 0)
    property rect secondRect: Qt.rect(0, 0, 0, 0)
    property real blendRadius: 0
    property real fusion: 0
    property ShellMaterialTheme material: ownMaterial
    property Item backdrop: null
    property size backdropSize: Qt.size(1, 1)
    property point sampleOrigin: Qt.point(0, 0)
    readonly property bool gpu: GraphicsInfo.api !== GraphicsInfo.Software
    readonly property bool hasBackdrop: gpu && material.backdropBlurEnabled && !!backdrop
        && backdropSize.width > 0 && backdropSize.height > 0

    ShellMaterialTheme { id: ownMaterial }

    // Qt requires a valid texture provider even if the shader skips sampling.
    // A static transparent texel avoids an offscreen pass in non-frosted views.
    Image {
        id: emptyTexture
        visible: false
        source: glass.gpu && !glass.hasBackdrop
            ? "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGNgYGBgAAAABQABpfZFQAAAAABJRU5ErkJggg==" : ""
        cache: true
    }

    ShaderEffect {
        anchors.fill: parent
        anchors.margins: -2
        visible: glass.gpu
        property variant source: glass.hasBackdrop ? glass.backdrop : emptyTexture
        property vector2d extent: Qt.vector2d(width, height)
        property vector4d capsuleA: Qt.vector4d(glass.firstRect.x + 2, glass.firstRect.y + 2,
                                                glass.firstRect.width, glass.firstRect.height)
        property vector4d capsuleB: Qt.vector4d(glass.secondRect.x + 2, glass.secondRect.y + 2,
                                                glass.secondRect.width, glass.secondRect.height)
        property real cornerRadius: glass.material.pillRadius
        property real smoothness: Math.max(0, glass.blendRadius)
        property real fusion: Math.max(0, Math.min(1, glass.fusion))
        property real borderWidth: glass.material.borderWidth
        property color tintColor: glass.material.background
        property color borderColor: glass.material.border
        property real backdropEnabled: glass.hasBackdrop ? 1 : 0
        property real saturation: glass.material.blurSaturation
        property real noiseAmount: glass.material.blurNoise
        property vector4d sampleRect: Qt.vector4d(
            (glass.sampleOrigin.x - 2) / Math.max(1, glass.backdropSize.width),
            (glass.sampleOrigin.y - 2) / Math.max(1, glass.backdropSize.height),
            width / Math.max(1, glass.backdropSize.width),
            height / Math.max(1, glass.backdropSize.height))
        fragmentShader: "qrc:/shaders/glass_container.frag.qsb"
    }

    // Software scene graph cannot run ShaderEffect. Keep controls functional.
    Loader {
        active: !glass.gpu
        anchors.fill: parent
        sourceComponent: Item {
            Rectangle {
                visible: glass.fusion < 0.5
                x: glass.firstRect.x; y: glass.firstRect.y
                width: glass.firstRect.width; height: glass.firstRect.height
                radius: Math.min(glass.material.pillRadius, height / 2, width / 2)
                color: glass.material.background
                border.width: glass.material.borderWidth
                border.color: glass.material.border
            }
            Rectangle {
                visible: glass.fusion < 0.5
                x: glass.secondRect.x; y: glass.secondRect.y
                width: glass.secondRect.width; height: glass.secondRect.height
                radius: Math.min(glass.material.pillRadius, height / 2, width / 2)
                color: glass.material.background
                border.width: glass.material.borderWidth
                border.color: glass.material.border
            }
            Rectangle {
                visible: glass.fusion >= 0.5
                anchors.fill: parent
                radius: Math.min(glass.material.pillRadius, height / 2, width / 2)
                color: glass.material.background
                border.width: glass.material.borderWidth
                border.color: glass.material.border
            }
        }
    }
}
