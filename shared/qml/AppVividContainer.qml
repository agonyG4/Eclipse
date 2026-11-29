import QtQuick

// Two material capsules with a continuous signed-distance-field union.
// Geometry is separate from content/hit testing; the backdrop is shared.
Item {
    id: vivid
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
        source: vivid.gpu && !vivid.hasBackdrop
            ? "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGNgYGBgAAAABQABpfZFQAAAAABJRU5ErkJggg==" : ""
        cache: true
    }

    ShaderEffect {
        anchors.fill: parent
        anchors.margins: -2
        visible: vivid.gpu
        property variant source: vivid.hasBackdrop ? vivid.backdrop : emptyTexture
        property vector2d extent: Qt.vector2d(width, height)
        property vector4d capsuleA: Qt.vector4d(vivid.firstRect.x + 2, vivid.firstRect.y + 2,
                                                vivid.firstRect.width, vivid.firstRect.height)
        property vector4d capsuleB: Qt.vector4d(vivid.secondRect.x + 2, vivid.secondRect.y + 2,
                                                vivid.secondRect.width, vivid.secondRect.height)
        property real cornerRadius: vivid.material.pillRadius
        property real smoothness: Math.max(0, vivid.blendRadius)
        property real fusion: Math.max(0, Math.min(1, vivid.fusion))
        property real borderWidth: vivid.material.borderWidth
        property color tintColor: vivid.material.background
        property color borderColor: vivid.material.border
        property real backdropEnabled: vivid.hasBackdrop ? 1 : 0
        property real saturation: vivid.material.blurSaturation
        property real noiseAmount: vivid.material.blurNoise
        property vector4d sampleRect: Qt.vector4d(
            (vivid.sampleOrigin.x - 2) / Math.max(1, vivid.backdropSize.width),
            (vivid.sampleOrigin.y - 2) / Math.max(1, vivid.backdropSize.height),
            width / Math.max(1, vivid.backdropSize.width),
            height / Math.max(1, vivid.backdropSize.height))
        fragmentShader: "qrc:/shaders/vivid_container.frag.qsb"
    }

    // Software scene graph cannot run ShaderEffect. Keep controls functional.
    Loader {
        active: !vivid.gpu
        anchors.fill: parent
        sourceComponent: Item {
            Rectangle {
                visible: vivid.fusion < 0.5
                x: vivid.firstRect.x; y: vivid.firstRect.y
                width: vivid.firstRect.width; height: vivid.firstRect.height
                radius: Math.min(vivid.material.pillRadius, height / 2, width / 2)
                color: vivid.material.background
                border.width: vivid.material.borderWidth
                border.color: vivid.material.border
            }
            Rectangle {
                visible: vivid.fusion < 0.5
                x: vivid.secondRect.x; y: vivid.secondRect.y
                width: vivid.secondRect.width; height: vivid.secondRect.height
                radius: Math.min(vivid.material.pillRadius, height / 2, width / 2)
                color: vivid.material.background
                border.width: vivid.material.borderWidth
                border.color: vivid.material.border
            }
            Rectangle {
                visible: vivid.fusion >= 0.5
                anchors.fill: parent
                radius: Math.min(vivid.material.pillRadius, height / 2, width / 2)
                color: vivid.material.background
                border.width: vivid.material.borderWidth
                border.color: vivid.material.border
            }
        }
    }
}
