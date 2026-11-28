import QtQuick
import QtQuick.Controls
// Single-line text input sized to match SelectButton (36 px) so fields and
// dropdowns line up when they share a row.
TextField {
    id: field

    property var theme: AppThemeDefault

    // Technical values (commands, paths) read better in the monospace face;
    // placeholders and everything else use the regular body face.
    property bool monospace: false

    implicitHeight: Math.max(36, Math.ceil(field.theme.typography.role("label").pixelSize
                                          * field.theme.typography.role("label").lineHeight) + 16)
    leftPadding: field.theme.spacingMedium
    rightPadding: field.theme.spacingMedium
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    color: field.theme.textPrimary
    selectionColor: field.theme.accent
    selectedTextColor: field.theme.accentForeground
    placeholderTextColor: field.theme.textTertiary
    font.family: field.monospace ? field.theme.monoFontFamily
                                 : field.theme.typography.role("body").family
    font.pixelSize: field.theme.typography.role("body").pixelSize
    opacity: enabled ? 1 : field.theme.opacityDisabled

    background: Rectangle {
        radius: field.theme.controlRadius
        color: field.theme.windowBackground
        border.width: 1
        border.color: field.activeFocus ? field.theme.accent : field.theme.cardBorder
        Behavior on border.color { ColorAnimation { duration: field.theme.animationFast } }
    }
}
