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
    property string view: "home"
    property string libraryView: "all"
    property string previousView: "home"
    property string sortOrder: "library"
    property bool searchOpen: false
    readonly property bool libraryPage: ["all", "pictures", "animated", "scene", "video", "web"].includes(view) || view.startsWith("group:")
    readonly property var allItems: library.pictures.concat(library.animated)
    readonly property var recentItems: {
        const keys = [...currentKeys, ...(engineState.recentKeys || [])]
        return [...new Set(keys)].map(key => libraryItem(key)).filter(item => !!item).slice(0, 8)
    }
    function navigate(destination) {
        if (view === destination) return
        if (libraryPage && !currentGroup) libraryView = view
        view = destination
        inspectorOpen = false
        search = ""
        searchOpen = false
    }
    function showLibrary() { navigate(libraryView) }
    function showSearch() {
        // Keep the Home hero behind the morph until the user actually searches.
        if (!libraryPage && view !== "home") showLibrary()
        searchOpen = true
        Qt.callLater(() => { if (searchOpen && visible) searchField.focusField(true) })
    }
    function editSearch(value) {
        if (!libraryPage && value.trim() !== "") {
            view = libraryView
            inspectorOpen = false
        }
        search = value
    }
    function closeSearch() {
        search = ""
        searchOpen = false
        searchToggle.forceActiveFocus()
    }
    function toggleSettings() {
        if (view === "settings") navigate(previousView)
        else { previousView = view; navigate("settings") }
    }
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
        selectedKey = item.key
        if (pendingKey === item.key) return
        if (pendingKey === "" && currentKeys.indexOf(item.key) >= 0) return
        pendingKey = item.key
        applyRequest = applyRequest >= 2147483646 ? 1 : applyRequest + 1
        Wallpapers.apply(item.key, applyRequest)
    }
    property bool inspectorOpen: false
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
        } else if (["scene", "video", "web"].includes(view)) {
            items = library.animated.filter(i => i.type === view)
        } else {
            items = allItems
        }
        const query = search.trim().toLowerCase()
        if (query !== "")
            items = items.filter(i => (i.name || "").toLowerCase().includes(query)
                || (i.type || "").toLowerCase().includes(query)
                || (i.tags || []).some(t => String(t).toLowerCase().includes(query)))
        if (!currentGroup && sortOrder !== "library")
            items = items.slice().sort((a,b) => (sortOrder === "name" ? 1 : -1)
                * String(a.name || "").localeCompare(String(b.name || "")))
        return items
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

    Shortcut { sequences: [StandardKey.Find, "Ctrl+K"]; onActivated: window.showSearch() }
    Shortcut { sequence: "Escape"; enabled: window.inspectorOpen && !window.searchOpen; onActivated: window.inspectorOpen = false }
    Shortcut { sequences: [StandardKey.Refresh]; onActivated: Wallpapers.refresh() }
    Shortcut { sequences: [StandardKey.Close, StandardKey.Quit]; onActivated: window.close() }

    function droppedPictures(urls) {
        const result = []
        const seen = new Set()
        for (const url of urls || []) {
            const path = url.toString()
            if (!/^file:\/\/\//i.test(path) || !/\.(png|jpe?g|webp|avif|jxl|bmp)$/i.test(path) || seen.has(path)) continue
            seen.add(path)
            result.push(path)
            if (result.length === 200) break
        }
        return result
    }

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

        DropArea {
            id: wallpaperDrop
            objectName: "wallpaperDropArea"
            anchors.fill: parent
            z: 30
            enabled: window.visible
            property int pictureCount: 0
            onEntered: drag => {
                pictureCount = drag.hasUrls && (drag.supportedActions & Qt.CopyAction)
                    ? window.droppedPictures(drag.urls).length : 0
                drag.accepted = pictureCount > 0
                if (drag.accepted) drag.action = Qt.CopyAction
            }
            onExited: pictureCount = 0
            onDropped: drop => {
                const paths = drop.hasUrls && (drop.supportedActions & Qt.CopyAction)
                    ? window.droppedPictures(drop.urls) : []
                pictureCount = 0
                if (!paths.length) { drop.accepted = false; return }
                drop.accept(Qt.CopyAction)
                window.navigate("pictures")
                window.search = ""
                window.searchOpen = false
                window.inspectorOpen = false
                Wallpapers.importFiles(JSON.stringify(paths))
            }
            Loader {
                anchors.fill: parent
                active: wallpaperDrop.containsDrag && wallpaperDrop.pictureCount > 0
                sourceComponent: Rectangle {
                    color: Qt.rgba(0, 0, 0, 0.42)
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: window.theme.spacingMedium
                        radius: window.theme.cardRadius
                        color: Qt.rgba(window.theme.accent.r, window.theme.accent.g, window.theme.accent.b, 0.09)
                        border.color: window.theme.accent
                        border.width: 2
                    }
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: window.theme.spacingMedium
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: ""
                            font.family: window.theme.iconFontFamily
                            font.pixelSize: 36
                            color: "white"
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Drop to add wallpapers")
                            font.family: window.theme.fontFamily
                            font.pixelSize: window.theme.fontSizeHeader
                            font.weight: Font.DemiBold
                            color: "white"
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("%n picture(s) · Add to library", "", wallpaperDrop.pictureCount)
                            font.family: window.theme.fontFamily
                            font.pixelSize: window.theme.fontSizeNormal
                            color: "#eeeeee"
                        }
                    }
                }
            }
        }

        Item {
            id: titlebar
            objectName: "wallpapersTitlebar"
            anchors { top: parent.top; left: parent.left; right: parent.right }
            height: 54
            visible: window.visible
            z: 10

            Shared.ShellMaterialTheme { id: titleMaterial }
            // Typhon exposes sigma in output pixels; QML geometry is logical.
            readonly property real blurSigma: titleMaterial.blurSigma / Math.max(1, Screen.devicePixelRatio)
            readonly property int blurPadding: Math.ceil(3 * blurSigma)
            readonly property var home: pagesLoader.item ? pagesLoader.item.homePage : null
            readonly property bool frostActive: !!home && window.visible
                && window.visibility !== Window.Minimized && titleMaterial.backdropBlurEnabled && titleMaterial.blurSigma > 0
                && home.backdropScroll + height <= home.backdropItem.height
                && GraphicsInfo.api !== GraphicsInfo.Software
            readonly property size frostSize: Qt.size(width, home ? Math.max(height, Math.min(height + blurPadding, home.backdropItem.height - home.backdropScroll)) : height)
            Shared.AppBackdropBlur {
                id: titleBackdrop
                sourceItem: titlebar.frostActive ? titlebar.home.backdropItem : null
                sourceRect: Qt.rect(0, titlebar.home ? titlebar.home.backdropScroll : 0,
                                    titlebar.frostSize.width, titlebar.frostSize.height)
                material: titleMaterial
                live: titlebar.frostActive
            }

            // Only the unobstructed regions drag the window. Controls are
            // siblings above this surface, never children of its handler.
            Item {
                anchors.fill: parent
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
            IconButton {
                anchors { left: parent.left; leftMargin: 18; verticalCenter: parent.verticalCenter }
                objectName: "wallpapersSettingsButton"
                theme: window.theme
                iconText: ""
                tip: qsTr("Settings")
                flat: window.view !== "settings"
                controlWidth: 36
                radius: height / 2
                Shared.AppFrostedSurface {
                    anchors.fill: parent
                    z: -1
                    material: titleMaterial
                    backdrop: titleBackdrop.texture
                    backdropSize: titlebar.frostSize
                    sampleOrigin: Qt.point(parent.x, parent.y)
                }
                onClicked: window.toggleSettings()
            }
            Item {
                id: titleNavigation
                objectName: "wallpapersTitleNavigation"
                anchors.centerIn: parent
                height: 38
                width: searchWidth + capsuleGap + navigationWidth
                readonly property real navigationWidth: navRow.implicitWidth + 6
                readonly property real expandedWidth: Math.max(0, Math.min(228,
                    titlebar.width - navigationWidth - 280))
                property real progress: window.searchOpen ? 1 : 0
                Behavior on progress {
                    NumberAnimation {
                        duration: window.theme.animationNormal
                        easing: Shared.Motion.curve("curves.standard")
                    }
                }
                function ramp(start, end) {
                    const t = Math.max(0, Math.min(1, (progress - start) / (end - start)))
                    return t * t * (3 - 2 * t)
                }
                // The gap closes before the field expands. A short overlap
                // gives the SDF union a neck; the final outline relaxes flat.
                readonly property real searchWidth: 36 + expandedWidth * ramp(0.12, 1)
                readonly property real capsuleGap: 8 - 20 * ramp(0, 0.45)
                readonly property real fusion: ramp(0.30, 0.72)
                readonly property real neck: height * 0.55 * ramp(0, 0.35) * (1 - fusion)

                Shared.AppVividContainer {
                    objectName: "wallpapersJoinedSearchSurface"
                    anchors.fill: parent
                    firstRect: Qt.rect(0, 0, titleNavigation.searchWidth, height)
                    secondRect: Qt.rect(titleNavigation.searchWidth + titleNavigation.capsuleGap,
                                        0, titleNavigation.navigationWidth, height)
                    blendRadius: titleNavigation.neck
                    fusion: titleNavigation.fusion
                    material: titleMaterial
                    backdrop: titleBackdrop.texture
                    backdropSize: titlebar.frostSize
                    sampleOrigin: Qt.point(titleNavigation.x, titleNavigation.y)
                }
                IconButton {
                    id: searchToggle
                    objectName: "wallpapersSearchToggle"
                    anchors.verticalCenter: parent.verticalCenter
                    x: 2
                    width: 32
                    height: 32
                    theme: window.theme
                    iconText: window.searchOpen ? "" : ""
                    tip: window.searchOpen ? qsTr("Close search (Esc)") : qsTr("Search wallpapers (Ctrl+K)")
                    radius: height / 2
                    onClicked: window.searchOpen ? window.closeSearch() : window.showSearch()
                }
                Item {
                    x: 36
                    width: Math.max(0, titleNavigation.searchWidth + Math.min(0, titleNavigation.capsuleGap) - x - 4)
                    height: parent.height
                    clip: true
                    visible: window.searchOpen || titleNavigation.progress > 0
                    opacity: Math.min(1, titleNavigation.progress * 2)
                    Shared.AppSearchField {
                        id: searchField
                        objectName: "wallpapersSearch"
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(0, titleNavigation.expandedWidth - 16)
                        height: 34
                        enabled: window.searchOpen
                        embedded: true
                        showSearchIcon: false
                        theme: window.theme
                        controlHeight: 34
                        placeholderText: qsTr("Search wallpapers")
                        text: window.search
                        onTextEdited: value => window.editSearch(value)
                        onCleared: window.search = ""
                        onEscapePressed: window.closeSearch()
                    }
                }
                Row {
                    id: navRow
                    x: titleNavigation.searchWidth + titleNavigation.capsuleGap + 3
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Repeater {
                        model: [
                            {key:"home",label:qsTr("Home")},
                            {key:"library",label:qsTr("Library")},
                            {key:"collections",label:qsTr("Collections")}
                        ]
                        delegate: Shared.AppButton {
                            required property var modelData
                            theme: window.theme
                            text: modelData.label
                            readonly property bool chosen: modelData.key === "library"
                                ? window.libraryPage && !window.groupId
                                : modelData.key === "collections" ? window.view === "collections" || !!window.groupId
                                : window.view === modelData.key
                            flat: !chosen
                            radius: 15
                            controlHeight: 32
                            height: 32
                            onClicked: {
                                if (window.searchOpen) window.closeSearch()
                                if (modelData.key === "library") window.showLibrary()
                                else window.navigate(modelData.key)
                            }
                        }
                    }
                }
            }
            Shared.AppWindowControls {
                id: windowControls
                anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                theme: window.theme
                targetWindow: window
            }
        }

        Loader {
            id: pagesLoader
            anchors.fill: parent
            active: window.visible
            sourceComponent: Item {
                readonly property alias homePage: homeLoader.item
                Item {
                    id: contentPane
                    anchors.fill: parent

                    function openMenu(item, x, y) {
                        const entries = [{ text: "Set as Wallpaper", glyph: "check", action: "apply" }]
                        if (!item.missing)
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
                            nameDialog.ask("New Group", "", name => { window.navigate("group:" + Wallpapers.createGroup(name, item.key)) })
                        else if (action === "earlier")
                            Wallpapers.moveInGroup(window.groupId, item.groupIndex, item.groupIndex - 1)
                        else if (action === "later")
                            Wallpapers.moveInGroup(window.groupId, item.groupIndex, item.groupIndex + 1)
                        else if (action === "ungroup")
                            Wallpapers.removeFromGroup(window.groupId, item.key)
                        else if (action === "delete")
                            Wallpapers.removeStatic(item.id)
                    }

                    Loader {
                        id: homeLoader
                        anchors.fill: parent
                        active: window.view === "home"
                        visible: active
                        sourceComponent: WallpaperHome {
                            theme: window.theme
                            // Refresh publishes the library before the initial state.
                            // Do not choose a provisional hero from the wrong wallpaper.
                            items: Array.isArray(window.engineState.currentKeys) ? window.allItems : []
                            recent: Array.isArray(window.engineState.currentKeys) ? window.recentItems : []
                            currentKeys: window.currentKeys
                            pendingKey: window.pendingKey
                            onBrowse: window.showLibrary()
                            onCustomize: item => window.select(item)
                            onApply: item => window.applyItem(item)
                            onContextRequested: (item,x,y) => contentPane.openMenu(item,x,y)
                        }
                    }

                    Loader {
                        anchors { fill: parent; topMargin: titlebar.height + 14; leftMargin: 24; rightMargin: 24; bottomMargin: 18 }
                        active: window.view === "collections"
                        visible: active
                        sourceComponent: WallpaperCollections {
                            theme: window.theme
                            groups: window.groups
                            onOpenGroup: id => window.navigate("group:" + id)
                            onCreateGroup: nameDialog.ask(qsTr("New Group"), "", name =>
                                window.navigate("group:" + Wallpapers.createGroup(name, "")))
                        }
                    }

                    ColumnLayout {
                        anchors { fill: parent; margins: 24; topMargin: titlebar.height + 14; bottomMargin: 18 }
                        spacing: 12
                        visible: window.libraryPage || window.view === "settings"

                        Shared.AppPageHeader {
                            Layout.bottomMargin: 0
                            visible: window.libraryPage
                            theme: window.theme
                            title: window.currentGroup ? window.currentGroup.name : qsTr("Library")
                            subtitle: window.visibleItems().length + qsTr(" wallpapers")
                            RowLayout {
                                spacing: 8
                                Shared.AppButton {
                                    visible: !!window.groupId
                                    theme: window.theme
                                    text: qsTr("Collections")
                                    iconText: ""
                                    onClicked: window.navigate("collections")
                                }
                                Shared.AppButton {
                                    theme: window.theme
                                    visible: !window.groupId
                                    iconText: ""
                                    text: qsTr("Add Pictures")
                                    onClicked: importDialog.open()
                                }
                                IconButton {
                                    theme: window.theme
                                    iconText: ""
                                    tip: qsTr("Refresh")
                                    enabled: !Wallpapers.busy
                                    onClicked: Wallpapers.refresh()
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: window.libraryPage && !window.groupId
                            spacing: 8
                            Repeater {
                                model: [
                                    {key:"all",label:qsTr("All wallpapers")},
                                    {key:"pictures",label:qsTr("Pictures")},
                                    {key:"animated",label:qsTr("Animated")},
                                    {key:"scene",label:qsTr("Scenes")},
                                    {key:"video",label:qsTr("Videos")},
                                    {key:"web",label:qsTr("Web")}
                                ]
                                delegate: Shared.AppButton {
                                    required property var modelData
                                    theme: window.theme
                                    text: modelData.label
                                    flat: window.view !== modelData.key
                                    controlHeight: 32
                                    onClicked: {
                                        // Filtering doesn't clear an active search.
                                        window.view = modelData.key
                                        window.libraryView = modelData.key
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                            Shared.AppSelect {
                                theme: window.theme
                                Layout.preferredWidth: 150
                                readonly property var orders: ["library","name","reverse"]
                                options: [qsTr("Library order"),qsTr("Name A–Z"),qsTr("Name Z–A")]
                                selectedIndex: orders.indexOf(window.sortOrder)
                                label: options[selectedIndex] || ""
                                onSelected: index => { if(index >= 0 && index < orders.length) window.sortOrder = orders[index] }
                            }
                        }

                        GroupHeader {
                            Layout.fillWidth: true
                            visible: !!window.currentGroup
                            theme: window.theme
                            group: window.currentGroup
                            nextSwitchMs: window.groupState.nextSwitchMs || 0
                            onRename: nameDialog.ask(qsTr("Rename Group"), window.currentGroup.name,
                                name => Wallpapers.renameGroup(window.groupId, name))
                            onRemove: {
                                Wallpapers.deleteGroup(window.groupId)
                                window.navigate("collections")
                            }
                        }

                        EngineBar {
                            Layout.fillWidth: true
                            visible: !window.groupId && ["animated","scene","video","web"].includes(window.view) && window.engineState.engineInstalled
                            theme: window.theme
                            engine: window.engineState
                            settingsShown: false
                            onSettingsRequested: {
                                window.previousView = window.view
                                window.navigate("settings")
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
                            visible: window.libraryPage
                            theme: window.theme
                            items: visible ? window.visibleItems() : []
                            scope: window.view + "\u0000" + window.search.trim().toLowerCase() + "\u0000" + window.sortOrder
                            emptyText: window.groupId ? qsTr("This collection is empty. Add wallpapers from your library.")
                                : window.search !== "" ? qsTr("No matching wallpapers.")
                                : qsTr("No wallpapers in this view.")
                            selectedKey: window.inspectorOpen ? window.selectedKey : ""
                            pendingKey: window.pendingKey
                            currentKeys: window.currentKeys
                            onActivated: item => window.select(item)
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

                Loader {
                    id: inspector
                    anchors { top: parent.top; topMargin: titlebar.height + 12; right: parent.right; rightMargin: 16; bottom: parent.bottom; bottomMargin: 16 }
                    width: 350
                    active: window.inspectorOpen && !!window.inspected && window.view !== "settings"
                    z: 5
                    sourceComponent: PropertiesPanel {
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
}
