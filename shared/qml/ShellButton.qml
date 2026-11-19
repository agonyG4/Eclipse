import QtQuick

// Label button for shell UI, styled after the Settings button: a subtle fill
// by default, an accent fill with a white label when `primary`, and a
// transparent background until hover when `flat`. Presses shrink it slightly.
// Colours come only from ShellMaterialTheme.
Rectangle {
    id: root

    ShellMaterialTheme { id: ownMaterial }

    property ShellMaterialTheme material: ownMaterial
    property string text: ""
    property bool primary: false
    property bool flat: false
    property int horizontalPadding: 16
    property int minWidth: 36
    readonly property bool hovered: hoverArea.hovered
    readonly property bool pressed: pressArea.pressed
    readonly property color accent: material.iconAccent

    signal clicked()

    implicitWidth: Math.max(minWidth, label.implicitWidth + horizontalPadding * 2)
    implicitHeight: 28
    radius: material.radiusMedium
    opacity: enabled ? 1 : 0.45
    scale: pressed ? 0.97 : 1
    color: {
        if (primary)
            return pressed ? Qt.darker(accent, 1.15) : hovered ? Qt.lighter(accent, 1.08) : accent
        if (pressed)
            return material.pressed
        if (hovered)
            return material.hover
        return flat ? "transparent" : material.surface
    }
    border.width: primary || flat ? 0 : 1
    border.color: material.border

    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on scale { NumberAnimation { duration: 120 } }

    HoverHandler { id: hoverArea; enabled: root.enabled; cursorShape: Qt.PointingHandCursor }

    // Inner top highlight, like a default button.
    Rectangle {
        visible: root.primary
        anchors.fill: parent
        radius: parent.radius
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.16) }
            GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) }
        }
    }

    TypographyText {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, root.width - 8)
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        typography: root.material.typography
        typographyRole: "label"
        text: root.text
        color: root.primary ? "white" : root.flat ? root.material.textSecondary : root.material.textMain
        font.weight: root.primary ? Font.DemiBold : font.weight
    }

    MouseArea {
        id: pressArea
        anchors.fill: parent
        enabled: root.enabled
        onClicked: root.clicked()
    }
}
