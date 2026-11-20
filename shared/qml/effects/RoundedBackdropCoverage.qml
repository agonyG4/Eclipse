import QtQuick
import Astrea.Effects

// Antialiased rounded edge for a BackdropEffectRegions blur. Without analytic
// coverage the compositor gets the rounded shape as a stack of whole-pixel
// rectangles, so the blur ends in stair-stepped corners.
//
//     BackdropEffectRegions {
//         analyticCoverage: RoundedBackdropCoverage {
//             item: card
//             cornerRadius: card.radius
//         }
//         BackdropRegion { item: card; radius: card.radius }   // fallback
//     }
//
// Covers the whole item. A surface carries one rounded rectangle, so when
// several regions blur at once set `active: false`; the BackdropRegion
// children are used instead.
BackdropAnalyticCoverage {
    property real cornerRadius: 0
    property bool active: true

    roundedRectEnabled: active && item !== null
    roundedRect: item ? Qt.rect(0, 0, item.width, item.height) : Qt.rect(0, 0, 0, 0)
    radius: item && Number.isFinite(cornerRadius)
            ? Math.max(0, Math.min(cornerRadius, Math.min(item.width, item.height) / 2))
            : 0
}
