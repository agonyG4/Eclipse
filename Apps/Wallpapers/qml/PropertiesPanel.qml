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
    readonly property bool loaded: animated && model.wallpaperId === target.id
    signal closeRequested()

    property string requestedId: ""
    readonly property bool engineRunning: {
        try { return JSON.parse(Wallpapers.stateJson).engineRunning === true } catch (error) { return false }
    }
    readonly property var rows: loaded ? visibleRows(model.items || []) : []

    function requestProperties() {
        if (!animated || !target || target.missing || !visible || !engineRunning) return
        if (requestedId === String(target.id)) return
        requestedId = String(target.id)
        Wallpapers.loadProperties(requestedId)
    }
    onTargetChanged: {
        if (!target || !animated) requestedId = ""
        requestProperties()
    }
    onVisibleChanged: requestProperties()
    onEngineRunningChanged: {
        requestedId = ""
        requestProperties()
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
        if (!loaded || !target || !item || !item.supported || !visible || item.wallpaperId !== String(target.id)) return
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
                visible: root.loaded && root.rows.length === 0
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
                id: propertiesScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                visible: root.loaded

                ColumnLayout {
                    width: propertiesScroll.availableWidth
                    spacing: 12
                    Repeater {
                        model: root.rows
                        delegate: ColumnLayout {
                            id: row
                            required property var modelData
                            readonly property var entry: modelData
                            Layout.fillWidth: true
                            spacing: 6

                            Shared.AppSectionHeader {
                                Layout.fillWidth: true
                                visible: row.entry.type === "group"
                                theme: root.theme
                                text: row.entry.text
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                visible: row.entry.type !== "group"
                                Text {
                                    Layout.fillWidth: true
                                    text: row.entry.text
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap
                                    color: root.theme.textPrimary
                                    font.pixelSize: root.theme.fontSizeNormal
                                }
                                Loader {
                                    active: row.entry.type === "bool" && row.entry.supported
                                    visible: active
                                    sourceComponent: Shared.AppToggle {
                                        theme: root.theme
                                        checked: row.entry.value === true
                                        onToggled: value => root.send(row.entry, value ? "true" : "false")
                                    }
                                }
                                Loader {
                                    active: row.entry.type === "color" && row.entry.supported
                                    visible: active
                                    sourceComponent: Rectangle {
                                        implicitWidth: 26
                                        implicitHeight: 26
                                        radius: 13
                                        color: root.toColor(row.entry.value)
                                        border.width: 1
                                        border.color: root.theme.cardBorder
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: picker.openFor(row.entry)
                                        }
                                    }
                                }
                                Text {
                                    visible: row.entry.overridden === true
                                    text: "Reset"
                                    color: root.theme.accent
                                    font.pixelSize: root.theme.fontSizeSmall
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: if (root.loaded && root.target && row.entry.supported && row.entry.wallpaperId === String(root.target.id))
                                            Wallpapers.resetWallpaperProperty(String(root.target.id), row.entry.key)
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
                                    value: Number(row.entry.value ?? 0)
                                    showEndpointGlyphs: false
                                    showValueLabel: true
                                    valueText: Number(value).toFixed(row.entry.precision || 0) + (row.entry.suffix || "")
                                    property bool edited: false
                                    onValueEdited: function(next) {
                                        if (pressed) edited = true
                                        else root.send(row.entry, next)
                                    }
                                    onPressedChanged: {
                                        if (!pressed && edited) {
                                            edited = false
                                            root.send(row.entry, value)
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
                                        text: "Browse"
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
                                visible: !row.entry.supported && ["group", "text", "label"].indexOf(row.entry.type) < 0
                                text: "Unsupported property type: " + row.entry.type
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
                    value: picker[modelData[1]]
                    onMoved: picker[modelData[1]] = value
                }
            }
        }
    }
}
