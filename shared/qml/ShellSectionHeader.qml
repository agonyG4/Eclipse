import QtQuick

// Section title for shell pages: a secondary-coloured semibold label, with an
// optional hairline above it (`divider`) to separate it from the previous
// section. Colours come only from ShellMaterialTheme.
Column {
    id: root

    ShellMaterialTheme { id: ownMaterial }

    property ShellMaterialTheme material: ownMaterial
    property string text: ""
    property bool divider: false

    spacing: 12

    ShellDivider {
        visible: root.divider
        width: parent.width
        material: root.material
    }

    TypographyText {
        width: parent.width
        elide: Text.ElideRight
        typography: root.material.typography
        typographyRole: "label"
        text: root.text
        color: root.material.textSecondary
        font.weight: Font.DemiBold
    }
}
