import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// Settings of animated wallpapers, laid out like Wallpaper Engine's: the
// few choices most people make, then everything else under Advanced. Every
// change applies at once; a running engine takes it live.
Item {
    id: root

    property var theme
    property var settings: ({})
    property bool engineInstalled: false
    property bool advancedShown: false

    readonly property var simpleSections: settings.simple || []
    readonly property var advancedSections: settings.advanced || []
    // Values sent but not yet reported back by the worker, by field ID.
    property var pending: ({})

    function allFields() {
        const fields = []
        for (const section of root.simpleSections.concat(root.advancedSections))
            for (const field of section.fields)
                fields.push(field)
        return fields
    }
    function valueOf(field) {
        return Object.prototype.hasOwnProperty.call(root.pending, field.id) ? root.pending[field.id] : field.value
    }
    function shown(field) {
        if (!field.visibleWhen)
            return true
        const other = root.allFields().find(f => f.id === field.visibleWhen.id)
        if (!other)
            return true
        const current = JSON.stringify(root.valueOf(other))
        return field.visibleWhen.values.some(v => JSON.stringify(v) === current)
    }
    function edit(field, value) {
        const next = Object.assign({}, root.pending)
        next[field.id] = value
        root.pending = next
        const changes = {}
        changes[field.id] = value
        Wallpapers.saveSettings(JSON.stringify({ changes: changes }))
    }

    onSettingsChanged: root.pending = ({})

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: Math.min(scroll.availableWidth - 16, 760)
            spacing: 18

            Repeater {
                model: root.simpleSections
                delegate: SettingsSection {
                    required property var modelData
                    theme: root.theme
                    section: modelData
                    page: root
                    onEdited: (field, value) => root.edit(field, value)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                Shared.AppSectionHeader { theme: root.theme; text: "DESKTOP PICTURE" }
                Shared.AppFormCard {
                    theme: root.theme
                    Shared.AppSettingRow {
                        Layout.fillWidth: true
                        theme: root.theme
                        label: "Use a frame as the desktop picture"
                        sublabel: "Shown on the lock screen, in the overview and while the engine is off."
                        isLast: true
                        Shared.AppToggle {
                            theme: root.theme
                            checked: root.settings.frameAsPicture !== false
                            accessibleName: "Use a frame as the desktop picture"
                            onToggled: target => Wallpapers.saveSettings(JSON.stringify({ frameAsPicture: target }))
                        }
                    }
                }
            }

            // Disclosure for everything else.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                radius: root.theme.controlRadius
                color: disclosure.containsMouse ? root.theme.cardBg : "transparent"
                border.width: 1
                border.color: root.theme.hairline

                RowLayout {
                    anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
                    Text {
                        Layout.fillWidth: true
                        text: "Advanced"
                        color: root.theme.textPrimary
                        font.pixelSize: root.theme.fontSizeNormal
                        font.weight: root.theme.fontWeightMedium
                    }
                    Text {
                        text: root.advancedShown ? "Hide" : "Situations, effects and each wallpaper type"
                        color: root.theme.textTertiary
                        font.pixelSize: root.theme.fontSizeSmall
                    }
                    Text {
                        text: ""
                        font.family: root.theme.iconFontFamily
                        font.pixelSize: 11
                        color: root.theme.textSecondary
                        rotation: root.advancedShown ? 180 : 0
                        Behavior on rotation { NumberAnimation { duration: root.theme.animationFast } }
                    }
                }
                MouseArea {
                    id: disclosure
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.advancedShown = !root.advancedShown
                }
            }

            Repeater {
                model: root.advancedShown ? root.advancedSections : []
                delegate: SettingsSection {
                    required property var modelData
                    theme: root.theme
                    section: modelData
                    page: root
                    onEdited: (field, value) => root.edit(field, value)
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.bottomMargin: 12
                wrapMode: Text.WordWrap
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeSmall
                text: root.engineInstalled
                    ? "The engine runs only while an animated wallpaper is applied; choosing a picture or Stop shuts it down completely."
                    : "Animated wallpapers need the Astrea Wallpaper Engine plugin."
            }
        }
    }
}
