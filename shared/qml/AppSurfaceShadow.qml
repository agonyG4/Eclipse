import QtQuick
import QtQuick.Effects

// Elevation under a card. Place it as a child of the surface: z: -1 draws it
// behind the surface's own fill. Level 1 is a contact shadow made of two
// plain rectangles (no offscreen pass); level 2 is a diffuse MultiEffect
// blur of a simple caster, so the card's content is never re-rendered.
// Level 0 (the stock theme) loads nothing.
Loader {
    id: shadow

    property var theme: AppThemeDefault
    property int level: theme.cardElevation
    property real radius: 0

    anchors.fill: parent
    z: -1
    active: level > 0
    enabled: false
    sourceComponent: level === 2 ? diffuse : contact

    Component {
        id: contact
        Item {
            Rectangle {
                x: -0.5; y: 1; width: parent.width + 1; height: parent.height + 0.5
                radius: shadow.radius + 0.5
                color: Qt.rgba(0, 0, 0, 0.045)
            }
            Rectangle {
                x: -1; y: 2; width: parent.width + 2; height: parent.height + 1
                radius: shadow.radius + 1
                color: Qt.rgba(0, 0, 0, 0.025)
            }
        }
    }

    Component {
        id: diffuse
        Item {
            Rectangle {
                id: caster
                anchors.fill: parent
                radius: shadow.radius
                color: "#ffffff"
                visible: false
            }
            MultiEffect {
                source: caster
                anchors.fill: caster
                shadowEnabled: true
                shadowColor: Qt.rgba(0.05, 0.07, 0.12, 0.10)
                shadowBlur: 0.6
                shadowVerticalOffset: 3
                shadowHorizontalOffset: 0
                autoPaddingEnabled: true
            }
        }
    }
}
