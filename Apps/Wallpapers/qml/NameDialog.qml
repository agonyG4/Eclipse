import QtQuick
import QtQuick.Layouts
import Astrea.Shared as Shared

// Asks for a group name; calls back with the trimmed text.
Shared.AppDialog {
    id: root

    property var callback: null

    function ask(title, initial, done) {
        root.title = title
        root.callback = done
        field.text = initial
        open()
    }

    width: 360
    acceptText: "Save"
    acceptEnabled: field.text.trim() !== ""
    onOpened: {
        field.forceActiveFocus()
        field.selectAll()
    }
    onAccepted: {
        const name = field.text.trim()
        if (name !== "" && root.callback)
            root.callback(name)
    }

    Shared.AppTextField {
        id: field
        Layout.fillWidth: true
        theme: root.theme
        placeholderText: "Group name"
        maximumLength: 128
        onAccepted: if (root.acceptEnabled) root.accept()
    }
}
