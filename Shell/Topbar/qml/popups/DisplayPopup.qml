import QtQuick
import "../components"

// Display popover, like the Display module of the macOS Control Center:
// monitor brightness (DDC/CI), Dark Mode and adaptive sync (VRR).
PopupCard {
    id: root
    objectName: "displayPopup"
    implicitWidth: 300
    cardPadding: 18
    contentSpacing: 14

    property var displayControls: null
    property var themeController: null

    readonly property bool brightnessAvailable: Boolean(displayControls
        && displayControls.brightnessAvailable)
    readonly property bool brightnessReady: brightnessAvailable && displayControls.brightnessReady
    readonly property bool darkMode: Boolean(themeController) && themeController.themeMode === 0
    readonly property bool vrrAvailable: Boolean(displayControls && displayControls.vrrAvailable)
    readonly property bool vrrEnabled: vrrAvailable && displayControls.vrrEnabled
    readonly property string vrrPolicy: displayControls ? displayControls.vrrPolicy : "auto"

    onVisibleChanged: if (visible && displayControls) displayControls.refresh()
    Component.onCompleted: if (displayControls) displayControls.refresh()

    ShellBarTheme { id: theme }

    PopupHeader {
        title: qsTr("Display")
        icon: "󰍹"
    }

    Column {
        width: parent.width
        spacing: theme.spacingSmall

        Text {
            text: qsTr("Brightness")
            color: theme.shellTextSecondary
            font: theme.typography.font("caption")
        }

        Row {
            width: parent.width
            spacing: theme.spacingMedium

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "󰃞"
                color: Qt.rgba(1, 1, 1, 0.30)
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
            }

            PopupLevelSlider {
                objectName: "displayBrightnessSlider"
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 2 * (theme.fontSizeIcon + parent.spacing)
                height: 30
                enabled: root.brightnessAvailable
                value: root.brightnessReady ? root.displayControls.brightness : 0
                muted: !root.brightnessReady
                wheelStep: 5
                Accessible.role: Accessible.Slider
                Accessible.name: qsTr("Display brightness")
                onMoved: next => root.displayControls.setBrightness(next)
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "󰃠"
                color: Qt.rgba(1, 1, 1, 0.30)
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
            }
        }

        Text {
            objectName: "displayBrightnessStatus"
            visible: !root.brightnessReady
            width: parent.width
            wrapMode: Text.WordWrap
            text: root.brightnessAvailable ? qsTr("Reading the monitor…")
                : root.displayControls && root.displayControls.brightnessError !== ""
                    ? qsTr("Brightness unavailable: %1").arg(root.displayControls.brightnessError)
                    : qsTr("Brightness needs a monitor with DDC/CI.")
            color: theme.shellTextDim
            font: theme.typography.font("caption")
        }
    }

    Row {
        width: parent.width
        spacing: theme.spacingMedium

        DisplayToggleTile {
            objectName: "displayDarkModeToggle"
            width: (parent.width - parent.spacing) / 2
            glyph: "󰖔"
            title: qsTr("Dark Mode")
            subtitle: root.darkMode ? qsTr("On") : qsTr("Off")
            checked: root.darkMode
            enabled: Boolean(root.themeController)
            onToggled: root.themeController.persistThemePreference(root.darkMode ? "light" : "dark")
        }

        DisplayToggleTile {
            objectName: "displayVrrToggle"
            width: (parent.width - parent.spacing) / 2
            glyph: "󰓅"
            title: qsTr("VRR")
            subtitle: !root.vrrAvailable ? qsTr("Unavailable")
                : root.vrrPolicy === "on" ? qsTr("Always")
                : root.vrrPolicy === "auto" ? qsTr("Fullscreen") : qsTr("Off")
            checked: root.vrrEnabled
            enabled: root.vrrAvailable
            onToggled: root.displayControls.setVrrEnabled(!root.vrrEnabled)
        }
    }

    component DisplayToggleTile: Rectangle {
        id: tile

        property string glyph: ""
        property string title: ""
        property string subtitle: ""
        property bool checked: false
        signal toggled()

        height: 52
        radius: theme.shellRadiusLarge
        color: tileMouse.containsMouse && tile.enabled ? theme.shellHover : Qt.rgba(1, 1, 1, 0.06)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.08)
        opacity: tile.enabled ? 1 : 0.5
        Accessible.role: Accessible.CheckBox
        Accessible.name: tile.title
        Accessible.checked: tile.checked
        Accessible.onPressAction: if (tile.enabled) tile.toggled()
        Behavior on color { ColorAnimation { duration: theme.animationFast } }

        Rectangle {
            id: bubble
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 30
            height: 30
            radius: 15
            color: tile.checked ? "#0a84ff" : Qt.rgba(1, 1, 1, 0.12)
            Behavior on color { ColorAnimation { duration: theme.animationFast } }

            Text {
                anchors.centerIn: parent
                text: tile.glyph
                color: tile.checked ? "#ffffff" : theme.shellIconMain
                font { family: theme.iconFontFamily; pixelSize: 15 }
            }
        }

        Column {
            anchors.left: bubble.right
            anchors.leftMargin: 8
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 1

            Text {
                width: parent.width
                elide: Text.ElideRight
                text: tile.title
                color: theme.shellTextActive
                font: theme.typography.font("label")
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: tile.subtitle
                color: theme.shellTextSecondary
                font: theme.typography.font("caption")
            }
        }

        MouseArea {
            id: tileMouse
            anchors.fill: parent
            enabled: tile.enabled
            hoverEnabled: enabled
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: tile.toggled()
        }
    }
}
