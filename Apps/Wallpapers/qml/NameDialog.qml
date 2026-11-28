import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared

// Asks for a group name; calls back with the trimmed text.
Item {
    id: root

    property var theme
    property string title: ""
    property var callback: null

    function ask(title, initial, done) {
        root.title = title
        root.callback = done
        field.text = initial
        popup.open()
        field.forceActiveFocus()
        field.selectAll()
    }

    function accept() {
        const name = field.text.trim()
        if (name === "")
            return
        popup.close()
        if (root.callback)
            root.callback(name)
    }

    Popup {
        id: popup
        anchors.centerIn: parent
        width: 340
        padding: 18
        modal: true
        focus: true
        background: Rectangle {
            radius: 14
            color: root.theme.popupBg
            border.width: 1
            border.color: root.theme.cardBorder
        }
        contentItem: ColumnLayout {
            spacing: 12
            Shared.TitleText {
                text: root.title
                color: root.theme.textPrimary
                font.pixelSize: root.theme.fontSizeTitle
                font.weight: root.theme.fontWeightBold
            }
            TextField {
                id: field
                Layout.fillWidth: true
                placeholderText: "Group name"
                maximumLength: 128
                onAccepted: root.accept()
                color: root.theme.textPrimary
                placeholderTextColor: root.theme.textTertiary
                background: Rectangle {
                    implicitHeight: 34
                    radius: root.theme.controlRadius
                    color: root.theme.controlSubtleFill
                    border.width: 1
                    border.color: field.activeFocus ? root.theme.accent : root.theme.cardBorder
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Shared.AppButton { theme: root.theme; flat: true; text: "Cancel"; onClicked: popup.close() }
                Shared.AppButton {
                    theme: root.theme
                    primary: true
                    text: "Save"
                    enabled: field.text.trim() !== ""
                    onClicked: root.accept()
                }
            }
        }
    }
}
