import QtQuick
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// One titled card of engine settings. Each control applies its value at
// once through `edited`; the page shows it until the engine reports back.
ColumnLayout {
    id: root

    property var theme
    property var section: ({ title: "", note: "", fields: [] })
    // The page, which owns values not yet reported back and visibility.
    property var page: null
    signal edited(var field, var value)

    readonly property var visibleFields: page ? section.fields.filter(f => page.shown(f)) : []

    visible: visibleFields.length > 0
    Layout.fillWidth: true
    spacing: 8

    Shared.AppSectionHeader {
        theme: root.theme
        text: root.section.title.toUpperCase()
    }
    Text {
        visible: text !== ""
        Layout.fillWidth: true
        text: root.section.note || ""
        color: root.theme.textTertiary
        font.pixelSize: root.theme.fontSizeSmall
        wrapMode: Text.WordWrap
    }
    Shared.AppFormCard {
        theme: root.theme
        Repeater {
            model: root.visibleFields
            delegate: Shared.AppSettingRow {
                id: row
                required property var modelData
                required property int index
                readonly property var field: modelData
                readonly property var current: root.page.valueOf(field)
                Layout.fillWidth: true
                theme: root.theme
                label: field.label
                sublabel: (field.sublabel || "") + (field.mixed ? "\n" + qsTr("Renderers currently use different values.") : "")
                isLast: index === root.visibleFields.length - 1

                RowLayout {
                    spacing: 10
                    enabled: !Wallpapers.busy

                    Shared.AppSelect {
                        visible: row.field.type === "choice"
                        Layout.preferredWidth: 170
                        theme: root.theme
                        readonly property var choices: row.field.choices || []
                        options: choices.map(c => c.label)
                        selectedIndex: Math.max(0, choices.findIndex(c => c.value === row.current))
                        label: options[selectedIndex] ?? ""
                        onSelected: index => { if (index >= 0 && index < choices.length) root.edited(row.field, choices[index].value) }
                    }
                    Shared.AppToggle {
                        visible: row.field.type === "bool"
                        theme: root.theme
                        checked: row.current === true
                        accessibleName: row.field.label
                        onToggled: target => root.edited(row.field, target)
                    }
                    // Bounded ranges are sliders, applied on release; wide
                    // ones (pixel sizes) are typed in.
                    Shared.AppSlider {
                        id: slider
                        visible: row.field.type === "int" && row.field.max - row.field.min <= 10000
                        Layout.preferredWidth: 220
                        theme: root.theme
                        from: row.field.min ?? 0
                        to: row.field.max ?? 100
                        stepSize: row.field.step || 1
                        property var dragged: null
                        modelValueEnabled: true
                        modelValue: row.field.type === "int" ? Number(row.current) : 0
                        showEndpointGlyphs: false
                        showValueTooltip: false
                        showValueLabel: true
                        valueText: row.field.mixed && !pressed ? qsTr("Mixed") : Math.round(value) + (row.field.unit ? " " + row.field.unit : "")
                        onValueEdited: value => {
                            if (pressed) dragged = Math.round(value)
                            else root.edited(row.field, Math.round(value))
                        }
                        onPressedChanged: {
                            if (pressed || dragged === null)
                                return
                            const value = dragged
                            dragged = null
                            if (row.field.mixed || value !== Number(row.current))
                                root.edited(row.field, value)
                        }
                    }
                    Shared.AppTextField {
                        visible: row.field.type === "text" || row.field.type === "list"
                            || row.field.type === "int" && !slider.visible
                        Layout.preferredWidth: row.field.type === "int" ? 110 : 240
                        theme: root.theme
                        text: String(row.current ?? "")
                        placeholderText: row.field.type === "int" ? String(row.field.default) : ""
                        onEditingFinished: {
                            if (text === String(row.current ?? ""))
                                return
                            if (row.field.type === "int") {
                                const number = parseInt(text, 10)
                                if (!isNaN(number))
                                    root.edited(row.field, number)
                            } else {
                                root.edited(row.field, text)
                            }
                        }
                    }
                }
            }
        }
    }
}
