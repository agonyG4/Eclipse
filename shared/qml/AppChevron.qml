import QtQuick
import QtQuick.Shapes

// Up/down chevron pair of a pop-up button, drawn as strokes so it stays crisp
// at any scale (the stock select uses a font glyph instead).
Shape {
    id: chev

    property color color: "white"
    property real strokeWidth: 1.5
    // A single down chevron instead of the up/down pair.
    property bool single: false

    implicitWidth: 8
    implicitHeight: single ? 5 : 12
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        strokeColor: chev.color
        strokeWidth: chev.strokeWidth
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        startX: 1; startY: chev.single ? 1 : 4.5
        PathLine { x: chev.width / 2; y: chev.single ? chev.height - 1 : 1.5 }
        PathLine { x: chev.width - 1; y: chev.single ? 1 : 4.5 }
    }
    ShapePath {
        strokeColor: chev.single ? "transparent" : chev.color
        strokeWidth: chev.strokeWidth
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        startX: 1; startY: chev.height - 4.5
        PathLine { x: chev.width / 2; y: chev.height - 1.5 }
        PathLine { x: chev.width - 1; y: chev.height - 4.5 }
    }
}
