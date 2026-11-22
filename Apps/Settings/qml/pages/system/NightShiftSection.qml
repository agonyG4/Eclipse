import QtQuick
import QtQuick.Layouts
import "../../components" as Components
import "../../components/controls" as Controls
import "../../components/form" as Form

// Night Shift controls for the Display page. The Rust controller persists
// night-shift.json; Typhon's astrea-nightshift daemon applies the schedule.
ColumnLayout {
    id: root
    objectName: "nightShiftSection"
    Layout.fillWidth: true
    spacing: 0

    readonly property var controller: typeof SettingsController !== "undefined" && SettingsController
        ? SettingsController.nightShift : null
    readonly property var scheduleKeys: ["sunset_sunrise", "custom", "always"]
    readonly property var scheduleOptions: [
        I18n.tr("settings.display.night_shift.schedule.sunset_sunrise", "Sunset to sunrise"),
        I18n.tr("settings.display.night_shift.schedule.custom", "Custom"),
        I18n.tr("settings.display.night_shift.schedule.always", "Always on")
    ]
    readonly property real maxKelvin: 6500
    readonly property real minKelvin: 1900

    property var config: ({})
    readonly property bool nightEnabled: config.enabled === true
    readonly property string schedule: config.schedule || "sunset_sunrise"
    readonly property real kelvin: typeof config.kelvin === "number" ? config.kelvin : 3400

    function reload() {
        if (!controller)
            return
        try {
            config = JSON.parse(controller.stateJson)
        } catch (error) {
            config = ({})
        }
    }

    // Send the full configuration with one field changed.
    function change(key, value) {
        if (!controller)
            return
        var next = JSON.parse(JSON.stringify(config))
        next[key] = value
        controller.apply(JSON.stringify(next))
    }

    function coordinate(text) {
        var trimmed = String(text).trim()
        return trimmed === "" ? null : Number(trimmed.replace(",", "."))
    }

    Component.onCompleted: reload()
    Connections {
        target: root.controller
        function onStateChanged() { root.reload() }
    }

    Form.SectionHeader {
        text: I18n.tr("settings.display.night_shift.header", "NIGHT SHIFT")
        Layout.topMargin: 24
        Layout.bottomMargin: 12
    }

    Form.FormCard {
        Layout.fillWidth: true
        Layout.bottomMargin: 24

        Form.SettingRow {
            label: I18n.tr("settings.display.night_shift.label", "Night Shift")
            sublabel: I18n.tr("settings.display.night_shift.sublabel", "Warm the display colors in the evening")
            isLast: !root.nightEnabled

            Controls.ToggleSwitch {
                objectName: "nightShiftToggle"
                checked: root.nightEnabled
                enabled: Boolean(root.controller)
                onToggled: targetChecked => root.change("enabled", targetChecked)
            }
        }

        Form.SettingRow {
            visible: root.nightEnabled
            label: I18n.tr("settings.display.night_shift.schedule", "Schedule")
            isLast: root.schedule === "always"

            Controls.SelectButton {
                objectName: "nightShiftSchedule"
                width: 180
                label: root.scheduleOptions[Math.max(0, root.scheduleKeys.indexOf(root.schedule))]
                options: root.scheduleOptions
                selectedIndex: Math.max(0, root.scheduleKeys.indexOf(root.schedule))
                onSelected: index => root.change("schedule", root.scheduleKeys[index])
            }
        }

        Form.SettingRow {
            visible: root.nightEnabled && root.schedule === "custom"
            label: I18n.tr("settings.display.night_shift.from", "From")
            sublabel: I18n.tr("settings.display.night_shift.time_format", "24-hour time, HH:MM")

            Controls.FormTextField {
                objectName: "nightShiftFrom"
                width: 120
                text: root.config.from || ""
                onEditingFinished: root.change("from", text.trim())
            }
        }

        Form.SettingRow {
            visible: root.nightEnabled && root.schedule === "custom"
            label: I18n.tr("settings.display.night_shift.to", "To")
            sublabel: I18n.tr("settings.display.night_shift.time_format", "24-hour time, HH:MM")
            isLast: true

            Controls.FormTextField {
                objectName: "nightShiftTo"
                width: 120
                text: root.config.to || ""
                onEditingFinished: root.change("to", text.trim())
            }
        }

        Form.SettingRow {
            visible: root.nightEnabled && root.schedule === "sunset_sunrise"
            label: I18n.tr("settings.display.night_shift.latitude", "Latitude")
            sublabel: I18n.tr("settings.display.night_shift.degrees_north", "Degrees north, for example -23.55")

            Controls.FormTextField {
                objectName: "nightShiftLatitude"
                width: 120
                text: root.config.latitude === null || root.config.latitude === undefined
                    ? "" : String(root.config.latitude)
                onEditingFinished: root.change("latitude", root.coordinate(text))
            }
        }

        Form.SettingRow {
            visible: root.nightEnabled && root.schedule === "sunset_sunrise"
            label: I18n.tr("settings.display.night_shift.longitude", "Longitude")
            sublabel: I18n.tr("settings.display.night_shift.degrees_east", "Degrees east, for example -46.63")
            isLast: true

            Controls.FormTextField {
                objectName: "nightShiftLongitude"
                width: 120
                text: root.config.longitude === null || root.config.longitude === undefined
                    ? "" : String(root.config.longitude)
                onEditingFinished: root.change("longitude", root.coordinate(text))
            }
        }

        Form.SettingRow {
            visible: root.nightEnabled
            label: I18n.tr("settings.display.night_shift.warmth", "Color temperature")
            sublabel: I18n.tr("settings.display.night_shift.warmth_hint", "Warmest color reached at night")
            isLast: true

            Controls.Slider {
                objectName: "nightShiftWarmth"
                width: 260
                from: 0
                to: root.maxKelvin - root.minKelvin
                stepSize: 50
                // Right is warmer: the slider runs opposite to kelvin.
                value: root.maxKelvin - root.kelvin
                showValueLabel: true
                valueText: Math.round(root.kelvin) + " K"
                onPressedChanged: if (!pressed) warmthCommit.restart()
                onMoved: warmthCommit.restart()
                Timer {
                    id: warmthCommit
                    interval: 350
                    onTriggered: root.change("kelvin", root.maxKelvin - parent.value)
                }
            }
        }
    }

    Text {
        visible: Boolean(root.controller) && root.controller.lastError !== ""
        objectName: "nightShiftError"
        Layout.fillWidth: true
        Layout.bottomMargin: 24
        text: root.controller ? root.controller.lastError : ""
        textFormat: Text.PlainText
        color: Components.Theme.errorColor
        font.family: Components.Theme.typography.role("caption").family
        font.pixelSize: Components.Theme.typography.role("caption").pixelSize
        wrapMode: Text.WordWrap
    }
}
