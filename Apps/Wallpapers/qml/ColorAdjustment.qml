pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

ColumnLayout {
    id: colorPanel
    property var theme
    property string wallpaperKey: ""
    property bool activeWallpaper: false
    property var saved: ({})
    property var draft: defaults()
    property string draftKey: ""
    property bool expanded: false
    property string editingField: ""
    property string pendingRequest: ""
    property int requestSerial: 0
    property string requestPrefix: Date.now().toString(36) + ":" + Math.random().toString(36).slice(2)
    readonly property var persisted: Object.assign(defaults(), saved[wallpaperKey] || {})
    readonly property var fields: [
        {key:"brightness",label:qsTr("Brightness"),min:0,max:200,initial:100,unit:"%"},
        {key:"contrast",label:qsTr("Contrast"),min:0,max:200,initial:100,unit:"%"},
        {key:"saturation",label:qsTr("Saturation"),min:0,max:200,initial:100,unit:"%"},
        {key:"hue",label:qsTr("Hue"),min:-180,max:180,initial:0,unit:"°"},
        {key:"gamma",label:qsTr("Gamma"),min:25,max:300,initial:100,unit:""},
        {key:"temperature",label:qsTr("Warmth"),min:-100,max:100,initial:0,unit:""}
    ]
    readonly property bool modified: fields.some(field => draft[field.key] !== field.initial)
    spacing: theme.spacingSmall
    function defaults() { return {brightness:100,contrast:100,saturation:100,hue:0,gamma:100,temperature:0} }
    function synchronize() {
        if (draftKey !== wallpaperKey) {
            preview.stop()
            editingField = ""
            pendingRequest = ""
            draftKey = wallpaperKey
        }
        // A settings publication is not necessarily the response to our edit.
        // Keep the local draft until the matching commit has completed.
        if (editingField === "" && pendingRequest === "")
            draft = persisted
    }
    onWallpaperKeyChanged: synchronize()
    onPersistedChanged: synchronize()
    Component.onCompleted: synchronize()
    function update(field, next, commit) {
        if (!wallpaperKey || wallpaperKey !== draftKey) return
        const value = Object.assign({}, draft)
        value[field] = Math.round(next)
        draft = value
        if (commit) commitDraft()
        else if (activeWallpaper && !preview.running) preview.start()
    }
    function commitDraft() {
        preview.stop()
        if (!wallpaperKey || wallpaperKey !== draftKey) return
        pendingRequest = requestPrefix + ":" + (++requestSerial)
        Wallpapers.setWallpaperColor(wallpaperKey, JSON.stringify(draft), true, pendingRequest)
    }
    Connections {
        target: Wallpapers
        function onColorFinished(key, request, success) {
            if (key !== colorPanel.wallpaperKey || request !== colorPanel.pendingRequest) return
            colorPanel.pendingRequest = ""
            // The backend publishes the saved state before acknowledging.
            // On failure restore the last confirmed settings, not a stale drag.
            colorPanel.synchronize()
        }
    }
    Timer {
        id: preview
        interval: 100
        repeat: false
        onTriggered: if (colorPanel.wallpaperKey === colorPanel.draftKey && colorPanel.activeWallpaper)
            Wallpapers.setWallpaperColor(colorPanel.wallpaperKey, JSON.stringify(colorPanel.draft), false, "")
    }
    RowLayout {
        Layout.fillWidth: true
        Shared.AppButton {
            Layout.fillWidth: true
            theme: colorPanel.theme
            flat: true
            text: qsTr("Color adjustment")
            iconText: colorPanel.expanded ? "" : ""
            onClicked: colorPanel.expanded = !colorPanel.expanded
        }
        IconButton {
            theme: colorPanel.theme
            iconText: ""
            tip: qsTr("Restore original colors")
            visible: colorPanel.modified
            enabled: !Wallpapers.busy
            onClicked: {
                preview.stop()
                colorPanel.draft = colorPanel.defaults()
                colorPanel.commitDraft()
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: colorPanel.expanded
        visible: active
        sourceComponent: ColumnLayout {
            spacing: colorPanel.theme.spacingSmall
            Repeater {
                model: colorPanel.fields
                delegate: ColumnLayout {
                    id: colorField
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: colorPanel.theme.spacingMicro
                    Shared.LabelText {
                        text: modelData.label
                        color: colorPanel.theme.textPrimary
                    }
                    Shared.AppSlider {
                        objectName: "wallpaperColorSlider_" + modelData.key
                        Layout.fillWidth: true
                        theme: colorPanel.theme
                        from: modelData.min
                        to: modelData.max
                        stepSize: 1
                        modelValueEnabled: true
                        modelValue: Number(colorPanel.draft[colorField.modelData.key] ?? colorField.modelData.initial)
                        enabled: colorPanel.wallpaperKey !== ""
                        detentEnabled: true
                        detentValue: modelData.initial
                        showEndpointGlyphs: false
                        showValueLabel: true
                        showValueTooltip: false
                        valueLabelWidth: 62
                        valueText: modelData.key === "gamma" ? (displayedValue / 100).toFixed(2)
                            : String(Math.round(displayedValue)) + modelData.unit
                        property bool edited: false
                        onValueEdited: next => {
                            if (pressed) {
                                edited = true
                                colorPanel.editingField = modelData.key
                            }
                            colorPanel.update(modelData.key, next, !pressed)
                        }
                        onPressedChanged: {
                            if (pressed) {
                                edited = false
                                colorPanel.editingField = modelData.key
                            } else if (colorPanel.editingField === modelData.key) {
                                // AppSlider may resync its native value on release.
                                // The draft already contains the last user edit.
                                if (edited) colorPanel.commitDraft()
                                edited = false
                                colorPanel.editingField = ""
                                colorPanel.synchronize()
                            }
                        }
                    }
                }
            }
            Shared.BodyText {
                Layout.fillWidth: true
                color: colorPanel.theme.textTertiary
                wrapMode: Text.WordWrap
                text: colorPanel.activeWallpaper ? qsTr("Applies to the wallpaper only, not to windows.")
                    : qsTr("Saved for when this wallpaper is applied.")
            }
        }
    }
}
