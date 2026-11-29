import QtQuick
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.Wallpapers

ColumnLayout {
    id: root
    property var theme
    property string wallpaperKey: ""
    property bool activeWallpaper: false
    property var saved: ({})
    property var draft: defaults()
    property string draftKey: ""
    property bool expanded: false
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
            if (preview.running) preview.stop()
            draftKey = wallpaperKey
        }
        if (!preview.running)
            draft = Object.assign(defaults(), saved[wallpaperKey] || {})
    }
    onWallpaperKeyChanged: synchronize()
    onSavedChanged: synchronize()
    Component.onCompleted: synchronize()
    function update(field, next, commit) {
        if (!wallpaperKey || wallpaperKey !== draftKey || Wallpapers.busy) return
        const value = Object.assign({}, draft)
        value[field] = Math.round(next)
        draft = value
        if (commit) {
            preview.stop()
            Wallpapers.setWallpaperColor(wallpaperKey, JSON.stringify(draft), true)
        } else if (activeWallpaper && !preview.running) preview.start()
    }
    Timer {
        id: preview
        interval: 100
        repeat: false
        onTriggered: if (root.wallpaperKey === root.draftKey && root.activeWallpaper)
            Wallpapers.setWallpaperColor(root.wallpaperKey, JSON.stringify(root.draft), false)
    }
    RowLayout {
        Layout.fillWidth: true
        Shared.AppButton {
            Layout.fillWidth: true
            theme: root.theme
            flat: true
            text: qsTr("Color adjustment")
            iconText: root.expanded ? "" : ""
            onClicked: root.expanded = !root.expanded
        }
        IconButton {
            theme: root.theme
            iconText: ""
            tip: qsTr("Restore original colors")
            visible: root.modified
            enabled: !Wallpapers.busy
            onClicked: {
                preview.stop()
                root.draft = root.defaults()
                Wallpapers.setWallpaperColor(root.wallpaperKey, JSON.stringify(root.draft), true)
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: root.expanded
        visible: active
        sourceComponent: ColumnLayout {
            spacing: root.theme.spacingSmall
            Repeater {
                model: root.fields
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: root.theme.spacingMicro
                    Shared.LabelText {
                        text: modelData.label
                        color: root.theme.textPrimary
                    }
                    Shared.AppSlider {
                        Layout.fillWidth: true
                        theme: root.theme
                        from: modelData.min
                        to: modelData.max
                        stepSize: 1
                        modelValueEnabled: true
                        modelValue: root && root.draft && modelData ? (root.draft[modelData.key] ?? modelData.initial) : 100
                        enabled: !Wallpapers.busy
                        detentEnabled: true
                        detentValue: modelData.initial
                        showEndpointGlyphs: false
                        showValueLabel: true
                        valueLabelWidth: 62
                        valueText: modelData.key === "gamma" ? (displayedValue / 100).toFixed(2)
                            : String(Math.round(displayedValue)) + modelData.unit
                        property bool edited: false
                        onValueEdited: next => {
                            if (pressed) edited = true
                            root.update(modelData.key, next, !pressed)
                        }
                        onPressedChanged: if (!pressed && edited) {
                            edited = false
                            root.update(modelData.key, displayedValue, true)
                        }
                    }
                }
            }
            Shared.BodyText {
                Layout.fillWidth: true
                color: root.theme.textTertiary
                wrapMode: Text.WordWrap
                text: root.activeWallpaper ? qsTr("Applies to the wallpaper only, not to windows.")
                    : qsTr("Saved for when this wallpaper is applied.")
            }
        }
    }
}
