import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

// The app owns general preferences. The animated runtime adapter provides
// common capabilities, and the optional provider exposes its own schema.
Item {
    id: root

    property var theme
    property var settings: ({})
    property var engine: ({})
    property string category: "general"
    property bool advancedShown: false
    readonly property bool engineInstalled: !!engine.engineInstalled
    readonly property var animatedSections: settings.animated || []
    readonly property var advancedSections: settings.animatedAdvanced || []
    readonly property var providerSections: settings.provider || []
    readonly property real contentLimit: 840
    readonly property real pageWidth: Math.max(0, Math.min(width - 32, contentLimit))
    readonly property var categories: [
        {id: "general", label: qsTr("General")},
        {id: "animated", label: qsTr("Animated wallpapers")},
        {id: "provider", label: qsTr("Wallpaper Engine")}
    ]
    readonly property var fits: ["cover", "contain", "stretch", "center", "tile"]
    readonly property var fitLabels: [qsTr("Fill"), qsTr("Fit"), qsTr("Stretch"), qsTr("Center"), qsTr("Tile")]
    property var pending: ({})
    property var scrollPositions: ({})

    function allFields() {
        const fields = []
        for (const section of animatedSections.concat(advancedSections, providerSections))
            for (const field of section.fields)
                fields.push(field)
        return fields
    }
    function valueOf(field) {
        return Object.prototype.hasOwnProperty.call(pending, field.id) ? pending[field.id] : field.value
    }
    function shown(field) {
        if (!field.visibleWhen) return true
        const other = allFields().find(f => f.id === field.visibleWhen.id)
        if (!other) return true
        const current = JSON.stringify(valueOf(other))
        return field.visibleWhen.values.some(v => JSON.stringify(v) === current)
    }
    function edit(field, value) {
        if (!engineInstalled || Wallpapers.busy || JSON.stringify(valueOf(field)) === JSON.stringify(value) && !field.mixed)
            return
        const next = Object.assign({}, pending)
        next[field.id] = value
        pending = next
        const changes = {}
        changes[field.id] = value
        Wallpapers.saveSettings(JSON.stringify({changes: changes}))
    }
    function selectCategory(id) {
        if (category === id) return
        scrollPositions[category] = flick.contentY
        category = id
        Qt.callLater(() => {
            if (category === id)
                flick.contentY = Math.max(0, Math.min(scrollPositions[id] || 0, flick.contentHeight - flick.height))
        })
    }
    onSettingsChanged: pending = ({})
    Connections {
        target: Wallpapers
        function onBusyChanged() {
            if (!Wallpapers.busy) root.pending = ({})
        }
    }

    ColumnLayout {
        anchors { fill: parent; topMargin: 4 }
        spacing: 16

        Shared.AppPageHeader {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: root.pageWidth
            Layout.maximumWidth: root.pageWidth
            Layout.bottomMargin: 0
            theme: root.theme
            title: qsTr("Settings")
            subtitle: qsTr("Customize your desktop and wallpaper providers")
            IconButton {
                theme: root.theme
                iconText: ""
                tip: qsTr("Refresh settings")
                enabled: !Wallpapers.busy
                onClicked: Wallpapers.refresh()
            }
        }

        Shared.AppFormCard {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: root.pageWidth
            Layout.maximumWidth: root.pageWidth
            theme: root.theme
            margins: 5
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.categories
                    delegate: Shared.AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        theme: root.theme
                        text: modelData.label
                        flat: root.category !== modelData.id
                        primary: root.category === modelData.id
                        controlHeight: 34
                        onClicked: root.selectCategory(modelData.id)
                    }
                }
            }
        }

        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: body.implicitHeight + 16
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: body
                objectName: "wallpaperSettingsBody"
                x: Math.round((flick.width - width) / 2)
                width: root.pageWidth
                spacing: 16

                Loader {
                    Layout.fillWidth: true
                    active: root.visible && root.category === "general"
                    visible: active
                    sourceComponent: ColumnLayout {
                        spacing: 8
                        Shared.AppSectionHeader {
                            theme: root.theme
                            text: qsTr("DESKTOP PICTURE")
                        }
                        Shared.AppFormCard {
                            theme: root.theme
                            Shared.AppSettingRow {
                                theme: root.theme
                                label: qsTr("Picture scaling")
                                sublabel: qsTr("How static wallpapers fit the desktop.")
                                isLast: true
                                Shared.AppSelect {
                                    theme: root.theme
                                    width: 170
                                    enabled: !Wallpapers.busy
                                    options: root.fitLabels
                                    selectedIndex: Math.max(0, root.fits.indexOf(root.engine.fit || "cover"))
                                    label: options[selectedIndex] || ""
                                    onSelected: index => {
                                        if (index >= 0 && index < root.fits.length)
                                            Wallpapers.setFit(root.fits[index])
                                    }
                                }
                            }
                        }
                        Shared.BodyText {
                            Layout.fillWidth: true
                            color: root.theme.textSecondary
                            wrapMode: Text.WordWrap
                            text: qsTr("These settings belong to Wallpapers and do not require an animated wallpaper plugin.")
                        }
                    }
                }

                Loader {
                    Layout.fillWidth: true
                    active: root.visible && root.category === "animated"
                    visible: active
                    sourceComponent: ColumnLayout {
                        spacing: 16
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Shared.AppSectionHeader {
                                theme: root.theme
                                text: qsTr("DESKTOP FALLBACK")
                            }
                            Shared.AppFormCard {
                                theme: root.theme
                                Shared.AppSettingRow {
                                    theme: root.theme
                                    label: qsTr("Use an animated frame as the desktop picture")
                                    sublabel: qsTr("Shown on the lock screen, in the overview and when animated playback stops.")
                                    isLast: true
                                    Shared.AppToggle {
                                        theme: root.theme
                                        checked: root.settings.frameAsPicture !== false
                                        accessibleName: qsTr("Use an animated frame as the desktop picture")
                                        enabled: !Wallpapers.busy
                                        onToggled: target => Wallpapers.saveSettings(JSON.stringify({frameAsPicture: target}))
                                    }
                                }
                            }
                        }
                        Shared.BodyText {
                            Layout.fillWidth: true
                            color: root.theme.textSecondary
                            wrapMode: Text.WordWrap
                            text: root.engineInstalled
                                ? qsTr("Playback, quality and audio use the capabilities of the current animated wallpaper provider (Waywallen).")
                                : qsTr("Install an animated wallpaper provider to enable playback, quality and audio controls.")
                        }
                        Repeater {
                            model: root.engineInstalled ? root.animatedSections : []
                            delegate: SettingsSection {
                                required property var modelData
                                theme: root.theme
                                section: modelData
                                page: root
                                onEdited: (field, value) => root.edit(field, value)
                            }
                        }
                        Shared.AppButton {
                            Layout.fillWidth: true
                            visible: root.engineInstalled && root.advancedSections.length > 0
                            theme: root.theme
                            flat: true
                            text: root.advancedShown ? qsTr("Hide advanced playback options") : qsTr("Advanced playback options")
                            iconText: root.advancedShown ? "" : ""
                            onClicked: root.advancedShown = !root.advancedShown
                        }
                        Repeater {
                            model: root.engineInstalled && root.advancedShown ? root.advancedSections : []
                            delegate: SettingsSection {
                                required property var modelData
                                theme: root.theme
                                section: modelData
                                page: root
                                onEdited: (field, value) => root.edit(field, value)
                            }
                        }
                    }
                }

                Loader {
                    Layout.fillWidth: true
                    active: root.category === "provider"
                    visible: active
                    sourceComponent: ColumnLayout {
                        spacing: 16
                        Shared.AppSectionHeader {
                            theme: root.theme
                            text: qsTr("WALLPAPER ENGINE PLUGIN")
                        }
                        EngineBar {
                            theme: root.theme
                            engine: root.engine
                            settingsShown: true
                        }
                        Shared.BodyText {
                            Layout.fillWidth: true
                            color: root.theme.textSecondary
                            wrapMode: Text.WordWrap
                            text: root.engineInstalled
                                ? qsTr("Waywallen hosts the optional Wallpaper Engine plugin and other renderers. These settings are specific to their declared capabilities and do not affect static wallpapers.")
                                : qsTr("The optional Wallpaper Engine plugin is not installed. General wallpaper settings remain available.")
                        }
                        Repeater {
                            model: root.engineInstalled ? root.providerSections : []
                            delegate: SettingsSection {
                                required property var modelData
                                theme: root.theme
                                section: modelData
                                page: root
                                onEdited: (field, value) => root.edit(field, value)
                            }
                        }
                    }
                }
            }
        }
    }
}
