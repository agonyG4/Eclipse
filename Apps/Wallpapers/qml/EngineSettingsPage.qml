import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Settings of animated wallpapers: Waywallen's own engine settings and the
// app's desktop-picture preference. Engine changes are applied together,
// because a running engine is restarted to take them.
Item {
    id: root

    property var theme
    property var settings: ({})
    property bool engineRunning: false
    property bool engineInstalled: false

    readonly property var rates: settings.frameRates || [30]
    readonly property var actions: settings.actions || ["none", "pause", "stop"]
    readonly property var actionLabels: ({ none: "Keep playing", pause: "Pause", stop: "Stop" })
    readonly property var situations: [
        { key: "fullscreen", label: "When an app is fullscreen" },
        { key: "maximized", label: "When an app is maximized" },
        { key: "focused", label: "When an app has focus" },
        { key: "on_battery", label: "On battery" }
    ]

    // Edited copy of the engine settings.
    property int fps: 30
    property bool audio: true
    property int volume: 100
    property var behavior: ({})
    readonly property var saved: settings.engine || ({})
    readonly property bool dirty: fps !== (saved.fps || 30)
        || audio !== (saved.audio !== false)
        || volume !== (saved.volume ?? 100)
        || situations.some(s => (behavior[s.key] || "none") !== ((saved.behavior || {})[s.key] || "none"))

    function revert() {
        root.fps = root.saved.fps || 30
        root.audio = root.saved.audio !== false
        root.volume = root.saved.volume ?? 100
        root.behavior = Object.assign({}, root.saved.behavior || {})
        volumeSlider.value = root.volume
    }
    function save(frameAsPicture) {
        Wallpapers.saveSettings(JSON.stringify({
            engine: { fps: root.fps, audio: root.audio, volume: root.volume, behavior: root.behavior },
            frameAsPicture: frameAsPicture
        }))
    }

    onSavedChanged: revert()
    Component.onCompleted: revert()

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth - 16
            spacing: 8

            Shared.AppSectionHeader { theme: root.theme; text: "PLAYBACK" }
            Shared.AppFormCard {
                theme: root.theme
                Shared.AppSettingRow {
                    Layout.fillWidth: true
                    theme: root.theme
                    label: "Frame rate limit"
                    sublabel: "For scenes, videos and web wallpapers. Lower uses less GPU."
                    isLast: true
                    Shared.AppSelect {
                        width: 130
                        theme: root.theme
                        options: root.rates.map(rate => rate + " fps")
                        selectedIndex: Math.max(0, root.rates.indexOf(root.fps))
                        label: options[selectedIndex] ?? ""
                        onSelected: index => root.fps = root.rates[index]
                    }
                }
            }

            Shared.AppSectionHeader { Layout.topMargin: 10; theme: root.theme; text: "BEHAVIOR" }
            Shared.AppFormCard {
                theme: root.theme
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
                            width: 150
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
            }

            Shared.AppSectionHeader { Layout.topMargin: 10; theme: root.theme; text: "AUDIO" }
            Shared.AppFormCard {
                theme: root.theme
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
                Shared.AppSettingRow {
                    Layout.fillWidth: true
                    theme: root.theme
                    label: "Volume"
                    isLast: true
                    Shared.AppSlider {
                        id: volumeSlider
                        width: 260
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
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                visible: root.dirty
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: root.theme.textTertiary
                    font.pixelSize: root.theme.fontSizeSmall
                    text: root.engineRunning ? "Applying restarts the engine for a moment." : ""
                }
                Shared.AppButton {
                    theme: root.theme
                    text: "Revert"
                    onClicked: root.revert()
                }
                Shared.AppButton {
                    theme: root.theme
                    primary: true
                    text: "Apply"
                    enabled: !Wallpapers.busy
                    onClicked: root.save(root.settings.frameAsPicture !== false)
                }
            }

            Shared.AppSectionHeader { Layout.topMargin: 10; theme: root.theme; text: "DESKTOP PICTURE" }
            Shared.AppFormCard {
                theme: root.theme
                Shared.AppSettingRow {
                    Layout.fillWidth: true
                    theme: root.theme
                    label: "Use a frame as the desktop picture"
                    sublabel: "When an animated wallpaper is applied, its frame becomes the picture shown on the lock screen, in the overview and while the engine is off."
                    isLast: true
                    Shared.AppToggle {
                        theme: root.theme
                        checked: root.settings.frameAsPicture !== false
                        accessibleName: "Use a frame as the desktop picture"
                        // App preference only: saved at once, no restart.
                        onToggled: target => Wallpapers.saveSettings(JSON.stringify({
                            engine: root.saved, frameAsPicture: target }))
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 10
                wrapMode: Text.WordWrap
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeSmall
                text: root.engineInstalled
                    ? "The engine runs only while an animated wallpaper is applied. Choosing a picture or Stop shuts it down completely."
                    : "Animated wallpapers need the Astrea Wallpaper Engine plugin."
            }
        }
    }
}
