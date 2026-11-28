import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects

// A modal Astrea dialog: a title, an optional message, optional custom
// content, and Cancel/confirm capsules. Use accepted()/rejected() from Dialog.
// Set `acceptText` to "" for an informational dialog with one button.
Dialog {
    id: root

    property var theme: AppThemeDefault
    property string message: ""
    property string acceptText: "OK"
    property string rejectText: "Cancel"
    property bool destructive: false
    property bool acceptEnabled: true
    default property alias content: extra.data

    modal: true
    focus: true
    width: 380
    // The title is drawn in the content; the style's header bar is unused.
    header: null
    padding: root.theme.spacingXLarge
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    anchors.centerIn: Overlay.overlay
    // Cards are translucent tints meant for a window surface, so a floating
    // dialog uses the opaque popup material and dims what is behind it.
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, root.theme.isLight ? 0.18 : 0.42) }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: root.theme.animationNormal; easing: Motion.curve("curves.standard") }
            NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: root.theme.animationNormal; easing: Motion.curve("curves.enter") }
        }
    }
    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: root.theme.animationFast; easing: Motion.curve("curves.exit") }
            NumberAnimation { property: "scale"; from: 1; to: 0.97; duration: root.theme.animationFast; easing: Motion.curve("curves.exit") }
        }
    }

    background: Rectangle {
        radius: root.theme.cornerRadiusLarge
        color: Qt.rgba(root.theme.popupBg.r, root.theme.popupBg.g, root.theme.popupBg.b, 1)
        border.width: 1
        border.color: root.theme.isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.10)
        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Qt.rgba(0, 0, 0, root.theme.isLight ? 0.22 : 0.6)
            shadowBlur: 1.5
            shadowVerticalOffset: 8
        }
    }

    contentItem: ColumnLayout {
        spacing: root.theme.spacingMedium

        Text {
            Layout.fillWidth: true
            visible: root.title !== ""
            text: root.title
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: root.theme.textPrimary
            font.family: root.theme.typography.role("label").family
            font.pixelSize: root.theme.typography.role("title").pixelSize
            font.weight: root.theme.fontWeightDemiBold
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Text {
            Layout.fillWidth: true
            visible: root.message !== ""
            text: root.message
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: root.theme.textSecondary
            font.family: root.theme.typography.role("body").family
            font.pixelSize: root.theme.typography.role("body").pixelSize
            lineHeight: root.theme.typography.role("body").lineHeight
            lineHeightMode: Text.ProportionalHeight
        }
        ColumnLayout {
            id: extra
            Layout.fillWidth: true
            visible: children.length > 0
            spacing: root.theme.spacingSmall
        }
    }

    footer: Item {
        implicitHeight: buttons.implicitHeight + root.theme.spacingXLarge
        RowLayout {
            id: buttons
            anchors { left: parent.left; right: parent.right; top: parent.top
                      leftMargin: root.theme.spacingXLarge; rightMargin: root.theme.spacingXLarge }
            spacing: root.theme.spacingSmall
            Item { Layout.fillWidth: true }
            // Capsules take focus when enabled; in a dialog that would pull
            // focus out of a field as soon as its input makes Save valid.
            AppButtonCapsule {
                theme: root.theme
                focus: false
                visible: root.rejectText !== ""
                label: root.rejectText
                onClicked: root.reject()
            }
            AppButtonCapsule {
                theme: root.theme
                visible: root.acceptText !== ""
                focus: false
                label: root.acceptText
                primary: true
                danger: root.destructive
                enabled: root.acceptEnabled
                onClicked: root.accept()
            }
        }
    }
}
