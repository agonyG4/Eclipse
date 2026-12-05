import QtQuick

// The look of the Astrea apps (Settings and anything that wants to match it):
// palette, type scale, radii, spacing, motion and the interaction fills every
// control shares. Settings' own theme singletons are thin instances of this
// type, so a shell component built on an AppTheme is identical to Settings by
// construction. Values honour the theme pack overrides (ThemeTokens.value).
QtObject {
    id: root

    // Theme state object (ThemeController or a proxy of it, such as the
    // Settings State singleton).
    property var state: typeof ThemeController === "undefined" ? null : ThemeController
    property string typographySurface: "settings"
    property string motionScope: "shared"
    readonly property ThemeTokens tokens: ThemeTokens { state: root.state; typographySurface: root.typographySurface }

    readonly property int themeMode: state ? state.themeMode : 0
    readonly property int shellStyle: state ? state.shellStyle : 0
    readonly property bool isLight: themeMode === 1
    readonly property var typography: tokens.typography
    readonly property string fontFamily: tokens.value("fontFamily", "Inter")
    readonly property string monoFontFamily: tokens.value("monoFontFamily", "JetBrains Mono")
    readonly property string fontFamilyDisplay: tokens.value("fontFamilyDisplay", fontFamily)
    readonly property string fontFamilyText: tokens.value("fontFamilyText", fontFamily)
    readonly property string iconFontFamily: tokens.value("iconFontFamily", "JetBrainsMono Nerd Font")

    readonly property int fontSizeHero: tokens.value("fontSizeHero", 20)
    readonly property int fontSizeHeader: tokens.value("fontSizeHeader", 24)
    readonly property int fontSizeIconLarge: tokens.value("fontSizeIconLarge", 22)
    readonly property int fontSizeAvatar: tokens.value("fontSizeAvatar", 20)
    readonly property int fontSizeSubtitle: tokens.value("fontSizeSubtitle", 16)
    readonly property int fontSizeTitle: tokens.value("fontSizeTitle", 15)
    readonly property int fontSizeLarge: tokens.value("fontSizeLarge", 13)
    readonly property int fontSizeNormal: tokens.value("fontSizeNormal", 12)
    readonly property int fontSizeSmall: tokens.value("fontSizeSmall", 11)
    readonly property int fontSizeTiny: tokens.value("fontSizeTiny", 10)
    readonly property int fontSizeMicro: tokens.value("fontSizeMicro", 9)
    readonly property int fontSizeBody: tokens.value("fontSizeBody", fontSizeNormal)
    readonly property int fontSizeCaption: tokens.value("fontSizeCaption", fontSizeSmall)

    readonly property int fontWeightLight: tokens.value("fontWeightLight", Font.Light)
    readonly property int fontWeightNormal: tokens.value("fontWeightNormal", Font.Normal)
    readonly property int fontWeightMedium: tokens.value("fontWeightMedium", Font.Medium)
    readonly property int fontWeightDemiBold: tokens.value("fontWeightDemiBold", Font.Medium)
    readonly property int fontWeightBold: tokens.value("fontWeightBold", Font.Bold)

    readonly property real trackingHeader: 0

    readonly property real radiusSmall: tokens.value("radiusSmall", pick(8, 8, 8, 6, 10, 4))
    readonly property real radiusMedium: tokens.value("radiusMedium", pick(10, 10, 10, 8, 12, 6))
    readonly property real radiusLarge: tokens.value("radiusLarge", pick(12, 14, 16, 10, 20, 8))
    readonly property real cornerRadiusSmall: tokens.value("cornerRadiusSmall", radiusSmall)
    readonly property real cornerRadius: tokens.value("cornerRadius", radiusMedium)
    readonly property real cornerRadiusLarge: tokens.value("cornerRadiusLarge", radiusLarge)
    readonly property real cardRadius: tokens.value("cardRadius", radiusLarge)
    readonly property real controlRadius: tokens.value("controlRadius", radiusMedium)

    readonly property real spacingTiny: tokens.value("spacingTiny", 2)
    readonly property real spacingMicro: tokens.value("spacingMicro", 4)
    readonly property real spacingSmall: tokens.value("spacingSmall", 6)
    readonly property real spacing: tokens.value("spacing", 8)
    readonly property real spacingMedium: tokens.value("spacingMedium", 12)
    readonly property real spacingLarge: tokens.value("spacingLarge", 16)
    readonly property real spacingXLarge: tokens.value("spacingXLarge", 18)
    readonly property real pageMargin: tokens.value("pageMargin", pick(28, 32, 32, 36, 36, 20))

    readonly property int animationMicro: Motion.duration("theme.app.micro", 1, tokens.value("animationMicro", 100), root.motionScope)
    readonly property int animationQuick: Motion.duration("theme.app.quick", 1, tokens.value("animationQuick", 120), root.motionScope)
    readonly property int animationFast: Motion.duration("theme.app.fast", 1, tokens.value("animationFast", 150), root.motionScope)
    readonly property int animationNormal: Motion.duration("theme.app.normal", 1, tokens.value("animationNormal", 200), root.motionScope)
    readonly property int animationSlow: Motion.duration("theme.app.slow", 1, tokens.value("animationSlow", 250), root.motionScope)
    readonly property int animationPopover: Motion.duration("theme.app.popover", 1, tokens.value("animationPopover", 300), root.motionScope)

    readonly property real opacityDisabled: 0.3
    readonly property real opacitySecondary: 0.5
    readonly property real opacityMuted: 0.6

    // Motion curves, Apple style: decelerate into place and never overshoot.
    readonly property int easingEnter: Easing.OutQuart
    readonly property int easingStandard: Easing.OutCubic
    readonly property int easingMove: Easing.InOutCubic
    readonly property int easingExit: Easing.InCubic

    readonly property color accent: tokens.value("accent", (state ? state.accentHex : "#0a84ff"))
    readonly property color accentForeground: tokens.value("accentForeground",
        (accent.r * 0.299 + accent.g * 0.587 + accent.b * 0.114) > 0.62 ? "#111111" : "#ffffff")
    readonly property color textPrimary: tokens.value("textPrimary", isLight ? Qt.rgba(0.05, 0.06, 0.07, 0.94) : Qt.rgba(0.96, 0.96, 0.98, 0.94))
    readonly property color textSecondary: tokens.value("textSecondary", isLight ? Qt.rgba(0.13, 0.15, 0.18, 0.76) : Qt.rgba(0.92, 0.94, 0.96, 0.72))
    readonly property color textTertiary: tokens.value("textTertiary", isLight ? Qt.rgba(0.13, 0.15, 0.18, 0.50) : Qt.rgba(0.92, 0.94, 0.96, 0.48))
    function cardBgFallback() {
        // Glass is meant for the compositor's blur (Frosted); in Default it
        // degrades to the same tint over the opaque window.
        if (vGlass && shellStyle !== 0)
            return isLight ? tinted(1, shellStyle === 2 ? 0.42 : 0.82, 0.02) : tinted(1, 0.05, 0.05)
        if (shellStyle === 0)
            return isLight ? Qt.rgba(1, 1, 1, 0.24) : Qt.rgba(1, 1, 1, 0.035)
        if (shellStyle === 2)
            return isLight ? Qt.rgba(0.98, 0.99, 1, 0.36) : Qt.rgba(1, 1, 1, 0.035)
        return isLight ? Qt.rgba(1, 1, 1, pick(0.72, 0.98, 0.60, 1.0, 1.0, 0.92))
            : Qt.rgba(1, 1, 1, pick(0.05, 0.055, 0.045, 0.035, 0.07, 0.045))
    }
    readonly property color cardBg: tokens.value("cardBg", cardBgFallback())
    function cardBorderFallback() {
        if (shellStyle === 0)
            return isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.06)
        if (shellStyle === 2)
            return isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.06)
        if (vGlass)
            return isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.09)
        return isLight ? Qt.rgba(0, 0, 0, pick(0.10, 0.07, 0.07, 0.09, 0, 0.12))
            : Qt.rgba(1, 1, 1, pick(0.08, 0.07, 0.09, 0.09, 0, 0.09))
    }
    readonly property color cardBorder: tokens.value("cardBorder", cardBorderFallback())
    function popupBgFallback() {
        if (shellStyle === 0 || shellStyle === 2)
            return isLight ? Qt.rgba(0.98, 0.98, 0.99, 0.92) : Qt.rgba(0.11, 0.11, 0.12, 0.92)
        if (vGlass)
            return isLight ? Qt.rgba(0.975, 0.978, 0.99, 1) : Qt.rgba(0.135, 0.135, 0.15, 1)
        if (vSoft || vRefined)
            return isLight ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(0.14, 0.14, 0.15, 1)
        return isLight ? Qt.rgba(0.98, 0.98, 0.99, 1) : Qt.rgba(0.11, 0.11, 0.12, 1)
    }
    readonly property color popupBg: tokens.value("popupBg", popupBgFallback())
    function windowBackgroundFallback() {
        if (shellStyle === 0)
            return isLight ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.06)
        if (shellStyle === 2)
            return isLight ? Qt.rgba(0.96, 0.985, 1, 0.24) : Qt.rgba(0, 0, 0, 0.06)
        return isLight ? Qt.rgba(0.965, 0.968, 0.98, 1.0) : Qt.rgba(0.11, 0.11, 0.12, 1.0)
    }
    readonly property color windowBackground: tokens.value("windowBackground", windowBackgroundFallback())
    function windowBorderFallback() {
        if (shellStyle === 0)
            return isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.06)
        if (shellStyle === 2)
            return isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.06)
        return isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.08)
    }
    readonly property color windowBorder: tokens.value("windowBorder", windowBorderFallback())
    function windowWashFallback() {
        if (shellStyle === 0)
            return isLight ? Qt.rgba(1, 1, 1, 0.04) : "transparent"
        if (shellStyle === 2)
            return isLight ? Qt.rgba(1, 1, 1, 0.10) : "transparent"
        return isLight ? Qt.rgba(1, 1, 1, 0.04) : Qt.rgba(1, 1, 1, 0.02)
    }
    readonly property color windowWash: tokens.value("windowWash", windowWashFallback())

    readonly property color errorColor: tokens.value("errorColor", "#ff453a")
    readonly property color warningColor: tokens.value("warningColor", "#ff9f0a")
    readonly property color successColor: tokens.value("successColor", "#30d158")

    // Interaction fills shared by every control, so hover and press read the
    // same everywhere. Rows and list items wash lightly; buttons a bit more.
    readonly property color rowHoverFill: isLight ? Qt.rgba(0, 0, 0, 0.045) : Qt.rgba(1, 1, 1, 0.055)
    readonly property color controlSubtleFill: isLight ? Qt.rgba(0, 0, 0, 0.035) : Qt.rgba(1, 1, 1, 0.035)
    readonly property color controlHoverFill: isLight ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.09)
    readonly property color controlPressedFill: isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.12)
    readonly property color hairline: isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.05)
    readonly property color selectedFill: Qt.rgba(accent.r, accent.g, accent.b, 0.12)
    readonly property color selectedBorder: Qt.rgba(accent.r, accent.g, accent.b, 0.25)

    // Borderless (flat) buttons wash a touch stronger than rows: they have no
    // outline to say they are controls.
    readonly property color flatHoverFill: tokens.value("flatHoverFill",
        isLight ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.07))
    readonly property color flatPressedFill: tokens.value("flatPressedFill",
        isLight ? Qt.rgba(0, 0, 0, 0.075) : Qt.rgba(1, 1, 1, 0.10))
    // Press feedback laid over a control (AppPressTint); the accent variant
    // darkens an accent-filled control regardless of the mode.
    readonly property color pressTint: tokens.value("pressTint",
        isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.08))
    readonly property color pressTintOnAccent: tokens.value("pressTintOnAccent", Qt.rgba(0, 0, 0, 0.18))

    // Switch parts: the off track and the knob.
    readonly property color toggleTrackOff: tokens.value("toggleTrackOff",
        isLight ? Qt.rgba(0, 0, 0, 0.18) : Qt.rgba(1, 1, 1, 0.18))
    readonly property color toggleKnob: tokens.value("toggleKnob", "#ffffff")

    // Keyboard focus indicator (AppFocusRing): an accent outline set off from
    // the control by a gap, so it reads on any fill, filled accent included.
    readonly property color focusRing: tokens.value("focusRing", Qt.rgba(accent.r, accent.g, accent.b, 0.70))
    readonly property real focusRingWidth: tokens.value("focusRingWidth", 2)
    readonly property real focusRingGap: tokens.value("focusRingGap", 2)

    // The sidebar card of an app window.
    readonly property color sidebarBackground: {
        if (vGlass && shellStyle !== 0)
            return isLight ? tinted(1, 0.55, 0.05) : tinted(1, 0.04, 0.06)
        if (isLight)
            return shellStyle === 0 ? Qt.rgba(1, 1, 1, 0.18)
                : shellStyle === 2 ? Qt.rgba(0.98, 0.99, 1, 0.28)
                : vQuiet ? Qt.rgba(0, 0, 0, 0.022)
                : Qt.rgba(0.985, 0.987, 0.994, pick(0.96, 0.96, 0.96, 0.96, 0.7, 0.96))
        return Qt.rgba(1, 1, 1, shellStyle === 1 ? pick(0.05, 0.05, 0.05, 0.025, 0.045, 0.04) : 0.05)
    }
    readonly property color sidebarWash: isLight
        ? (shellStyle === 0 ? Qt.rgba(1, 1, 1, 0.04)
            : shellStyle === 2 ? Qt.rgba(1, 1, 1, 0.10)
            : polished ? "transparent" : Qt.rgba(1, 1, 1, 0.04))
        : (polished ? "transparent" : Qt.rgba(1, 1, 1, 0.015))
    readonly property color sidebarBorder: isLight
        ? (shellStyle === 0 ? Qt.rgba(0, 0, 0, 0.08)
            : shellStyle === 2 ? Qt.rgba(0, 0, 0, 0.10)
            : Qt.rgba(0, 0, 0, pick(0.09, 0.07, 0.07, 0.0, 0.0, 0.10)))
        : Qt.rgba(1, 1, 1, shellStyle === 1 ? pick(0.08, 0.07, 0.09, 0.0, 0.0, 0.08) : 0.08)
    readonly property real sidebarRadius: pick(20, 18, 20, 12, 24, 10)

    // ── Design variants ──────────────────────────────────────────────────
    // "" is the stock Astrea look. A theme pack can choose one polish
    // direction with `style.designVariant`; each is token values plus a few
    // component switches. Switches gate whole elements (visible/Loader), so a
    // variant that is not in use costs only the bindings that read it.
    //   refined: top light edge, contact shadow, gradient primary, larger switch
    //   glass:   translucent, accent-tinted surfaces with light edges
    //   quiet:   flat; hairlines, type and space carry the hierarchy
    //   soft:    large radii, pill controls, diffuse shadows
    //   dense:   compact metrics for power use
    readonly property string designVariant: tokens.value("designVariant", "")
    readonly property bool polished: designVariant !== ""
    readonly property bool vRefined: designVariant === "refined"
    readonly property bool vGlass: designVariant === "glass"
    readonly property bool vQuiet: designVariant === "quiet"
    readonly property bool vSoft: designVariant === "soft"
    readonly property bool vDense: designVariant === "dense"
    function pick(base, refined, glass, quiet, soft, dense) {
        return vRefined ? refined : vGlass ? glass : vQuiet ? quiet
            : vSoft ? soft : vDense ? dense : base
    }
    // White at `whiteAlpha` with the accent laid over it at `accentAlpha`,
    // folded into one colour (rgb = 1 for white).
    function tinted(white, whiteAlpha, accentAlpha) {
        const a = whiteAlpha + accentAlpha
        return Qt.rgba((white * whiteAlpha + accent.r * accentAlpha) / a,
                       (white * whiteAlpha + accent.g * accentAlpha) / a,
                       (white * whiteAlpha + accent.b * accentAlpha) / a, a)
    }

    // Metrics. Stock values match the components' historic constants.
    readonly property real controlHeight: pick(34, 34, 34, 32, 38, 28)
    readonly property real selectHeight: pick(36, 34, 34, 32, 38, 28)
    readonly property real menuItemHeight: pick(36, 32, 32, 32, 40, 26)
    readonly property bool pillControls: vSoft
    function controlRadiusFor(height) { return pillControls ? height / 2 : controlRadius }
    readonly property real rowHeight: pick(52, 52, 52, 56, 56, 40)
    readonly property real rowHeightWithSublabel: pick(64, 64, 64, 68, 70, 50)
    readonly property real rowInset: pick(18, 18, 18, 18, 20, 12)
    readonly property int rowLabelWeight: pick(-1, Font.Medium, Font.Medium, Font.Normal, Font.Normal, Font.Normal)
    readonly property color rowDivider: polished ? (vQuiet ? (isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.07)) : hairline)
        : cardBorder

    // Switch geometry.
    readonly property real toggleTrackWidth: pick(36, 40, 40, 34, 46, 30)
    readonly property real toggleTrackHeight: pick(20, 24, 24, 20, 28, 18)
    readonly property real toggleKnobSize: pick(14, 20, 20, 16, 24, 14)
    readonly property bool toggleKnobShadow: vRefined || vGlass || vSoft

    // Slider geometry.
    readonly property real sliderTrackHeight: pick(4, 4, 4, 4, 6, 3)
    readonly property real sliderThumbWidth: pick(28, 28, 28, 18, 26, 14)
    readonly property real sliderThumbHeight: pick(18, 18, 18, 18, 26, 14)
    readonly property bool sliderThumbShadow: !vQuiet

    // Page title and section headers. -1 means "the typography role".
    readonly property int titlePixelSize: pick(-1, 30, 30, 24, 32, 20)
    readonly property int titleWeight: pick(-1, Font.Bold, Font.Bold, Font.DemiBold, Font.Bold, Font.DemiBold)
    readonly property real titleTracking: pick(0, -0.6, -0.6, -0.3, -0.8, -0.2)
    readonly property int sectionPixelSize: pick(-1, 11, 11, 12, 12, 10)
    readonly property int sectionWeight: pick(-1, Font.DemiBold, Font.DemiBold, Font.Medium, Font.DemiBold, Font.Bold)
    readonly property real sectionTracking: pick(0, 0.9, 0.9, 0.5, 0.3, 0.8)
    // 0 none, 1 fading accent-less rule (stock), 2 solid hairline.
    readonly property int sectionRule: pick(1, 0, 0, 0, 0, 2)
    readonly property real sectionIndent: pick(0, 2, 2, 0, rowInset, 0)

    // Surfaces: a 1 px light line along the top edge, and card elevation
    // (0 none, 1 contact shadow from two plain rectangles, 2 diffuse blur).
    readonly property color edgeHighlight: vGlass ? (isLight ? Qt.rgba(1, 1, 1, 0.85) : Qt.rgba(1, 1, 1, 0.12))
        : vRefined && !isLight ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
    readonly property color edgeHighlightOnAccent: vRefined || vGlass ? Qt.rgba(1, 1, 1, 0.22) : "transparent"
    // Glass surfaces catch light at the top: a vertical sheen over the fill
    // (vertex-coloured gradient, no texture).
    readonly property color surfaceSheen: vGlass ? Qt.rgba(1, 1, 1, isLight ? 0.35 : 0.045) : "transparent"
    readonly property int cardElevation: shellStyle !== 1 || !isLight ? 0 : pick(0, 1, 0, 0, 2, 0)
    readonly property bool primaryGradient: vRefined || vGlass
    // Bordered (secondary) button fill and outline.
    readonly property color buttonFill: vGlass ? (isLight ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(1, 1, 1, 0.07))
        : vQuiet ? "transparent"
        : vSoft ? (isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.08))
        : cardBg
    readonly property color buttonBorder: vSoft ? "transparent"
        : vQuiet ? (isLight ? Qt.rgba(0, 0, 0, 0.14) : Qt.rgba(1, 1, 1, 0.13))
        : cardBorder
    readonly property real pressScale: pick(1, 0.985, 0.985, 1, 0.97, 1)

    // Navigation rows. navStyle: classic (stock: bar, tinted fill with a
    // border, glowing icon), pill (accent tint only), plain (neutral fill, no
    // accent), solid (filled accent), bar (neutral fill and a slim accent bar).
    readonly property string navStyle: pick("classic", "pill", "pill", "plain", "solid", "bar")
    readonly property real navRowHeight: pick(40, 38, 38, 34, 42, 30)
    readonly property real navRadius: pick(8, 9, 10, 6, 11, 4)
    readonly property real navTileSize: pick(28, 26, 26, 0, 28, 0)
    readonly property bool navTileGradient: vRefined || vGlass

    // Menus (select popups).
    readonly property bool drawnGlyphs: polished
    readonly property bool menuCheckLeading: vRefined || vGlass || vDense
    readonly property bool menuHoverAccent: vDense
}
