import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Right-hand panel, as in Wallpaper Engine: the selected wallpaper's
// preview and details, and for an animated one its own properties (colors,
// speed, audio and the project's options), applied as they change.
Rectangle {
    id: root

    property var theme
    property var target: null
    readonly property var model: {
        try { return JSON.parse(Wallpapers.propertiesJson) } catch (error) { return ({ items: [] }) }
    }
    readonly property bool animated: !!target && target.source === "engine"
    readonly property bool loaded: animated && model.wallpaperId === target.id
    signal closeRequested()

    onTargetChanged: if (animated && !target.missing) Wallpapers.loadProperties(target.id)
    Connections {
        target: Wallpapers
        // Properties come from the engine, which starts with the first
        // animated wallpaper applied.
        function onStateJsonChanged() {
            if (root.animated && !root.loaded && !root.target.missing)
                Wallpapers.loadProperties(root.target.id)
        }
    }

    // "r g b" in 0..1 (Wallpaper Engine) <-> QML color
    function toColor(value) {
        const parts = String(value).trim().split(/\s+/).map(Number)
        if (parts.length >= 3 && parts.every(n => !isNaN(n)))
            return Qt.rgba(parts[0], parts[1], parts[2], 1)
        return String(value).startsWith("#") ? value : "#808080"
    }
    function fromColor(color) {
        return [color.r, color.g, color.b].map(n => n.toFixed(3)).join(" ")
    }

    radius: 14
    color: root.theme.isLight ? Qt.rgba(0, 0, 0, 0.035) : Qt.rgba(1, 1, 1, 0.035)
    border.width: 1
    border.color: root.theme.hairline

    Item {
        id: sheet
        anchors.fill: parent

        ColumnLayout {
            anchors { fill: parent; margins: 14 }
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.round(width * 9 / 16)
                radius: 10
                clip: true
                color: root.theme.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.05)
                Image {
                    anchors.fill: parent
                    visible: !preview.visible
                    source: root.target ? (root.target.preview || "") : ""
                    sourceSize: Qt.size(640, 360)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
                AnimatedImage {
                    id: preview
                    anchors.fill: parent
                    visible: !!root.target && !!root.target.animatedPreview && status === AnimatedImage.Ready
                    source: root.target && root.target.animatedPreview ? root.target.preview : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    playing: root.visible
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Shared.TitleText {
                        Layout.fillWidth: true
                        text: root.target ? root.target.name : ""
                        color: root.theme.textPrimary
                        font.pixelSize: root.theme.fontSizeSubtitle
                        font.weight: root.theme.fontWeightBold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: !root.target ? ""
                            : root.target.source !== "engine" ? "Picture"
                            : ({ scene: "Scene", video: "Video", web: "Web" })[root.target.type] || "Animated"
                        color: root.theme.textTertiary
                        font.pixelSize: root.theme.fontSizeSmall
                    }
                }
                Shared.AppButton {
                    theme: root.theme
                    flat: true
                    iconText: ""
                    minWidth: 30
                    onClicked: root.closeRequested()
                }
            }

            Text {
                Layout.fillWidth: true
                visible: !!root.target && !!root.target.description
                text: root.target ? (root.target.description || "") : ""
                wrapMode: Text.WordWrap
                maximumLineCount: 4
                elide: Text.ElideRight
                color: root.theme.textSecondary
                font.pixelSize: root.theme.fontSizeSmall
            }

            Shared.AppButton {
                theme: root.theme
                primary: true
                Layout.fillWidth: true
                visible: !!root.target && !root.target.current && !root.target.missing
                text: "Set as Wallpaper"
                iconText: ""
                onClicked: Wallpapers.apply(root.target.key)
            }

            Shared.AppSectionHeader {
                visible: root.animated
                theme: root.theme
                text: "PROPERTIES"
            }
            Text {
                Layout.fillWidth: true
                visible: root.loaded && root.model.items.length === 0
                text: "This wallpaper has no adjustable properties."
                wrapMode: Text.WordWrap
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeSmall
            }
            Text {
                Layout.fillWidth: true
                visible: root.animated && !root.loaded
                text: root.target && root.target.current ? "Loading…" : "Set it as the wallpaper to adjust its properties."
                wrapMode: Text.WordWrap
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeSmall
            }
            Item { Layout.fillHeight: true; visible: !root.loaded }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                visible: root.loaded

                ColumnLayout {
                    width: parent.width
                    spacing: 14

                    Repeater {
                        model: root.loaded ? root.model.items : []
                        delegate: ColumnLayout {
                            id: row
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    Layout.fillWidth: true
                                    text: row.modelData.text
                                    elide: Text.ElideRight
                                    color: root.theme.textPrimary
                                    font.pixelSize: root.theme.fontSizeNormal
                                }
                                Shared.AppToggle {
                                    visible: row.modelData.type === "bool"
                                    theme: root.theme
                                    checked: row.modelData.value === true
                                    onToggled: value => Wallpapers.setWallpaperProperty(root.target.id, row.modelData.key, value ? "true" : "false")
                                }
                                Rectangle {
                                    visible: row.modelData.type === "color"
                                    width: 26
                                    height: 26
                                    radius: 13
                                    color: root.toColor(row.modelData.value)
                                    border.width: 1
                                    border.color: root.theme.cardBorder
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: picker.openFor(row.modelData)
                                    }
                                }
                                Text {
                                    visible: row.modelData.overridden
                                    text: "Reset"
                                    color: root.theme.accent
                                    font.pixelSize: root.theme.fontSizeSmall
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: Wallpapers.resetWallpaperProperty(root.target.id, row.modelData.key)
                                    }
                                }
                            }

                            Shared.AppSlider {
                                Layout.fillWidth: true
                                visible: row.modelData.type === "slider"
                                theme: root.theme
                                from: Number(row.modelData.min ?? 0)
                                to: Number(row.modelData.max ?? 100)
                                stepSize: Number(row.modelData.step ?? 0)
                                value: Number(row.modelData.value ?? 0)
                                showEndpointGlyphs: false
                                showValueLabel: true
                                valueText: (stepSize >= 1 || stepSize === 0 && to - from > 20
                                    ? Math.round(value) : value.toFixed(2)) + (row.modelData.suffix || "")
                                // The engine applies a property per call, so
                                // only the released value is sent.
                                onPressedChanged: if (!pressed) Wallpapers.setWallpaperProperty(root.target.id, row.modelData.key, String(value))
                            }
                            Shared.AppSelect {
                                readonly property var choices: Array.isArray(row.modelData.options) ? row.modelData.options : []
                                Layout.fillWidth: true
                                visible: row.modelData.type === "combo" && choices.length > 0
                                theme: root.theme
                                options: choices.map(o => String(o.label ?? o.value))
                                selectedIndex: Math.max(0, choices.findIndex(o => String(o.value) === String(row.modelData.value)))
                                label: options[selectedIndex] ?? ""
                                onSelected: index => Wallpapers.setWallpaperProperty(root.target.id, row.modelData.key, String(choices[index].value))
                            }

                            Shared.AppTextField {
                                Layout.fillWidth: true
                                theme: root.theme
                                visible: ["bool", "slider", "color", "combo"].indexOf(row.modelData.type) < 0
                                text: row.modelData.value === null || row.modelData.value === undefined ? "" : String(row.modelData.value)
                                onEditingFinished: Wallpapers.setWallpaperProperty(root.target.id, row.modelData.key, text)
                            }
                        }
                    }
                }
            }
        }
    }

    // Compact HSV picker for color properties.
    Shared.AppDialog {
        id: picker
        property var entry: null
        property real hue: 0
        property real saturation: 0
        property real lightness: 0.5
        readonly property color current: Qt.hsla(hue, saturation, lightness, 1)
        function openFor(item) {
            entry = item
            const color = root.toColor(item.value)
            hue = Math.max(0, color.hslHue)
            saturation = color.hslSaturation
            lightness = color.hslLightness
            title = item.text
            open()
        }
        theme: root.theme
        acceptText: "Apply"
        onAccepted: Wallpapers.setWallpaperProperty(root.target.id, picker.entry.key, root.fromColor(picker.current))

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            radius: root.theme.controlRadius
            color: picker.current
            border.width: 1
            border.color: root.theme.cardBorder
        }
        Repeater {
            model: [["Hue", "hue"], ["Saturation", "saturation"], ["Lightness", "lightness"]]
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Text {
                    Layout.preferredWidth: 78
                    text: modelData[0]
                    color: root.theme.textSecondary
                    font.pixelSize: root.theme.fontSizeSmall
                }
                Shared.AppSlider {
                    Layout.fillWidth: true
                    theme: root.theme
                    showEndpointGlyphs: false
                    value: picker[modelData[1]]
                    onMoved: picker[modelData[1]] = value
                }
            }
        }
    }
}
