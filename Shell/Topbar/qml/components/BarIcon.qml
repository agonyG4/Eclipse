import Astrea.Shared as Shared

// The bar's icon, drawn by the same presenter as the Dock: the texture is
// requested at the physical size (logical size x device pixel ratio) and
// mipmapped, so bar icons stay as sharp as the Dock's.
Shared.AstreaIcon {
    id: icon

    width: iconSize
    height: iconSize
    iconSize: 16
    // Like the Dock, which requests its magnified size and shows it smaller:
    // ask for more pixels than are shown and let the mipmaps downscale.
    maximumPresentationScale: 2
    // Bar glyphs and tray art keep their own colours: never the Dock's
    // monochrome/clear/tinted presentation, never a rounded mask or a tile.
    appearanceOverride: "default"
    iconRadius: 0
    showFallbackText: false
}
