import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    property var theme: AppThemeDefault

    property alias text: field.text
    property alias placeholderText: field.placeholderText
    property alias selectedText: field.selectedText
    property alias echoMode: field.echoMode
    // Embedded fields inherit the surrounding surface instead of drawing a second capsule.
    property bool embedded: false
    property bool showSearchIcon: true
    property bool showClearButton: true
    property bool clearOnEscape: true
    property bool selectAllOnFocus: false
    property string iconText: "⌕"
    property color accent: root.theme.accent
    property color textPrimary: root.theme.textPrimary
    property color textSecondary: root.theme.textSecondary
    property color textTertiary: root.theme.textTertiary
    property color surfaceColor: root.theme.cardBg
    property color borderColor: root.theme.cardBorder
    property int controlHeight: 40

    signal textEdited(string text)
    signal accepted(string text)
    signal cleared()
    signal escapePressed()

    implicitHeight: controlHeight
    implicitWidth: 260

    function focusField(selectText) {
        field.forceActiveFocus()
        if (selectText)
            field.selectAll()
    }

    Rectangle {
        id: frame

        anchors.fill: parent
        radius: root.theme.controlRadius + 3
        color: root.embedded ? "transparent" : area.pressed
            ? frame.pressedBg
            : (area.containsMouse || field.activeFocus ? frame.hoverBg : root.surfaceColor)
        border.width: root.embedded ? 0 : 1
        border.color: field.activeFocus ? root.accent : root.borderColor

        readonly property color hoverBg: root.theme.themeMode === 1
            ? Qt.rgba(0, 0, 0, 0.045)
            : Qt.rgba(1, 1, 1, 0.08)
        readonly property color pressedBg: root.theme.themeMode === 1
            ? Qt.rgba(0, 0, 0, 0.065)
            : Qt.rgba(1, 1, 1, 0.11)

        Behavior on color { ColorAnimation { duration: root.theme.animationFast } }
        Behavior on border.color { ColorAnimation { duration: root.theme.animationFast } }

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.IBeamCursor
            acceptedButtons: Qt.LeftButton
            onPressed: mouse => {
                mouse.accepted = false
                field.forceActiveFocus()
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.embedded ? 2 : 13
            anchors.rightMargin: 8
            spacing: 8

            Text {
                visible: root.showSearchIcon
                text: root.iconText
                color: field.activeFocus ? root.accent : root.textTertiary
                font.family: root.theme.typography.role("label").family
                font.pixelSize: root.theme.typography.role("label").pixelSize
                lineHeight: root.theme.typography.role("label").lineHeight
                lineHeightMode: Text.ProportionalHeight
                font.letterSpacing: root.theme.typography.role("label").letterSpacing
                font.weight: root.theme.typography.role("label").weight
                verticalAlignment: Text.AlignVCenter
                Layout.alignment: Qt.AlignVCenter

                Behavior on color { ColorAnimation { duration: root.theme.animationFast } }
            }

            TextField {
                id: field

                Layout.fillWidth: true
                Layout.fillHeight: true
                selectByMouse: true
                selectedTextColor: root.theme.accentForeground
                selectionColor: root.accent
                color: root.textPrimary
                placeholderTextColor: root.textTertiary
                background: null
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.fontSizeNormal
                font.weight: root.theme.fontWeightMedium
                verticalAlignment: TextInput.AlignVCenter
                leftPadding: 0
                rightPadding: 0

                onTextEdited: root.textEdited(text)
                onAccepted: root.accepted(text)
                onActiveFocusChanged: {
                    if (activeFocus && root.selectAllOnFocus)
                        Qt.callLater(selectAll)
                }

                Keys.onPressed: event => {
                    if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_A) {
                        field.selectAll()
                        event.accepted = true
                        return
                    }
                    if (event.key === Qt.Key_Escape) {
                        if (root.clearOnEscape && field.text !== "") {
                            field.text = ""
                            root.textEdited("")
                            root.cleared()
                        }
                        root.escapePressed()
                        event.accepted = true
                    }
                }
            }

            Rectangle {
                visible: root.showClearButton && field.text !== ""
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                radius: 12
                color: clearArea.pressed
                    ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.22)
                    : (clearArea.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent")

                Behavior on color { ColorAnimation { duration: root.theme.animationFast } }

                Text {
                    anchors.centerIn: parent
                    text: "×"
                    color: clearArea.containsMouse ? root.textPrimary : root.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 16
                    font.weight: root.theme.fontWeightDemiBold
                }

                MouseArea {
                    id: clearArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        field.text = ""
                        field.forceActiveFocus()
                        root.textEdited("")
                        root.cleared()
                    }
                }
            }
        }
    }
}
