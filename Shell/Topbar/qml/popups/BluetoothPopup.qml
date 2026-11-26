import Astrea.System 1.0
import QtQuick
import Astrea.Shared as MotionShared
import "../components"

PopupCard {
    id: root

    ShellBarTheme { id: theme }

    property var bluetoothService: null
    readonly property bool available: Boolean(root.bluetoothService
                                             && root.bluetoothService.available
                                             && root.bluetoothService.adapterAvailable)
    readonly property bool powered: root.available
        && Boolean(root.bluetoothService && root.bluetoothService.powered)
    readonly property bool scanning: root.available
        && Boolean(root.bluetoothService && root.bluetoothService.scanning)
    readonly property bool powerPending: Boolean(root.bluetoothService && root.bluetoothService.powerPending)
    readonly property var devicesModel: root.bluetoothService && root.powered
        ? root.bluetoothService.devicesModel : null

    function deviceNameOrFallback(name, kind) {
        const cleanName = String(name || "").trim()
        if (cleanName.length > 0)
            return cleanName

        switch (kind) {
        case System.BluetoothDeviceKind.Audio:
            return "Bluetooth audio device"
        case System.BluetoothDeviceKind.Headset:
            return "Bluetooth headset"
        case System.BluetoothDeviceKind.Headphones:
            return "Bluetooth headphones"
        case System.BluetoothDeviceKind.Speaker:
            return "Bluetooth speaker"
        case System.BluetoothDeviceKind.Keyboard:
            return "Bluetooth keyboard"
        case System.BluetoothDeviceKind.Mouse:
            return "Bluetooth mouse"
        case System.BluetoothDeviceKind.Gamepad:
            return "Bluetooth controller"
        case System.BluetoothDeviceKind.Phone:
            return "Phone"
        case System.BluetoothDeviceKind.Computer:
            return "Computer"
        case System.BluetoothDeviceKind.Tablet:
            return "Tablet"
        case System.BluetoothDeviceKind.Printer:
            return "Bluetooth printer"
        case System.BluetoothDeviceKind.Camera:
            return "Bluetooth camera"
        case System.BluetoothDeviceKind.Network:
            return "Bluetooth network device"
        default:
            return "Bluetooth device"
        }
    }

    objectName: "bluetoothPopupCard"
    implicitWidth: 280
    cardPadding: 18
    contentSpacing: 14

    onVisibleChanged: {
        if (!root.bluetoothService)
            return
        if (visible && root.powered && root.bluetoothService.requestScan)
            root.bluetoothService.requestScan("bluetooth-popup")
        else if (!visible && root.bluetoothService.releaseScan)
            root.bluetoothService.releaseScan("bluetooth-popup")
    }

    PopupHeader {
        title: "Bluetooth"
        trailingWidth: 44
        trailingHeight: 24

        Rectangle {
            anchors.centerIn: parent
            width: 44
            height: 24
            radius: height / 2
            color: root.powered ? Qt.rgba(0.20, 0.60, 1.0, 0.30)
                                : Qt.rgba(1, 1, 1, 0.07)
            border.width: 1
            border.color: root.powered ? Qt.rgba(0.20, 0.60, 1.0, 0.50)
                                       : Qt.rgba(1, 1, 1, 0.08)
            opacity: root.powerPending ? 0.55 : 1

            Text {
                anchors.centerIn: parent
                visible: !applePower.hasIcon
                text: root.powerPending ? "󰑐" : "󰂯"
                color: root.powered ? theme.shellIconAccent : theme.shellIconMuted
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
                RotationAnimation on rotation {
                    running: root.powerPending && theme.animationPulse > 0
                    from: 0
                    to: 360
                    duration: theme.animationPulse
                    loops: Animation.Infinite
                }
            }

            AppleIcon {
                id: applePower
                anchors.centerIn: parent
                width: 14
                height: 14
                iconKey: root.powerPending ? "refresh" : "bluetooth"
                foreground: root.powered ? theme.shellIconAccent : theme.shellIconMuted
                RotationAnimation on rotation {
                    running: root.powerPending && theme.animationPulse > 0
                    from: 0
                    to: 360
                    duration: theme.animationPulse
                    loops: Animation.Infinite
                }
            }

            MouseArea {
                anchors.fill: parent
                enabled: root.available && !root.powerPending
                cursorShape: Qt.PointingHandCursor
                onClicked: root.bluetoothService.setPowered(!root.powered)
            }
        }
    }

    Text {
        visible: !root.available || !root.powered
        width: parent.width
        height: 36
        text: !root.available ? "Bluetooth unavailable" : "Bluetooth off"
        color: theme.shellTextSecondary
        font: theme.typography.font("caption")
        lineHeight: theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
        renderType: Text.NativeRendering
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
    }

    Text {
        id: pairedSection
        objectName: "pairedSection"
        visible: root.powered && pairedRows.height > 0
        width: parent.width
        text: "Paired devices"
        color: theme.shellTextSecondary
        font: theme.typography.font("caption")
        lineHeight: theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
        renderType: Text.NativeRendering
        bottomPadding: 2
    }

    Column {
        id: pairedRows
        objectName: "pairedRows"
        width: parent.width
        spacing: 2
        height: childrenRect.height

        Repeater {
            model: root.devicesModel
            delegate: BluetoothDeviceRow { showPaired: true }
        }
    }

    Text {
        visible: root.powered && pairedRows.height === 0 && availableRows.height === 0
        width: parent.width
        height: 36
        text: "No paired devices"
        color: theme.shellTextSecondary
        font: theme.typography.font("caption")
        lineHeight: theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
        renderType: Text.NativeRendering
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
    }

    Rectangle {
        id: deviceScanSeparator
        objectName: "deviceScanSeparator"
        visible: root.powered
        width: parent.width
        height: 1
        color: theme.shellSeparator
    }

    Rectangle {
        id: scanAction
        objectName: "scanAction"
        visible: root.powered
        width: parent.width
        height: 32
        radius: theme.shellControlRadius
        color: root.scanning
            ? Qt.rgba(0.20, 0.60, 1.0, 0.10)
            : scanMouse.containsMouse ? theme.shellSeparator : "transparent"
        border.width: root.scanning ? 1 : 0
        border.color: Qt.rgba(0.20, 0.60, 1.0, 0.25)
        Behavior on color { ColorAnimation { duration: theme.animationFast } }

        Row {
            anchors.centerIn: parent
            spacing: theme.spacingSmall

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.scanning ? "󰑐" : "󰍉"
                visible: !appleScan.hasIcon
                color: root.scanning ? theme.shellIconAccent : theme.shellTextSecondary
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
                RotationAnimation on rotation {
                    running: root.scanning && theme.animationSpin > 0
                    from: 0
                    to: 360
                    duration: theme.animationSpin
                    loops: Animation.Infinite
                }
            }

            AppleIcon {
                id: appleScan
                anchors.verticalCenter: parent.verticalCenter
                iconKey: root.scanning ? "refresh" : "search"
                foreground: root.scanning ? theme.shellIconAccent
                    : theme.isLight ? theme.shellTextSecondary : "#ffffff"
                RotationAnimation on rotation {
                    running: root.scanning && appleScan.visible && theme.animationSpin > 0
                    from: 0
                    to: 360
                    duration: theme.animationSpin
                    loops: Animation.Infinite
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.scanning ? "Searching…" : "Search for devices"
                color: root.scanning ? theme.shellIconAccent : theme.shellTextDim
                font: theme.typography.font("caption")
                lineHeight: theme.typography.role("caption").lineHeight
                lineHeightMode: Text.ProportionalHeight
                renderType: Text.NativeRendering
            }
        }

        MouseArea {
            id: scanMouse
            anchors.fill: parent
            enabled: root.available && root.powered && !root.scanning
            hoverEnabled: enabled
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: root.bluetoothService.requestScan("bluetooth-popup")
        }
    }

    Text {
        id: availableSection
        objectName: "availableSection"
        visible: root.powered && availableRows.height > 0
        width: parent.width
        text: "Available devices"
        color: theme.shellTextSecondary
        font: theme.typography.font("caption")
        lineHeight: theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
        renderType: Text.NativeRendering
        bottomPadding: 2
    }

    Column {
        id: availableRows
        objectName: "availableRows"
        width: parent.width
        spacing: 2
        height: childrenRect.height

        Repeater {
            model: root.devicesModel
            delegate: BluetoothDeviceRow { showPaired: false }
        }
    }

    component BluetoothDeviceRow: Rectangle {
        id: deviceRow
        required property string name
        required property int deviceKind
        required property string objectPath
        required property bool paired
        required property bool connected
        required property int rssi
        required property int batteryPercent
        property bool showPaired: true
        readonly property string displayName:
            root.deviceNameOrFallback(name, deviceKind)

        objectName: showPaired ? "pairedDeviceRow" : "availableDeviceRow"
        width: root.width
        height: (paired === showPaired) ? 38 : 0
        visible: paired === showPaired
        radius: theme.shellControlRadius
        color: connected ? Qt.rgba(0.20, 0.60, 1.0, 0.12)
                          : rowMouse.containsMouse ? theme.shellSeparator : "transparent"
        border.width: connected ? 1 : 0
        border.color: Qt.rgba(0.20, 0.60, 1.0, 0.25)

        Row {
            anchors.fill: parent
            anchors.leftMargin: theme.spacingMedium
            anchors.rightMargin: theme.spacingMedium
            spacing: theme.spacingMedium

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: paired ? "󰂱" : "󰂴"
                visible: !appleDevice.hasIcon
                color: connected ? theme.shellIconAccent : theme.shellIconMain
                font { family: theme.iconFontFamily; pixelSize: theme.fontSizeIcon }
            }

            AppleIcon {
                id: appleDevice
                anchors.verticalCenter: parent.verticalCenter
                iconKey: paired ? "check" : "bluetooth"
                foreground: connected ? theme.shellIconAccent
                    : theme.isLight ? theme.shellIconMain : "#ffffff"
            }

            Text {
                objectName: "deviceNameText"
                anchors.verticalCenter: parent.verticalCenter
                text: deviceRow.displayName
                textFormat: Text.PlainText
                color: connected ? theme.shellTextActive : theme.shellTextSecondary
                width: parent.width - 28 - theme.spacingMedium
                    - (deviceStatus.visible
                        ? deviceStatus.implicitWidth + theme.spacingMedium : 0)
                elide: Text.ElideRight
                font: theme.typography.font("body")
                lineHeight: theme.typography.role("body").lineHeight
                lineHeightMode: Text.ProportionalHeight
                renderType: Text.NativeRendering
            }

            Item {
                id: deviceStatusSlot
                width: deviceStatus.visible ? deviceStatus.implicitWidth : 0
                height: parent.height

                Text {
                    id: deviceStatus
                    anchors.centerIn: parent
                    visible: batteryPercent >= 0 || rssi !== -1
                    text: batteryPercent >= 0
                        ? batteryPercent + "%"
                          + (rssi !== -1 ? " · " + rssi + " dBm" : "")
                        : rssi + " dBm"
                    color: connected ? theme.shellTextLight : theme.shellTextDim
                    font: theme.typography.font("caption")
                    lineHeight: theme.typography.role("caption").lineHeight
                    lineHeightMode: Text.ProportionalHeight
                    renderType: Text.NativeRendering
                }
            }
        }

        MouseArea {
            id: rowMouse
            objectName: "deviceMouse"
            anchors.fill: parent
            enabled: paired
            hoverEnabled: enabled
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: connected
                ? root.bluetoothService.disconnectDevice(objectPath)
                : root.bluetoothService.connectDevice(objectPath)
        }
    }
}
