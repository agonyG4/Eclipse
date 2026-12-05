import QtQuick
import QtQuick.Shapes

// A drawn check mark for menus and lists.
Shape {
    id: check

    property color color: "white"
    property real strokeWidth: 1.75

    implicitWidth: 12
    implicitHeight: 10
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        strokeColor: check.color
        strokeWidth: check.strokeWidth
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        startX: 1; startY: check.height * 0.55
        PathLine { x: check.width * 0.38; y: check.height - 1 }
        PathLine { x: check.width - 1; y: 1 }
    }
}
