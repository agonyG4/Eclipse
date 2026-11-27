import QtQuick

// The audio devices of one direction (an AudioOutputModel), shown only when
// there is a choice to make: two or more. The default one is highlighted and
// a click makes another the default.
Column {
    id: root

    ShellBarTheme { id: theme }

    property string title: ""
    property var model: null
    property string glyph: "󰓃"
    readonly property int count: deviceRepeater.count

    signal chosen(int nodeId)

    width: parent ? parent.width : 0
    spacing: theme.spacingMicro
    visible: count >= 2

    Rectangle {
        width: parent.width
        height: 1
        color: theme.shellSeparator
    }

    Item { width: 1; height: theme.spacingSmall }

    Text {
        text: root.title
        color: theme.shellTextSecondary
        font: theme.typography.font("caption")
        leftPadding: 4
        bottomPadding: theme.spacingMicro
    }

    Repeater {
        id: deviceRepeater
        model: root.model

        delegate: MenuItem {
            required property int nodeId
            required property string displayName
            required property bool isDefault

            objectName: root.objectName + "Row"
            width: root.width
            icon: isDefault ? "󰄬" : root.glyph
            text: displayName
            selected: isDefault
            textColor: isDefault ? theme.shellTextActive : theme.shellTextSecondary
            Accessible.role: Accessible.RadioButton
            Accessible.name: displayName
            Accessible.checked: isDefault
            onClicked: if (!isDefault) root.chosen(nodeId)
        }
    }
}
