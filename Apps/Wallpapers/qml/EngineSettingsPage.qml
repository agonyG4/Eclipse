import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Settings of animated wallpapers: the Waywallen engine's own settings
// (described by the worker: global sections plus one per installed
// renderer) and the app's desktop-picture preference. Engine changes are
// applied together; a running engine takes them live.
Item {
    id: root

    property var theme
    property var settings: ({})
    property bool engineInstalled: false

    readonly property var sections: settings.sections || []
    // Edited values by field ID; only fields that differ from the engine.
    property var draft: ({})
    readonly property int changeCount: Object.keys(draft).length

    function valueOf(field) {
        return Object.prototype.hasOwnProperty.call(root.draft, field.id) ? root.draft[field.id] : field.value
    }
    function edit(field, value) {
        const next = Object.assign({}, root.draft)
        if (JSON.stringify(value) === JSON.stringify(field.value))
            delete next[field.id]
        else
            next[field.id] = value
        root.draft = next
    }
    function fieldById(id) {
        for (const section of root.sections)
            for (const field of section.fields) {
                if (field.id === id)
                    return field
                if (field.pair && field.pair.id === id)
                    return field.pair
            }
        return null
    }
    function shown(field) {
        if (!field.visibleWhen)
            return true
        const other = root.fieldById(field.visibleWhen.id)
        if (!other)
            return true
        const current = JSON.stringify(root.valueOf(other))
        return field.visibleWhen.values.some(v => JSON.stringify(v) === current)
    }

    onSettingsChanged: root.draft = ({})

    ScrollView {
        id: scroll
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: actions.top; bottomMargin: actions.visible ? 10 : 0 }
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth - 16
            spacing: 8

            Shared.AppSectionHeader { theme: root.theme; text: "DESKTOP PICTURE" }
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
                        onToggled: target => Wallpapers.saveSettings(JSON.stringify({ frameAsPicture: target }))
                    }
                }
            }

            Repeater {
                model: root.sections
                delegate: ColumnLayout {
                    id: sectionItem
                    required property var modelData
                    readonly property var visibleFields: modelData.fields.filter(f => root.shown(f))
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    spacing: 8

                    Shared.AppSectionHeader {
                        theme: root.theme
                        text: sectionItem.modelData.title.toUpperCase()
                    }
                    Text {
                        visible: text !== ""
                        Layout.fillWidth: true
                        text: sectionItem.modelData.note
                        color: root.theme.textTertiary
                        font.pixelSize: root.theme.fontSizeSmall
                        wrapMode: Text.WordWrap
                    }
                    Shared.AppFormCard {
                        theme: root.theme
                        Repeater {
                            model: sectionItem.visibleFields
                            delegate: Shared.AppSettingRow {
                                id: row
                                required property var modelData
                                required property int index
                                readonly property var field: modelData
                                readonly property var current: root.valueOf(field)
                                Layout.fillWidth: true
                                theme: root.theme
                                label: field.label
                                sublabel: field.sublabel || ""
                                isLast: index === sectionItem.visibleFields.length - 1

                                RowLayout {
                                    spacing: 8

                                    Shared.AppSelect {
                                        visible: !!row.field.pair
                                        Layout.preferredWidth: 140
                                        theme: root.theme
                                        readonly property var choices: row.field.pair ? row.field.pair.choices : []
                                        options: choices.map(c => c.label)
                                        selectedIndex: row.field.pair
                                            ? Math.max(0, choices.findIndex(c => c.value === root.valueOf(row.field.pair))) : 0
                                        label: options[selectedIndex] ?? ""
                                        onSelected: index => root.edit(row.field.pair, choices[index].value)
                                    }
                                    Shared.AppSelect {
                                        visible: row.field.type === "choice"
                                        Layout.preferredWidth: 170
                                        theme: root.theme
                                        readonly property var choices: row.field.choices || []
                                        options: choices.map(c => c.label)
                                        selectedIndex: Math.max(0, choices.findIndex(c => c.value === row.current))
                                        label: options[selectedIndex] ?? ""
                                        onSelected: index => root.edit(row.field, choices[index].value)
                                    }
                                    Shared.AppToggle {
                                        visible: row.field.type === "bool"
                                        theme: root.theme
                                        checked: row.current === true
                                        accessibleName: row.field.label
                                        onToggled: target => root.edit(row.field, target)
                                    }
                                    // Bounded ranges are sliders; wide ones (ports,
                                    // pixel sizes) are typed in.
                                    Shared.AppSlider {
                                        id: slider
                                        visible: row.field.type === "int" && row.field.max - row.field.min <= 10000
                                        Layout.preferredWidth: 240
                                        theme: root.theme
                                        from: row.field.min ?? 0
                                        to: row.field.max ?? 100
                                        stepSize: row.field.step || 1
                                        value: row.field.type === "int" ? Number(row.current) : 0
                                        showEndpointGlyphs: false
                                        showValueLabel: true
                                        valueText: Math.round(value) + (row.field.unit ? " " + row.field.unit : "")
                                        onMoved: root.edit(row.field, Math.round(value))
                                    }
                                    Shared.AppTextField {
                                        visible: row.field.type === "text" || row.field.type === "list"
                                            || row.field.type === "int" && !slider.visible
                                        Layout.preferredWidth: row.field.type === "int" ? 120 : 260
                                        theme: root.theme
                                        text: String(row.current ?? "")
                                        placeholderText: row.field.type === "int" ? String(row.field.default) : ""
                                        onTextEdited: {
                                            if (row.field.type === "int") {
                                                const number = parseInt(text, 10)
                                                if (!isNaN(number))
                                                    root.edit(row.field, number)
                                            } else {
                                                root.edit(row.field, text)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.bottomMargin: 10
                wrapMode: Text.WordWrap
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeSmall
                text: root.engineInstalled
                    ? "These are the Waywallen engine's settings. The engine runs only while an animated wallpaper is applied; choosing a picture or Stop shuts it down completely."
                    : "Animated wallpapers need the Astrea Wallpaper Engine plugin."
            }
        }
    }

    RowLayout {
        id: actions
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; rightMargin: 16 }
        visible: root.changeCount > 0
        height: visible ? implicitHeight : 0
        spacing: 10
        Text {
            Layout.fillWidth: true
            color: root.theme.textSecondary
            font.pixelSize: root.theme.fontSizeSmall
            text: root.changeCount === 1 ? "1 change" : root.changeCount + " changes"
        }
        Shared.AppButton {
            theme: root.theme
            text: "Revert"
            onClicked: root.draft = ({})
        }
        Shared.AppButton {
            theme: root.theme
            primary: true
            text: "Apply"
            enabled: !Wallpapers.busy
            onClicked: Wallpapers.saveSettings(JSON.stringify({ changes: root.draft }))
        }
    }
}
