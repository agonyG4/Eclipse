pragma Singleton
import QtQuick
import Astrea.Settings 1.0 as Borealis
import Astrea.Shared as Shared

Item {
    id: theme
    objectName: "settingsTheme"
    visible: false
    width: 0
    height: 0

    readonly property string configPath: Borealis.State.configPath
    readonly property bool loaded: Borealis.State.loaded

    readonly property int themeMode: Borealis.State.themeMode
    readonly property string themePreference: Borealis.State.themePreference
    property int shellStyle: Borealis.State.shellStyle
    property int iconStyle: Borealis.State.iconStyle
    property string iconTheme: Borealis.State.iconTheme
    readonly property string iconAppearance: Borealis.State.iconAppearance
    readonly property string accentHex: Borealis.State.accentHex
    property int audioOsdStyle: Borealis.State.audioOsdStyle
    property int persistedShellStyle: Borealis.State.persistedShellStyle

    onShellStyleChanged: if (Borealis.State.shellStyle !== shellStyle) Borealis.State.shellStyle = shellStyle
    onIconStyleChanged: if (Borealis.State.iconStyle !== iconStyle) Borealis.State.iconStyle = iconStyle
    onIconThemeChanged: if (Borealis.State.iconTheme !== iconTheme) Borealis.State.iconTheme = iconTheme
    onAudioOsdStyleChanged: if (Borealis.State.audioOsdStyle !== audioOsdStyle) Borealis.State.audioOsdStyle = audioOsdStyle
    onPersistedShellStyleChanged: if (Borealis.State.persistedShellStyle !== persistedShellStyle) Borealis.State.persistedShellStyle = persistedShellStyle

    Connections {
        target: Borealis.State
        function onShellStyleChanged() { if (theme.shellStyle !== Borealis.State.shellStyle) theme.shellStyle = Borealis.State.shellStyle }
        function onIconStyleChanged() { if (theme.iconStyle !== Borealis.State.iconStyle) theme.iconStyle = Borealis.State.iconStyle }
        function onIconThemeChanged() { if (theme.iconTheme !== Borealis.State.iconTheme) theme.iconTheme = Borealis.State.iconTheme }
        function onAudioOsdStyleChanged() { if (theme.audioOsdStyle !== Borealis.State.audioOsdStyle) theme.audioOsdStyle = Borealis.State.audioOsdStyle }
        function onPersistedShellStyleChanged() { if (theme.persistedShellStyle !== Borealis.State.persistedShellStyle) theme.persistedShellStyle = Borealis.State.persistedShellStyle }
    }

    function setShellStyle(value) {
        Borealis.State.setShellStyle(value)
    }

    function save() {
        Borealis.State.save()
    }

    // The shared app theme these values come from; shared components take it as
    // their `theme`, which keeps them identical to Settings by construction.
    readonly property Shared.AppTheme appTheme: Shared.AppTheme { state: Borealis.State }

    readonly property var packStyle: Borealis.State.styleTokens
    readonly property var typography: appTheme.typography
    readonly property string fontFamily: appTheme.fontFamily
    readonly property string monoFontFamily: appTheme.monoFontFamily
    readonly property string fontFamilyDisplay: appTheme.fontFamilyDisplay
    readonly property string fontFamilyText: appTheme.fontFamilyText
    readonly property string iconFontFamily: appTheme.iconFontFamily

    readonly property int fontSizeHero: appTheme.fontSizeHero
    readonly property int fontSizeHeader: appTheme.fontSizeHeader
    readonly property int fontSizeIconLarge: appTheme.fontSizeIconLarge
    readonly property int fontSizeAvatar: appTheme.fontSizeAvatar
    readonly property int fontSizeSubtitle: appTheme.fontSizeSubtitle
    readonly property int fontSizeTitle: appTheme.fontSizeTitle
    readonly property int fontSizeLarge: appTheme.fontSizeLarge
    readonly property int fontSizeNormal: appTheme.fontSizeNormal
    readonly property int fontSizeSmall: appTheme.fontSizeSmall
    readonly property int fontSizeTiny: appTheme.fontSizeTiny
    readonly property int fontSizeMicro: appTheme.fontSizeMicro
    readonly property int fontSizeBody: appTheme.fontSizeBody
    readonly property int fontSizeCaption: appTheme.fontSizeCaption

    readonly property int fontWeightLight: appTheme.fontWeightLight
    readonly property int fontWeightNormal: appTheme.fontWeightNormal
    readonly property int fontWeightMedium: appTheme.fontWeightMedium
    readonly property int fontWeightDemiBold: appTheme.fontWeightDemiBold
    readonly property int fontWeightBold: appTheme.fontWeightBold

    readonly property real trackingHeader: appTheme.trackingHeader

    readonly property real radiusSmall: appTheme.radiusSmall
    readonly property real radiusMedium: appTheme.radiusMedium
    readonly property real radiusLarge: appTheme.radiusLarge
    readonly property real cornerRadiusSmall: appTheme.cornerRadiusSmall
    readonly property real cornerRadius: appTheme.cornerRadius
    readonly property real cornerRadiusLarge: appTheme.cornerRadiusLarge
    readonly property real cardRadius: appTheme.cardRadius
    readonly property real controlRadius: appTheme.controlRadius

    readonly property real spacingTiny: appTheme.spacingTiny
    readonly property real spacingMicro: appTheme.spacingMicro
    readonly property real spacingSmall: appTheme.spacingSmall
    readonly property real spacing: appTheme.spacing
    readonly property real spacingMedium: appTheme.spacingMedium
    readonly property real spacingLarge: appTheme.spacingLarge
    readonly property real spacingXLarge: appTheme.spacingXLarge
    readonly property real pageMargin: appTheme.pageMargin

    readonly property int animationMicro: appTheme.animationMicro
    readonly property int animationQuick: appTheme.animationQuick
    readonly property int animationFast: packStyle.animationFast !== undefined
        ? packStyle.animationFast : appTheme.animationFast
    readonly property int animationNormal: appTheme.animationNormal
    readonly property int animationSlow: appTheme.animationSlow
    readonly property int animationPopover: appTheme.animationPopover

    // Motion curves, Apple style: decelerate into place and never overshoot.
    readonly property int easingEnter: Easing.OutQuart
    readonly property int easingStandard: Easing.OutCubic
    readonly property int easingMove: Easing.InOutCubic
    readonly property int easingExit: Easing.InCubic

    readonly property real opacityDisabled: appTheme.opacityDisabled
    readonly property real opacitySecondary: appTheme.opacitySecondary
    readonly property real opacityMuted: appTheme.opacityMuted

    readonly property color accent: packStyle.accent || appTheme.accent
    readonly property color accentForeground: appTheme.accentForeground
    readonly property color textPrimary: packStyle.textPrimary || appTheme.textPrimary
    readonly property color textSecondary: packStyle.textSecondary || appTheme.textSecondary
    readonly property color textTertiary: appTheme.textTertiary
    readonly property color cardBg: packStyle.cardBg || appTheme.cardBg
    readonly property color cardBorder: packStyle.cardBorder || appTheme.cardBorder
    readonly property color popupBg: packStyle.popupBg || appTheme.popupBg
    readonly property color windowBackground: packStyle.windowBackground || appTheme.windowBackground
    readonly property color windowBorder: appTheme.windowBorder
    readonly property color windowWash: appTheme.windowWash
    readonly property color errorColor: appTheme.errorColor
    readonly property color warningColor: appTheme.warningColor
    readonly property color successColor: appTheme.successColor

    readonly property bool isLight: Borealis.Shell.isLight

    // Interaction fills shared by every control, so hover and press read the
    // same everywhere. Rows and list items wash lightly; buttons a bit more.
    readonly property color rowHoverFill: appTheme.rowHoverFill
    readonly property color controlSubtleFill: appTheme.controlSubtleFill
    readonly property color controlHoverFill: appTheme.controlHoverFill
    readonly property color controlPressedFill: appTheme.controlPressedFill
    readonly property color hairline: appTheme.hairline
    readonly property color selectedFill: appTheme.selectedFill
    readonly property color selectedBorder: appTheme.selectedBorder

    readonly property bool isTransparent: Borealis.Shell.isTransparent
    readonly property bool isDefault: Borealis.Shell.isDefault
    readonly property bool isFrosted: Borealis.Shell.isFrosted
    readonly property color shellBackground: Borealis.Shell.background
    readonly property color shellSurface: Borealis.Shell.surface
    readonly property color shellBorder: Borealis.Shell.border
    readonly property color shellBarBorderHover: Borealis.Shell.barBorderHover
    readonly property color shellSeparatorToken: Borealis.Shell.separator
    readonly property color shellHover: Borealis.Shell.hover
    readonly property color shellPressed: Borealis.Shell.pressed
    readonly property color shellActive: Borealis.Shell.active
    readonly property color islandBackground: Borealis.Shell.islandBackground
    readonly property color shellTextMain: Borealis.Shell.textMain
    readonly property color shellTextSecondary: Borealis.Shell.textSecondary
    readonly property color shellTextLight: Borealis.Shell.textLight
    readonly property color shellTextDim: Borealis.Shell.textDim
    readonly property color shellTextActive: Borealis.Shell.textActive
    readonly property color shellIconMain: Borealis.Shell.iconMain
    readonly property color shellIconActive: Borealis.Shell.iconActive
    readonly property color shellIconMuted: Borealis.Shell.iconMuted
    readonly property color shellIconWarning: Borealis.Shell.iconWarning
    readonly property color shellIconAccent: Borealis.Shell.iconAccent
    readonly property real shellRadiusLarge: Borealis.Shell.radiusLarge
    readonly property real shellRadiusMedium: Borealis.Shell.radiusMedium
    readonly property real shellRadiusSmall: Borealis.Shell.radiusSmall
    readonly property real shellControlRadius: Borealis.Shell.controlRadius
    readonly property real shellTileRadius: Borealis.Shell.tileRadius
    readonly property real shellPillRadius: Borealis.Shell.pillRadius
    readonly property int shellWorkspaceDotSize: Borealis.Shell.workspaceDotSize
    readonly property int shellWorkspaceActiveWidth: Borealis.Shell.workspaceActiveWidth

    readonly property var apps: appTheme
    readonly property var shell: Borealis.Shell
    readonly property var tokens: appTheme
    readonly property var state: Borealis.State
}
