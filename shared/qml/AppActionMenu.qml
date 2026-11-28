import QtQuick
import QtQuick.Controls
import Astrea.Effects

// The Eclipse context menu for applications. It looks and behaves like
// ShellActionPopup (the Start menu's menu), but opens in a popup surface of
// its own (xdg_popup on Wayland), as menus do on macOS, Windows, GTK and Qt
// Widgets: it may extend past the window, and the compositor blurs whatever
// is beneath it, the application's own content included.
//
//     AppActionMenu { id: menu; onTriggered: action => ... }
//     menu.popup(x, y, [{ text: "Open", glyph: "folder", action: "open" },
//                       { text: "" },   // separator
//                       { text: "Delete", glyph: "close", action: "delete" }])
//
// x and y are in the coordinates of the menu's parent, which it fills.
Item {
    id: root

    ShellMaterialTheme { id: ownMaterial; typographySurface: "menu" }
    property ShellMaterialTheme material: ownMaterial
    property var entries: []
    property string fontFamily: material.fontFamily
    property real menuWidth: 232
    property real menuRadius: material.radiusLarge
    // Glass follows the shell style, like the shell's own menus: the Default
    // style is solid, Transparent and Frosted are tinted glass over a blur.
    property bool glass: !material.isDefault
    property color menuColor: glass ? material.background : material.surfaceElevated
    property color strokeColor: material.border
    property color hoverColor: material.hover
    property color glyphColor: material.iconActive
    property color textColor: material.textMain
    readonly property bool opened: surface.opened
    signal triggered(string action)

    anchors.fill: parent

    function popup(x, y, items) {
        root.entries = items
        anchorPoint.x = x
        anchorPoint.y = y
        surface.open()
    }
    function dismiss() { surface.close() }

    // A popup window is placed against its parent item's rectangle (the
    // xdg_positioner anchor rect), not at its x/y, so the menu hangs from a
    // one-pixel item at the requested point.
    Item {
        id: anchorPoint
        width: 1
        height: 1
    }

    Popup {
        id: surface
        parent: anchorPoint
        objectName: "appActionMenuSurface"
        popupType: Popup.Window
        padding: 0
        // Used only where a separate window is unavailable.
        margins: 8
        width: root.menuWidth
        height: card.implicitHeight
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: null

        contentItem: Item {
            BackdropEffectRegions {
                anchors.fill: parent
                enabled: root.glass && surface.visible

                analyticCoverage: RoundedBackdropCoverage {
                    item: card
                    cornerRadius: card.radius
                }
                BackdropRegion {
                    item: card
                    enabled: root.glass && surface.visible
                    radius: card.radius
                }
            }

            ShellActionMenuCard {
                id: card
                width: parent.width
                height: implicitHeight
                entries: root.entries
                fontFamily: root.fontFamily
                menuRadius: root.menuRadius
                color: root.menuColor
                strokeColor: root.strokeColor
                hoverColor: root.hoverColor
                glyphColor: root.glyphColor
                textColor: root.textColor
                onActivated: action => {
                    surface.close()
                    root.triggered(action)
                }
            }
        }
    }
}
