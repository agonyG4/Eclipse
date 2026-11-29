import QtQuick
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Settings of the animated wallpaper engine (stored in Waywallen's own
// configuration) and the app's desktop-picture preference.
Shared.AppDialog {
    id: root

    property var settings: ({})
    readonly property var rates: settings.frameRates || [30]
    readonly property var actions: settings.actions || ["none", "pause", "stop"]
    readonly property var actionLabels: ({ none: "Keep playing", pause: "Pause", stop: "Stop" })
    readonly property var situations: [
        { key: "fullscreen", label: "An app is fullscreen" },
        { key: "maximized", label: "An app is maximized" },
        { key: "focused", label: "An app has focus" },
        { key: "on_battery", label: "On battery" }
    ]

    // Edited copy; written back only on Save.
    property int fps: 30
    property bool audio: true
    property int volume: 100
    property var behavior: ({})
    property bool frameAsPicture: true

    function edit() {
        const engine = root.settings.engine || {}
        root.fps = engine.fps || 30
        root.audio = engine.audio !== false
        root.volume = engine.volume ?? 100
        root.behavior = Object.assign({}, engine.behavior || {})
        root.frameAsPicture = root.settings.frameAsPicture !== false
        volumeSlider.value = root.volume
        open()
    }

    title: "Engine Settings"
    width: 460
    acceptText: "Save"
    onAccepted: Wallpapers.saveSettings(JSON.stringify({
        engine: { fps: root.fps, audio: root.audio, volume: root.volume, behavior: root.behavior },
        frameAsPicture: root.frameAsPicture
    }))

    Shared.AppSectionHeader {
        theme: root.theme
        text: "PLAYBACK"
    }
    Shared.AppSettingRow {
        Layout.fillWidth: true
        theme: root.theme
        label: "Frame rate"
        sublabel: "Upper limit for scenes, videos and web wallpapers"
        Shared.AppSelect {
            width: 120
            theme: root.theme
            options: root.rates.map(rate => rate + " fps")
            selectedIndex: Math.max(0, root.rates.indexOf(root.fps))
            label: options[selectedIndex] ?? ""
            onSelected: index => root.fps = root.rates[index]
        }
    }

    Shared.AppSectionHeader {
        Layout.topMargin: 6
        theme: root.theme
        text: "WHEN"
    }
    Repeater {
        model: root.situations
        delegate: Shared.AppSettingRow {
            required property var modelData
            required property int index
            Layout.fillWidth: true
            theme: root.theme
            label: modelData.label
            isLast: index === root.situations.length - 1
            Shared.AppSelect {
                width: 140
                theme: root.theme
                options: root.actions.map(action => root.actionLabels[action] || action)
                selectedIndex: Math.max(0, root.actions.indexOf(root.behavior[modelData.key] || "none"))
                label: options[selectedIndex] ?? ""
                onSelected: index => {
                    const next = Object.assign({}, root.behavior)
                    next[modelData.key] = root.actions[index]
                    root.behavior = next
                }
            }
        }
    }

    Shared.AppSectionHeader {
        Layout.topMargin: 6
        theme: root.theme
        text: "AUDIO"
    }
    Shared.AppSettingRow {
        Layout.fillWidth: true
        theme: root.theme
        label: "Wallpaper audio"
        Shared.AppToggle {
            theme: root.theme
            checked: root.audio
            accessibleName: "Wallpaper audio"
            onToggled: target => root.audio = target
        }
    }
    Shared.AppSlider {
        id: volumeSlider
        Layout.fillWidth: true
        enabled: root.audio
        theme: root.theme
        from: 0
        to: 100
        stepSize: 1
        showEndpointGlyphs: false
        showValueLabel: true
        valueText: Math.round(value) + "%"
        onMoved: root.volume = Math.round(value)
    }

    Shared.AppSectionHeader {
        Layout.topMargin: 6
        theme: root.theme
        text: "DESKTOP PICTURE"
    }
    Shared.AppSettingRow {
        Layout.fillWidth: true
        theme: root.theme
        label: "Use a frame as the desktop picture"
        sublabel: "Shown on the lock screen, in the overview and while the engine is stopped"
        isLast: true
        Shared.AppToggle {
            theme: root.theme
            checked: root.frameAsPicture
            accessibleName: "Use a frame as the desktop picture"
            onToggled: target => root.frameAsPicture = target
        }
    }
}
