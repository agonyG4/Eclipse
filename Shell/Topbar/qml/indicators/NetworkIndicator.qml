import QtQuick
import "../components"

TopbarIndicator {
    id: root

    ShellBarTheme { id: theme }

    property var networkService: null
    // "icon" or "name" (icon and connection name).
    property string variant: "icon"
    readonly property bool showName: variant === "name"
    objectName: "networkIndicator"
    fixedWidth: showName ? 0 : 28
    height: 34
    spacing: 4

    readonly property bool netConnected: Boolean(root.networkService
        && root.networkService.available !== false
        && root.networkService.connected)
    readonly property int netType: root.netConnected && root.networkService
        ? root.networkService.connectionType : 0
    readonly property bool wifiAvailable: Boolean(root.networkService && root.networkService.wifiAvailable)

    Text {
        id: icon
        objectName: "networkIcon"
        visible: !appleIcon.hasIcon
        text: !root.netConnected ? "󰖪"
            : root.netType === 1 ? "󰖩" : "󰈀"
        color: !root.netConnected ? theme.shellIconWarning : theme.shellIconMain
        font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
        Behavior on color { ColorAnimation { duration: theme.animationFast } }
    }

    AppleIcon {
        id: appleIcon
        objectName: "networkAppleIcon"
        width: 16
        height: 16
        iconKey: !root.netConnected ? "wifi-off"
            : root.netType === 1 ? "wifi" : "wired"
        foreground: !root.netConnected ? theme.shellIconWarning
            : theme.isLight ? theme.shellTextActive : "#ffffff"
    }

    Text {
        objectName: "networkName"
        visible: root.showName
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        width: Math.min(implicitWidth, 120)
        elide: Text.ElideRight
        text: !root.netConnected ? "Not Connected"
            : (root.networkService && root.networkService.connectionName !== ""
               ? root.networkService.connectionName : "Connected")
        color: theme.shellTextActive
        font: theme.typography.font("label")
        renderType: Text.NativeRendering
    }
}
