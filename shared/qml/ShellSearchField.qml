import QtQuick

// Rounded search field for shell UI: a search glyph, a placeholder, a clear
// button that fades in once text is typed, and an accent focus ring drawn
// outside the field. `text` is two-way (it aliases the TextInput). Escape
// clears the text first and emits escapePressed() once it is already empty.
// Colours come only from ShellMaterialTheme.
Item {
    id: root

    ShellMaterialTheme { id: ownMaterial }

    property ShellMaterialTheme material: ownMaterial
    property alias text: input.text
    property alias input: input
    property string placeholderText: "Search"
    property string glyph: "\u{f0349}"
    readonly property bool focused: input.activeFocus
    readonly property color accent: material.iconAccent

    signal escapePressed()

    function focusField() {
        input.forceActiveFocus()
    }

    implicitWidth: 220
    implicitHeight: 30

    // Focus ring outside the field.
    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: field.radius + 3
        color: "transparent"
        border.width: 3
        border.color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.5)
        opacity: input.activeFocus ? 1 : 0
        scale: input.activeFocus ? 1 : 1.04
        Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
    }

    Rectangle {
        id: field
        anchors.fill: parent
        radius: root.material.radiusMedium
        color: root.material.isLight ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.07)
    }

    Text {
        id: glyphText
        anchors.left: parent.left
        anchors.leftMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        text: root.glyph
        color: root.material.textDim
        font.family: root.material.tokens.value("iconFontFamily", "JetBrainsMonoNL Nerd Font")
        font.pixelSize: 15
    }

    TextInput {
        id: input
        anchors.left: glyphText.right
        anchors.leftMargin: 6
        anchors.right: clearButton.left
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        clip: true
        color: root.material.textMain
        selectionColor: root.accent
        selectedTextColor: "white"
        font: root.material.typography.font("label")
        renderType: Text.NativeRendering
        Keys.onEscapePressed: {
            if (text !== "")
                text = ""
            else
                root.escapePressed()
        }

        TypographyText {
            anchors.fill: parent
            verticalAlignment: Text.AlignVCenter
            visible: input.text === "" && !input.preeditText
            typography: root.material.typography
            typographyRole: "label"
            text: root.placeholderText
            color: root.material.textDim
        }
    }

    // Clear button, shown once something is typed.
    Rectangle {
        id: clearButton
        anchors.right: parent.right
        anchors.rightMargin: 7
        anchors.verticalCenter: parent.verticalCenter
        width: 15
        height: 15
        radius: 7.5
        color: root.material.textDim
        opacity: input.text !== "" ? 0.8 : 0
        scale: input.text !== "" ? 1 : 0.5
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: 140 } }
        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
        Text {
            anchors.centerIn: parent
            text: "✕"
            color: root.material.isLight ? "white" : "#1c1c1e"
            font { pixelSize: 8; bold: true }
        }
        MouseArea {
            anchors.fill: parent
            anchors.margins: -4
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                input.text = ""
                input.forceActiveFocus()
            }
        }
    }
}
