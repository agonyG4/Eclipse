#pragma once

namespace DockMetrics {

// macOS proportions: tiles touch (the icon art carries its own margin), the
// chrome hugs them with a few pixels above and room for the dot below.
constexpr int chromeBottomMargin = 4;

// The resting height is the only height reserved from the exclusive zone. Visual
// magnification may grow above this baseline without changing window clearance.
constexpr int restingHeight(int iconSize)
{
    return iconSize + 12;
}

constexpr int delegateWidth(int iconSize)
{
    return iconSize;
}

constexpr int delegateHeight(int iconSize)
{
    return iconSize + 8;
}

constexpr int iconRestingTop(int iconSize)
{
    return restingHeight(iconSize) - chromeBottomMargin - delegateHeight(iconSize)
        + (delegateHeight(iconSize) - iconSize) / 2;
}

} // namespace DockMetrics
