import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Side sheet with an animated wallpaper's user properties (playback speed,
// audio, colors and the project's own options).
Item {
    id: root

    property var theme
    property var target: null
    readonly property var model: {
        try { return JSON.parse(Wallpapers.propertiesJson) } catch (error) { return ({ items: [] }) }
    }
    readonly property bool loaded: !!target && model.wallpaperId === target.id
    property bool shown: false

    function open(item) {
        target = item
        shown = true
        Wallpapers.loadProperties(item.id)
    }
    function close() { shown = false }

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

    visible: shown || sheet.x < width
    z: 900

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, root.shown ? 0.25 : 0)
        Behavior on color { ColorAnimation { duration: root.theme.animationNormal } }
        MouseArea { anchors.fill: parent; onClicked: root.close() }
    }

    Rectangle {
        id: sheet
        width: 340
        height: parent.height - 24
        y: 12
        x: root.shown ? parent.width - width - 12 : parent.width + 12
        Behavior on x { NumberAnimation { duration: root.theme.animationNormal; easing.type: Easing.OutCubic } }
        radius: 14
        color: root.theme.popupBg
        border.width: 1
        border.color: root.theme.cardBorder

        MouseArea { anchors.fill: parent } // keep clicks inside

        ColumnLayout {
            anchors { fill: parent; margins: 16 }
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Shared.TitleText {
                    Layout.fillWidth: true
                    text: root.target ? root.target.name : ""
                    color: root.theme.textPrimary
                    font.pixelSize: root.theme.fontSizeSubtitle
                    font.weight: root.theme.fontWeightBold
                    elide: Text.ElideRight
                }
                Shared.AppButton {
                    theme: root.theme
                    flat: true
                    iconText: ""
                    minWidth: 30
                    onClicked: root.close()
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
                text: "Set as Wallpaper"
                iconText: ""
                onClicked: Wallpapers.apply(root.target.key)
            }

            Text {
                visible: root.loaded && root.model.items.length === 0
                text: "This wallpaper has no adjustable properties."
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeNormal
            }
            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                running: root.shown && !root.loaded
                visible: running
            }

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
                                Toggle {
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

                            RowLayout {
                                Layout.fillWidth: true
                                visible: row.modelData.type === "slider"
                                Slider {
                                    id: slider
                                    Layout.fillWidth: true
                                    from: Number(row.modelData.min ?? 0)
                                    to: Number(row.modelData.max ?? 100)
                                    stepSize: Number(row.modelData.step ?? 0)
                                    value: Number(row.modelData.value ?? 0)
                                    onPressedChanged: if (!pressed)
                                        Wallpapers.setWallpaperProperty(root.target.id, row.modelData.key, String(value))
                                }
                                Text {
                                    Layout.preferredWidth: 52
                                    horizontalAlignment: Text.AlignRight
                                    text: (slider.stepSize >= 1 || slider.stepSize === 0 && slider.to - slider.from > 20
                                        ? Math.round(slider.value) : slider.value.toFixed(2)) + (row.modelData.suffix || "")
                                    color: root.theme.textSecondary
                                    font.pixelSize: root.theme.fontSizeSmall
                                }
                            }

                            Select {
                                readonly property var choices: Array.isArray(row.modelData.options) ? row.modelData.options : []
                                Layout.fillWidth: true
                                visible: row.modelData.type === "combo" && choices.length > 0
                                theme: root.theme
                                options: choices.map(o => String(o.label ?? o.value))
                                currentIndex: Math.max(0, choices.findIndex(o => String(o.value) === String(row.modelData.value)))
                                onActivated: index => Wallpapers.setWallpaperProperty(root.target.id, row.modelData.key, String(choices[index].value))
                            }

                            TextField {
                                Layout.fillWidth: true
                                visible: ["bool", "slider", "color", "combo"].indexOf(row.modelData.type) < 0
                                text: row.modelData.value === null || row.modelData.value === undefined ? "" : String(row.modelData.value)
                                onEditingFinished: Wallpapers.setWallpaperProperty(root.target.id, row.modelData.key, text)
                                color: root.theme.textPrimary
                                background: Rectangle {
                                    radius: root.theme.controlRadius
                                    color: root.theme.controlSubtleFill
                                    border.width: 1
                                    border.color: root.theme.cardBorder
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Compact HSV picker for color properties.
    Popup {
        id: picker
        property var entry: null
        property real hue: 0
        property real saturation: 0
        property real lightness: 0.5
        function openFor(item) {
            entry = item
            const color = root.toColor(item.value)
            hue = Math.max(0, color.hslHue)
            saturation = color.hslSaturation
            lightness = color.hslLightness
            open()
        }
        readonly property color current: Qt.hsla(hue, saturation, lightness, 1)
        x: sheet.x + 16
        y: sheet.y + 120
        width: sheet.width - 32
        padding: 14
        modal: true
        background: Rectangle {
            radius: 12
            color: root.theme.popupBg
            border.width: 1
            border.color: root.theme.cardBorder
        }
        contentItem: ColumnLayout {
            spacing: 8
            Rectangle {
                Layout.fillWidth: true
                height: 36
                radius: 8
                color: picker.current
            }
            Repeater {
                model: [["Hue", "hue"], ["Saturation", "saturation"], ["Lightness", "lightness"]]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Text {
                        Layout.preferredWidth: 72
                        text: modelData[0]
                        color: root.theme.textSecondary
                        font.pixelSize: root.theme.fontSizeSmall
                    }
                    Slider {
                        Layout.fillWidth: true
                        value: picker[modelData[1]]
                        onMoved: picker[modelData[1]] = value
                    }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Shared.AppButton { theme: root.theme; flat: true; text: "Cancel"; onClicked: picker.close() }
                Shared.AppButton {
                    theme: root.theme
                    primary: true
                    text: "Apply"
                    onClicked: {
                        Wallpapers.setWallpaperProperty(root.target.id, picker.entry.key, root.fromColor(picker.current))
                        picker.close()
                    }
                }
            }
        }
    }
}
