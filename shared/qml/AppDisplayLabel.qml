import QtQuick
import QtQuick.Controls
Label {
    id: root

    property var theme: AppThemeDefault
    property color textColor: root.theme.textPrimary

    property string typographyRole: "display"
    readonly property var typographyStyle: root.theme.typography.role(typographyRole)
    font.styleName: ""
    font.pixelSize: typographyStyle.pixelSize
    font.weight: typographyStyle.weight
    font.letterSpacing: typographyStyle.letterSpacing
    lineHeight: typographyStyle.lineHeight
    lineHeightMode: Text.ProportionalHeight
    font.family: typographyStyle.family
    font.hintingPreference: Font.PreferVerticalHinting
    font.kerning: true
    renderType: Text.NativeRendering
    antialiasing: true
    color: textColor

    Behavior on color {
        ColorAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") }
    }
}
