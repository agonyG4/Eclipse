import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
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
    readonly property bool loaded: animated && engineRunning && String(model.wallpaperId) === String(target.id)
    property bool applying: false
    signal applyRequested(var item)
    signal closeRequested()

    property string requestedId: ""
    readonly property bool engineRunning: {
        try { return JSON.parse(Wallpapers.stateJson).engineRunning === true } catch (error) { return false }
    }
    readonly property var colorSettings: {
        try { return JSON.parse(Wallpapers.settingsJson).wallpaperColors || ({}) } catch (error) { return ({}) }
    }
    readonly property var rows: loaded ? visibleRows(model.items || []) : []
    readonly property int modifiedCount: loaded ? (model.items || []).filter(item => item.modified).length : 0
    readonly property string panelId: target ? String(target.key) : ""
    property bool showUnsupported: false
    property string renderedPanelId: ""
    StableModel { id: stableRows }

    Timer { id: rowSyncTimer; interval: 0; onTriggered: root.syncRows() }
    Timer { id: propertyRequestTimer; interval: 0; onTriggered: root.requestProperties() }

    function syncRows() {
        if (renderedPanelId !== panelId) {
            renderedPanelId = panelId
            showUnsupported = false
            stableRows.clear()
            if (propertiesScroll.contentItem)
                propertiesScroll.contentItem.contentY = 0
        }
        if (!loaded) return
        stableRows.synchronize(presentationRows(rows), item => item.key)
    }
    onRowsChanged: rowSyncTimer.restart()
    onPanelIdChanged: rowSyncTimer.restart()
    onShowUnsupportedChanged: rowSyncTimer.restart()
    Component.onCompleted: rowSyncTimer.restart()

    function presentationRows(items) {
        const general = [], authored = [], unsupported = []
        let group = null
        for (const item of items) {
            if (item.type === "group") { group = item; continue }
            if (!item.supported && ["text", "label"].indexOf(item.type) < 0) {
                unsupported.push(item)
                continue
            }
            if (item.key.startsWith("waywallen.")) {
                general.push(item)
                continue
            }
            if (group && (authored.length === 0 || authored[authored.length - 1].sectionKey !== group.key)) {
                authored.push(Object.assign({}, group, {sectionKey: group.key}))
            }
            authored.push(Object.assign({}, item, {sectionKey: group ? group.key : ""}))
        }
        const result = []
        if (general.length) result.push({key:"@general",type:"group",text:qsTr("GENERAL")}, ...general)
        if (authored.length) result.push({key:"@scene",type:"group",text:qsTr("WALLPAPER OPTIONS")}, ...authored)
        if (unsupported.length) {
            result.push({key:"@unsupported",type:"unsupportedHeader",text:qsTr("Unavailable options") + " (" + unsupported.length + ")"})
            if (showUnsupported) result.push(...unsupported)
        }
        return result
    }

    function requestProperties() {
        if (!target || target.source !== "engine" || target.missing || !visible || !engineRunning || Wallpapers.busy) return
        if (requestedId === String(target.id)) return
        requestedId = String(target.id)
        Wallpapers.loadProperties(requestedId)
    }
    onTargetChanged: {
        if (!target || target.source !== "engine") requestedId = ""
        propertyRequestTimer.restart()
    }
    onVisibleChanged: propertyRequestTimer.restart()
    onEngineRunningChanged: {
        requestedId = ""
        propertyRequestTimer.restart()
    }
    Connections {
        target: Wallpapers
        function onBusyChanged() {
            if (!Wallpapers.busy) propertyRequestTimer.restart()
        }
    }

    // Interpret the supported condition grammar without executing author code.
    // Unknown syntax/properties remain visible rather than hiding a control.
    function conditionMatches(expression, values) {
        if (typeof expression !== "string" || !expression.trim()) return true
        if (expression.length > 4096) return true
        const tokens = expression.match(/(?:[A-Za-z_$][\w$]*\s*\.\s*value\b|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|===|!==|==|!=|<=|>=|&&|\|\||\.includes\b|[!<>()\[\],]|[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|true\b|false\b|null\b|\s+|.)/g) || []
        const parts = tokens.filter(t => t.trim())
        let at = 0
        if (parts.length > 512) return true
        let valid = true
        function take(t) { if (parts[at] !== t) return false; ++at; return true }
        function atom() {
            if (take("!")) { const v = atom(); return v === undefined ? v : !v }
            if (take("(")) { const v = orExpr(); if (!take(")")) valid = false; return v }
            if (take("[")) {
                const list = []
                if (!take("]")) {
                    do { list.push(atom()) } while (take(","))
                    if (!take("]")) valid = false
                }
                if (!take(".includes") || !take("(")) { valid = false; return undefined }
                const value = atom()
                if (!take(")")) valid = false
                return value === undefined || list.some(v => v === undefined) ? undefined : list.some(v => v === value || String(v) === String(value))
            }
            const t = parts[at++]
            if (t === undefined) { valid = false; return undefined }
            const name = /^([A-Za-z_$][\w$]*)\s*\.\s*value$/.exec(t)
            if (name) return values[name[1]]
            if (t === "true") return true
            if (t === "false") return false
            if (t === "null") return null
            if (/^["']/.test(t)) return t.slice(1, -1).replace(/\\(["'\\])/g, "$1")
            if (/^[+-]?(?:\d|\.\d)/.test(t)) return Number(t)
            valid = false
            return undefined
        }
        function compare() {
            const left = atom(), op = parts[at]
            if (["==", "!=", "===", "!==", "<", "<=", ">", ">="].indexOf(op) < 0) return left
            ++at
            const right = atom()
            if (left === undefined || right === undefined) return undefined
            switch (op) {
            case "==": return left == right
            case "!=": return left != right
            case "===": return left === right
            case "!==": return left !== right
            case "<": return left < right
            case "<=": return left <= right
            case ">": return left > right
            case ">=": return left >= right
            }
        }
        function andExpr() {
            let v = compare()
            while (take("&&")) {
                const right = compare()
                v = (v !== undefined && !v) || (right !== undefined && !right) ? false
                    : v === undefined || right === undefined ? undefined : true
            }
            return v
        }
        function orExpr() {
            let v = andExpr()
            while (take("||")) {
                const right = andExpr()
                v = (v !== undefined && !!v) || (right !== undefined && !!right) ? true
                    : v === undefined || right === undefined ? undefined : false
            }
            return v
        }
        const result = orExpr()
        return !valid || at !== parts.length || result === undefined || !!result
    }

    function visibleRows(items) {
        const values = Object.create(null)
        for (const item of items) values[item.key] = item.value
        const rows = []
        let group = null
        let groupShown = false
        for (const item of items) {
            if (item.type === "group") {
                group = item
                groupShown = false
                continue
            }
            if (!conditionMatches(item.condition, values) ||
                    (group && !conditionMatches(group.condition, values))) continue
            if (group && !groupShown) { rows.push(group); groupShown = true }
            rows.push(item)
        }
        return rows
    }

    function send(item, value) {
        if (!loaded || !target || !item || !item.supported || !visible || Wallpapers.busy || item.wallpaperId !== String(target.id)) return
        const wire = String(value)
        if (wire !== String(item.value))
            Wallpapers.setWallpaperProperty(String(target.id), item.key, wire)
    }

    // Preserve the optional alpha component used by some projects.
    function toColor(value) {
        const parts = String(value).trim().split(/\s+/).map(Number)
        if (parts.length >= 3 && parts.every(n => !isNaN(n)))
            return Qt.rgba(parts[0], parts[1], parts[2], parts.length >= 4 ? parts[3] : 1)
        return String(value).startsWith("#") ? value : "#808080"
    }
    function fromColor(color, hasAlpha) {
        const parts = [color.r, color.g, color.b]
        if (hasAlpha) parts.push(color.a)
        return parts.map(n => n.toFixed(4)).join(" ")
    }

    radius: 14
    // The SDK card color is a translucent wash, not a standalone opaque color.
    readonly property color surfaceBase: root.theme.isLight ? "#f6f7fa" : "#1c1c1e"
    color: {
        const wash = root.theme.cardBg
        const base = root.surfaceBase
        const a = wash.a
        return Qt.rgba(base.r * (1-a) + wash.r * a, base.g * (1-a) + wash.g * a,
                       base.b * (1-a) + wash.b * a, 1)
    }
    border.width: 1
    border.color: root.theme.hairline

    // Prevent empty areas of the floating inspector from clicking through.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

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
                WallpaperPreview {
                    anchors.fill: parent
                    source: root.target ? (root.target.preview || "") : ""
                    animated: !!root.target && !!root.target.animatedPreview
                    animate: previewHover.hovered
                    radius: parent.radius
                    previewLogicalWidth: 384
                    maximumPixelWidth: 1024
                    HoverHandler { id: previewHover }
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
                IconButton {
                    theme: root.theme
                    iconText: ""
                    tip: qsTr("Close inspector")
                    minWidth: 30
                    onClicked: root.closeRequested()
                }
            }

            Text {
                Layout.fillWidth: true
                visible: !!root.target && !!root.target.description
                text: root.target ? (root.target.description || "") : ""
                textFormat: Text.PlainText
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
                enabled: !root.applying
                text: root.applying ? qsTr("Applying…") : qsTr("Set as Wallpaper")
                iconText: ""
                onClicked: root.applyRequested(root.target)
            }

            RowLayout {
                Layout.fillWidth: true
                visible: root.animated
                spacing: root.theme.spacingSmall
                Shared.AppSectionHeader {
                    Layout.fillWidth: true
                    theme: root.theme
                    text: qsTr("PROPERTIES")
                }
                IconButton {
                    theme: root.theme
                    iconText: ""
                    tip: qsTr("Restore all wallpaper defaults")
                    controlWidth: 30
                    controlHeight: 28
                    enabled: root.loaded && root.modifiedCount > 0 && !Wallpapers.busy
                    visible: root.modifiedCount > 0
                    onClicked: {
                        resetDialog.wallpaperId = String(root.target.id)
                        resetDialog.open()
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: root.loaded && root.rows.length === 0
                text: "This wallpaper has no adjustable properties."
                wrapMode: Text.WordWrap
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeSmall
            }
            Text {
                Layout.fillWidth: true
                visible: root.animated && !root.loaded
                text: root.engineRunning ? qsTr("Loading properties…")
                    : qsTr("Apply this wallpaper to start its engine.")
                wrapMode: Text.WordWrap
                color: root.theme.textTertiary
                font.pixelSize: root.theme.fontSizeSmall
            }


            ScrollView {
                id: propertiesScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                visible: !!root.target

                ColumnLayout {
                    width: propertiesScroll.availableWidth
                    spacing: root.theme.spacingSmall
                    ColorAdjustment {
                        Layout.fillWidth: true
                        theme: root.theme
                        wallpaperKey: root.panelId
                        activeWallpaper: !!root.target && !!root.target.current
                        saved: root.colorSettings
                    }
                    Repeater {
                        model: root.loaded ? stableRows : 0
                        delegate: ColumnLayout {
                            id: row
                            required property string payload
                            readonly property var entry: JSON.parse(payload)
                            readonly property bool heading: entry.type === "group" || entry.type === "unsupportedHeader"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: root.theme.spacingMicro

                            Loader {
                                Layout.fillWidth: true
                                Layout.topMargin: root.theme.spacingSmall
                                active: row.entry.type === "group"
                                visible: active
                                sourceComponent: Shared.AppSectionHeader {
                                    theme: root.theme
                                    text: row.entry.text
                                }
                            }
                            Loader {
                                Layout.fillWidth: true
                                active: row.entry.type === "unsupportedHeader"
                                visible: active
                                sourceComponent: Shared.AppButton {
                                    theme: root.theme
                                    flat: true
                                    text: row.entry.text
                                    iconText: root.showUnsupported ? "⌃" : "⌄"
                                    onClicked: root.showUnsupported = !root.showUnsupported
                                }
                            }
                            // Reserve the reset slot before the trailing control,
                            // so modified values never move the toggle or color.
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.minimumHeight: 32
                                visible: !row.heading
                                spacing: root.theme.spacingSmall
                                Shared.LabelText {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: row.entry.text
                                    textFormat: Text.PlainText
                                    wrapMode: Text.WordWrap
                                    color: row.entry.supported ? root.theme.textPrimary : root.theme.textSecondary
                                }
                                Item {
                                    Layout.preferredWidth: 30
                                    Layout.preferredHeight: 30
                                    visible: row.entry.supported === true
                                    IconButton {
                                        anchors.centerIn: parent
                                        theme: root.theme
                                        iconText: ""
                                        tip: qsTr("Restore default: ") + row.entry.text
                                        controlWidth: 30
                                        controlHeight: 28
                                        minWidth: 30
                                        visible: row.entry.modified === true
                                        enabled: !Wallpapers.busy
                                        onClicked: if (root.loaded && root.target && row.entry.wallpaperId === String(root.target.id))
                                            Wallpapers.resetWallpaperProperty(String(root.target.id), row.entry.key)
                                    }
                                }
                                Loader {
                                    Layout.preferredWidth: 48
                                    active: row.entry.type === "bool" && row.entry.supported
                                    visible: active
                                    sourceComponent: Shared.AppToggle {
                                        theme: root.theme
                                        accessibleName: row.entry.text
                                        enabled: !Wallpapers.busy
                                        checked: row.entry.value === true
                                        onToggled: value => root.send(row.entry, value ? "true" : "false")
                                    }
                                }
                                Loader {
                                    Layout.preferredWidth: 48
                                    active: row.entry.type === "color" && row.entry.supported
                                    visible: active
                                    sourceComponent: Shared.AppButton {
                                        theme: root.theme
                                        controlWidth: 48
                                        controlHeight: 32
                                        enabled: !Wallpapers.busy
                                        Accessible.name: row.entry.text
                                        onClicked: picker.openFor(row.entry)
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 30
                                            height: 20
                                            radius: 5
                                            color: root.toColor(row.entry.value)
                                            border.width: 1
                                            border.color: root.theme.cardBorder
                                        }
                                    }
                                }
                            }
                            Loader {
                                Layout.fillWidth: true
                                active: row.entry.type === "slider" && row.entry.supported
                                visible: active
                                sourceComponent: Shared.AppSlider {
                                    id: slider
                                    theme: root.theme
                                    from: Number(row.entry.min)
                                    to: Number(row.entry.max)
                                    stepSize: Number(row.entry.step)
                                    enabled: !Wallpapers.busy
                                    modelValueEnabled: true
                                    modelValue: Number(row.entry.value ?? 0)
                                    detentEnabled: row.entry.default !== null && isFinite(Number(row.entry.default))
                                        && Number(row.entry.default) > from && Number(row.entry.default) < to
                                    detentValue: Number(row.entry.default ?? from)
                                    showEndpointGlyphs: false
                                    showValueTooltip: false
                                    showValueLabel: true
                                    valueLabelWidth: 64
                                    valueText: Number(displayedValue).toFixed(row.entry.precision || 0) + (row.entry.suffix || "")
                                    property var pendingValue: null
                                    onValueEdited: function(next) {
                                        if (pressed) pendingValue = next
                                        else root.send(row.entry, next)
                                    }
                                    onPressedChanged: {
                                        if (!pressed && pendingValue !== null) {
                                            const next = pendingValue
                                            pendingValue = null
                                            root.send(row.entry, next)
                                        }
                                    }
                                }
                            }
                            Loader {
                                Layout.fillWidth: true
                                active: row.entry.type === "combo" && row.entry.supported
                                visible: active
                                sourceComponent: Shared.AppSelect {
                                    readonly property var choices: row.entry.options || []
                                    theme: root.theme
                                    enabled: !Wallpapers.busy
                                    options: choices.map(o => String(o.label ?? o.value))
                                    selectedIndex: choices.findIndex(o => String(o.value) === String(row.entry.value))
                                    label: selectedIndex >= 0 ? options[selectedIndex] : String(row.entry.value ?? "")
                                    onSelected: index => {
                                        if (index >= 0 && index < choices.length)
                                            root.send(row.entry, choices[index].value)
                                    }
                                }
                            }
                            Loader {
                                Layout.fillWidth: true
                                active: row.entry.type === "textinput" && row.entry.supported
                                visible: active
                                sourceComponent: Shared.AppTextField {
                                    theme: root.theme
                                    text: String(row.entry.value ?? "")
                                    enabled: !Wallpapers.busy
                                    onEditingFinished: if (activeFocus || text !== String(row.entry.value ?? ""))
                                        root.send(row.entry, text)
                                }
                            }
                            Loader {
                                Layout.fillWidth: true
                                active: ["file", "directory"].indexOf(row.entry.type) >= 0 && row.entry.supported
                                visible: active
                                sourceComponent: RowLayout {
                                    Text {
                                        Layout.fillWidth: true
                                        text: String(row.entry.value || "Not selected")
                                        elide: Text.ElideMiddle
                                        color: root.theme.textSecondary
                                    }
                                    Shared.AppButton {
                                        theme: root.theme
                                        text: qsTr("Browse")
                                        enabled: !Wallpapers.busy
                                        onClicked: {
                                            attachment.entry = row.entry
                                            attachment.wallpaperId = String(root.target.id)
                                            if (row.entry.type === "file") {
                                                attachment.nameFilters = row.entry.fileType === "image" ? ["Images (*.png *.jpg *.jpeg *.webp *.gif *.bmp)", "All files (*)"] : ["All files (*)"]
                                                attachment.open()
                                            }
                                            else folder.open()
                                        }
                                    }
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: !row.heading && !row.entry.supported && ["text", "label"].indexOf(row.entry.type) < 0
                                text: qsTr("Not supported by this renderer") + " · " + row.entry.type
                                color: root.theme.textTertiary
                                wrapMode: Text.Wrap
                                font.pixelSize: root.theme.fontSizeSmall
                            }
                        }
                    }
                }
            }
        }
    }

    Shared.AppDialog {
        id: resetDialog
        theme: root.theme
        property string wallpaperId: ""
        title: qsTr("Restore defaults?")
        acceptText: qsTr("Restore")
        onAccepted: if (root.loaded && root.target && String(root.target.id) === wallpaperId && !Wallpapers.busy)
            Wallpapers.resetWallpaperProperties(wallpaperId)
        message: qsTr("All editable properties of this wallpaper will return to their original values.")
    }

    FileDialog {
        id: attachment
        property var entry: null
        property string wallpaperId: ""
        onAccepted: if (root.target && String(root.target.id) === wallpaperId)
            root.send(entry, decodeURIComponent(String(selectedFile).replace(/^file:\/\//, "")))
    }
    FolderDialog {
        id: folder
        onAccepted: if (root.target && String(root.target.id) === attachment.wallpaperId)
            root.send(attachment.entry, decodeURIComponent(String(selectedFolder).replace(/^file:\/\//, "")))
    }

    // Compact HSV picker for color properties.
    Shared.AppDialog {
        id: picker
        property var entry: null
        property string wallpaperId: ""
        property bool hasAlpha: false
        property real alpha: 1
        property real hue: 0
        property real saturation: 0
        property real lightness: 0.5
        readonly property color current: Qt.hsla(hue, saturation, lightness, alpha)
        function openFor(item) {
            entry = item
            wallpaperId = String(root.target.id)
            hasAlpha = String(item.value).trim().split(/\s+/).length === 4
            const color = root.toColor(item.value)
            alpha = color.a
            hue = Math.max(0, color.hslHue)
            saturation = color.hslSaturation
            lightness = color.hslLightness
            title = item.text
            open()
        }
        theme: root.theme
        acceptText: "Apply"
        onAccepted: if (root.target && String(root.target.id) === wallpaperId) root.send(entry, root.fromColor(current, hasAlpha))

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            radius: root.theme.controlRadius
            color: picker.current
            border.width: 1
            border.color: root.theme.cardBorder
        }
        Repeater {
            model: [["Hue", "hue"], ["Saturation", "saturation"], ["Lightness", "lightness"]].concat(picker.hasAlpha ? [["Opacity", "alpha"]] : [])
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
                    showValueTooltip: false
                    value: picker[modelData[1]]
                    onMoved: picker[modelData[1]] = value
                }
            }
        }
    }
}
