#pragma once

// Proportions measured from a macOS Sequoia Dock capture, relative to the
// tile (the square cell an app occupies; tiles touch):
//   * Apple's icon art covers ~76 % of the tile. Astrea's icon plates cover
//     ~87.5 % of the icon box, so the tile is the icon box plus a seventh
//     (kept the same parity as the icon so the icon centres on whole pixels).
//   * the chrome hugs the tiles with ~6 % of a tile above them and ~16 %
//     below, where the running dot sits ~3.5 px above the chrome's edge.
namespace DockMetrics {

constexpr int chromeTopMargin = 5;
constexpr int chromeBottomMargin = 10;
// Distance from the chrome's bottom edge to the running dot's centre.
constexpr double dotCenterFromChromeEdge = 3.5;

constexpr int tileExtent(int iconSize)
{
    return iconSize + 2 * ((iconSize + 7) / 14);
}

// The resting height is the only height reserved from the exclusive zone. Visual
// magnification may grow above this baseline without changing window clearance.
constexpr int restingHeight(int iconSize)
{
    return chromeTopMargin + tileExtent(iconSize) + chromeBottomMargin;
}

constexpr int delegateWidth(int iconSize)
{
    return tileExtent(iconSize);
}

constexpr int delegateHeight(int iconSize)
{
    return tileExtent(iconSize);
}

constexpr int iconRestingTop(int iconSize)
{
    return restingHeight(iconSize) - chromeBottomMargin - delegateHeight(iconSize)
        + (delegateHeight(iconSize) - iconSize) / 2;
}

} // namespace DockMetrics
