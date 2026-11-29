import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import Astrea.Shared as Shared
import Astrea.Wallpapers

ApplicationWindow {
    id: window

    readonly property var theme: Shared.AppThemeDefault
    readonly property var library: parse(Wallpapers.libraryJson, ({ pictures: [], animated: [] }))
    readonly property var engineState: parse(Wallpapers.stateJson, ({}))
    readonly property var engineSettings: parse(Wallpapers.settingsJson, ({}))
    readonly property var groupState: parse(Wallpapers.groupsJson, ({ groups: [] }))
    readonly property var groups: groupState.groups || []
    // "all", "pictures", "animated" or "group:<id>"
    property string view: "all"
    property string search: ""
    readonly property string groupId: view.startsWith("group:") ? view.slice(6) : ""
    readonly property var currentGroup: groups.find(g => g.id === groupId) || null
    // The wallpaper shown in the side panel: the one last clicked, or the
    // one on the desktop.
    property string selectedKey: ""
    property string pendingKey: ""
    property int applyRequest: 0
    readonly property var currentKeys: engineState.currentKeys || []

    function applyItem(item) {
        if (!item || item.missing) return
        select(item)
        if (pendingKey === item.key) return
        if (pendingKey === "" && currentKeys.indexOf(item.key) >= 0) return
        pendingKey = item.key
        applyRequest = applyRequest >= 2147483646 ? 1 : applyRequest + 1
        Wallpapers.apply(item.key, applyRequest)
    }
    property bool inspectorOpen: true
    readonly property var inspected: selectedKey !== "" ? libraryItem(selectedKey)
        : (library.pictures.concat(library.animated).find(i => i.current) || null)

    function select(item) {
        window.selectedKey = item.key
        window.inspectorOpen = true
    }

    function parse(text, fallback) {
        try { return JSON.parse(text) } catch (error) { return fallback }
    }

    function libraryItem(key) {
        return library.pictures.find(i => i.key === key)
            || library.animated.find(i => i.key === key) || null
    }

    function visibleItems() {
        let items
        if (currentGroup) {
            items = currentGroup.items.map((stored, index) => {
                const live = libraryItem(stored.key)
                const item = Object.assign({}, stored, live || {}, { missing: !live, groupIndex: index })
                item.playingInGroup = currentGroup.rotating && currentGroup.currentIndex === index
                return item
            })
        } else if (view === "pictures") {
            items = library.pictures
        } else if (view === "animated") {
            items = library.animated
        } else {
            items = library.pictures.concat(library.animated)
        }
        const query = search.trim().toLowerCase()
        if (query === "")
            return items
        return items.filter(i => (i.name || "").toLowerCase().includes(query)
            || (i.type || "").toLowerCase().includes(query)
            || (i.tags || []).some(t => String(t).toLowerCase().includes(query)))
    }

    title: "Wallpapers"
    visible: !Wallpapers.startHidden
    width: 1340
    height: Math.min(760, Screen.desktopAvailableHeight - 32)
    minimumWidth: 1000
    minimumHeight: 560
    // Release Qt resources after the visible-only loader is destroyed.
    onVisibleChanged: if (!visible) Qt.callLater(() => { if (!window.visible) window.releaseResources() })
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    font.family: theme.fontFamily
    font.pixelSize: theme.fontSizeNormal
    background: Rectangle { color: "transparent" }

    // A closed window keeps a timed group rotating in the background; the
    // next launch shows it again.
    onClosing: close => {
        if (groupState.rotationTimed) {
            close.accepted = false
            window.hide()
        } else {
            Qt.quit()
        }
    }

    Connections {
        target: Wallpapers
        function onApplyFinished(request, success) {
            if (request === window.applyRequest)
                window.pendingKey = ""
        }
        function onShowRequested() {
            window.show()
            window.raise()
            window.requestActivate()
        }
    }

    Timer {
        // A background start with nothing to rotate has no reason to stay.
        interval: 4000
        running: Wallpapers.startHidden
        onTriggered: if (!window.visible && !window.groupState.rotationTimed) Qt.quit()
    }

    Shortcut { sequences: [StandardKey.Find]; onActivated: searchField.focusField(true) }
    Shortcut { sequences: [StandardKey.Refresh]; onActivated: Wallpapers.refresh() }
    Shortcut { sequences: [StandardKey.Close, StandardKey.Quit]; onActivated: window.close() }

    FileDialog {
        id: importDialog
        title: "Add Pictures"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.avif *.jxl *.bmp)"]
        onAccepted: Wallpapers.importFiles(JSON.stringify(selectedFiles.map(url => url.toString())))
    }

    Shared.AppWindowFrame {
        anchors.fill: parent
        theme: window.theme

        RowLayout {
            id: titlebar
            anchors { top: parent.top; left: parent.left; right: parent.right; leftMargin: 18; rightMargin: 16 }
            height: 44
            visible: window.visible
            spacing: 12
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Shared.TitleText {
                    anchors.centerIn: parent
                    text: qsTr("Wallpapers")
                    color: window.theme.textSecondary
                    font.pixelSize: window.theme.fontSizeNormal
                }
                DragHandler {
                    target: null
                    acceptedButtons: Qt.LeftButton
                    onActiveChanged: if (active) window.startSystemMove()
                }
                TapHandler {
                    acceptedButtons: Qt.LeftButton
                    onDoubleTapped: windowControls.toggleMaximized()
                }
            }
            Shared.AppWindowControls {
                id: windowControls
                theme: window.theme
                targetWindow: window
            }
        }

        // The whole UI is torn down while hidden so a background rotation
        // holds no textures.
        Loader {
            anchors { fill: parent; topMargin: titlebar.height }
            active: window.visible
            sourceComponent: RowLayout {
                spacing: 0

                Sidebar {
                    Layout.preferredWidth: 236
                    Layout.fillHeight: true
                    theme: window.theme
                    view: window.view
                    groups: window.groups
                    pictureCount: window.library.pictures.length
                    animatedCount: window.library.animated.length
                    engineInstalled: !!window.engineState.engineInstalled
                    onSelect: id => { window.view = id; window.search = "" }
                    onNewGroup: nameDialog.ask("New Group", "", name => {
                        window.view = "group:" + Wallpapers.createGroup(name, "")
                    })
                }

                Item {
                    id: contentPane
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    function openMenu(item, x, y) {
                        const entries = [{ text: "Set as Wallpaper", glyph: "check", action: "apply" }]
                        if (item.source === "engine")
                            entries.push({ text: "Properties…", glyph: "settings", action: "properties" })
                        entries.push({ text: "" })
                        for (const group of window.groups) {
                            if (!group.items.some(i => i.key === item.key))
                                entries.push({ text: "Add to “" + group.name + "”", glyph: "plus", action: "add:" + group.id })
                        }
                        entries.push({ text: "New Group with This…", glyph: "folder", action: "newgroup" })
                        if (window.currentGroup) {
                            entries.push({ text: "" })
                            if (item.groupIndex > 0)
                                entries.push({ text: "Move Earlier", glyph: "chevron-left", action: "earlier" })
                            if (item.groupIndex < window.currentGroup.items.length - 1)
                                entries.push({ text: "Move Later", glyph: "chevron-right", action: "later" })
                            entries.push({ text: "Remove from Group", glyph: "minus", action: "ungroup" })
                        }
                        if (item.removable) {
                            entries.push({ text: "" })
                            entries.push({ text: "Delete Wallpaper", glyph: "close", action: "delete" })
                        }
                        menu.target = item
                        const point = contentPane.mapFromItem(null, x, y)
                        menu.popup(point.x, point.y, entries)
                    }

                    function runMenuAction(action, item) {
                        if (action === "apply")
                            window.applyItem(item)
                        else if (action === "properties")
                            window.select(item)
                        else if (action.startsWith("add:"))
                            Wallpapers.addToGroup(action.slice(4), item.key)
                        else if (action === "newgroup")
                            nameDialog.ask("New Group", "", name => { window.view = "group:" + Wallpapers.createGroup(name, item.key) })
                        else if (action === "earlier")
                            Wallpapers.moveInGroup(window.groupId, item.groupIndex, item.groupIndex - 1)
                        else if (action === "later")
                            Wallpapers.moveInGroup(window.groupId, item.groupIndex, item.groupIndex + 1)
                        else if (action === "ungroup")
                            Wallpapers.removeFromGroup(window.groupId, item.key)
                        else if (action === "delete")
                            Wallpapers.removeStatic(item.id)
                    }

                    ColumnLayout {
                        anchors { fill: parent; margins: 20; topMargin: 18 }
                        spacing: 14

                        Shared.AppPageHeader {
                            Layout.bottomMargin: 0
                            visible: window.view !== "settings"
                            theme: window.theme
                            title: window.currentGroup ? window.currentGroup.name
                                : window.view === "settings" ? "Settings"
                                : window.view === "pictures" ? "Pictures"
                                : window.view === "animated" ? "Animated" : "All Wallpapers"
                            subtitle: {
                                if (window.view === "settings")
                                    return "Animated wallpapers"
                                const count = window.currentGroup ? window.currentGroup.items.length : window.visibleItems().length
                                return count + (count === 1 ? " wallpaper" : " wallpapers")
                            }

                            RowLayout {
                                spacing: 10

                                Shared.AppSearchField {
                                    id: searchField
                                    visible: window.view !== "settings"
                                    Layout.preferredWidth: 240
                                    controlHeight: 34
                                    theme: window.theme
                                    placeholderText: "Search"
                                    text: window.search
                                    onTextEdited: value => window.search = value
                                    onCleared: window.search = ""
                                }

                                Shared.AppButton {
                                    theme: window.theme
                                    visible: !window.currentGroup && window.view !== "animated" && window.view !== "settings"
                                    iconText: ""
                                    text: "Add Pictures"
                                    onClicked: importDialog.open()
                                }

                                IconButton {
                                    theme: window.theme
                                    iconText: ""
                                    tip: "Refresh"
                                    enabled: !Wallpapers.busy
                                    onClicked: Wallpapers.refresh()
                                }

                            }
                        }

                        GroupHeader {
                            Layout.fillWidth: true
                            visible: !!window.currentGroup
                            theme: window.theme
                            group: window.currentGroup
                            nextSwitchMs: window.groupState.nextSwitchMs || 0
                            onRename: nameDialog.ask("Rename Group", window.currentGroup.name,
                                name => Wallpapers.renameGroup(window.groupId, name))
                            onRemove: {
                                Wallpapers.deleteGroup(window.groupId)
                                window.view = "all"
                            }
                        }

                        EngineBar {
                            Layout.fillWidth: true
                            visible: !window.currentGroup && window.view === "animated" && window.engineState.engineInstalled
                            theme: window.theme
                            engine: window.engineState
                            settingsShown: false
                            onSettingsRequested: {
                                window.view = "settings"
                                window.search = ""
                                settingsPage.selectCategory("provider")
                            }
                        }

                        EngineSettingsPage {
                            id: settingsPage
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: window.view === "settings"
                            theme: window.theme
                            settings: window.engineSettings
                            engine: window.engineState
                        }

                        WallpaperGrid {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: window.view !== "settings"
                            theme: window.theme
                            items: visible ? window.visibleItems() : []
                            scope: window.view + "\u0000" + window.search.trim().toLowerCase()
                            emptyText: window.currentGroup
                                ? "This group is empty. Right-click any wallpaper and choose “Add to “" + window.currentGroup.name + "””."
                                : window.search !== "" ? "No wallpapers match “" + window.search + "”."
                                : window.view === "animated"
                                    ? (window.engineState.engineInstalled
                                        ? (window.engineState.engineError || "The engine library is empty. Add Wallpaper Engine projects to Waywallen.")
                                        : "Animated wallpapers need the Astrea Wallpaper Engine plugin (Waywallen).")
                                : (window.engineState.paperError || "No wallpapers yet.")
                            // As in Wallpaper Engine, a click applies the
                            // wallpaper and shows it in the side panel.
                            selectedKey: window.selectedKey
                            pendingKey: window.pendingKey
                            currentKeys: window.currentKeys
                            onActivated: item => window.applyItem(item)
                            onContextRequested: (item, x, y) => contentPane.openMenu(item, x, y)
                            onPropertiesRequested: item => window.select(item)
                        }
                    }

                    // Status line for errors and confirmations.
                    Rectangle {
                        id: toast
                        readonly property string message: Wallpapers.lastError || Wallpapers.notice
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 18 }
                        width: Math.min(parent.width - 60, toastText.implicitWidth + 36)
                        height: 36
                        radius: 18
                        color: Wallpapers.lastError ? Qt.rgba(0.55, 0.12, 0.10, 0.94)
                            : (window.theme.isLight ? Qt.rgba(0.12, 0.12, 0.13, 0.92) : Qt.rgba(0.24, 0.24, 0.26, 0.96))
                        opacity: message !== "" ? 1 : 0
                        visible: opacity > 0
                        Behavior on opacity { NumberAnimation { duration: window.theme.animationNormal } }
                        onMessageChanged: if (message !== "") hideTimer.restart()

                        Text {
                            id: toastText
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth, parent.width - 36)
                            text: toast.message
                            color: "white"
                            elide: Text.ElideRight
                            font.pixelSize: window.theme.fontSizeNormal
                        }
                        Timer {
                            id: hideTimer
                            interval: Wallpapers.lastError ? 6000 : 2600
                            onTriggered: Wallpapers.clearMessages()
                        }
                        MouseArea { anchors.fill: parent; onClicked: Wallpapers.clearMessages() }
                    }

                    BusyIndicator {
                        anchors { right: parent.right; bottom: parent.bottom; margins: 22 }
                        width: 22
                        height: 22
                        running: Wallpapers.busy
                        visible: running
                    }

                    // The Eclipse menu in its own blurred popup surface.
                    Shared.AppActionMenu {
                        id: menu
                        property var target: null
                        menuWidth: 240
                        onTriggered: action => contentPane.runMenuAction(action, target)
                    }

                    NameDialog {
                        id: nameDialog
                        theme: window.theme
                    }
                }

                PropertiesPanel {
                    Layout.preferredWidth: 330
                    Layout.fillHeight: true
                    Layout.topMargin: 18
                    Layout.bottomMargin: 18
                    Layout.rightMargin: 18
                    visible: window.view !== "settings" && window.inspectorOpen && !!window.inspected
                    theme: window.theme
                    target: window.inspected
                    applying: !!window.inspected && window.pendingKey === window.inspected.key
                    onApplyRequested: item => window.applyItem(item)
                    onCloseRequested: window.inspectorOpen = false
                }
            }
        }
    }
}
