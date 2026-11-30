import QtQuick
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.System as System

// Spotlight results: the matching apps, system actions (settings, power,
// user folders: Astrea.Shared SystemActions.js, shared with the Start menu),
// then files from the file index (astrea-indexd) grouped like macOS
// Spotlight: Folders, Documents, Images, Music & Movies, Developer, Other.
// Section headers appear once results come from more than one section.
// Return opens the selection; Ctrl+Return shows a file in the file manager.
ColumnLayout {
    id: root
    Shared.ShellMaterialTheme { id: shellMaterial; typographySurface: "spotlight" }
    readonly property Shared.ThemeTokens themeTokens: shellMaterial.tokens

    property string queryText: ""
    property string fontFamily: themeTokens.typography.role("body").family
    readonly property int resultRowHeight: Math.max(50, themeTokens.typography.role("body").pixelSize * themeTokens.typography.role("body").lineHeight + 16)
    readonly property int resultIconSize: 40
    readonly property int maximumListHeight: 360
    readonly property int count: entries.count
    // Files come from the index; tests turn this off and set fileResults.
    property bool searchFiles: true
    property var fileResults: fileQuery.active ? fileQuery.results : []
    // Tests set this; it follows the query otherwise.
    property var actionResults: queryText.trim().length > 0
        ? Shared.SystemActions.matchActions(queryText, root.tr, 4) : []
    property bool showSections: false
    property point lastPointer: Qt.point(0, 0)
    property bool pointerSeen: false
    property int current: 0

    // An app was chosen: its row in SpotlightController.resultsModel.
    signal launchRequested(int index)

    Layout.fillWidth: true
    visible: queryText.length > 0 && entries.count > 0
    spacing: 0

    // Apps scoring this or worse matched only as a letter subsequence
    // (backend/src/search/ranking.rs); they give way to real file matches.
    readonly property int fuzzyAppScore: 34

    readonly property var sectionOrder: ["applications", "system", "folders", "documents", "images", "media", "developer", "other"]

    function tr(key, fallback) {
        return (typeof AstreaI18n !== "undefined" && AstreaI18n && AstreaI18n.messages
                && AstreaI18n.tr(key, fallback)) || fallback
    }

    function sectionTitle(key) {
        switch (key) {
        case "applications": return tr("spotlight.section.applications", "Applications")
        case "system": return tr("spotlight.section.system", "System")
        case "folders": return tr("spotlight.section.folders", "Folders")
        case "documents": return tr("spotlight.section.documents", "Documents")
        case "images": return tr("spotlight.section.images", "Images")
        case "media": return tr("spotlight.section.media", "Music & Movies")
        case "developer": return tr("spotlight.section.developer", "Developer")
        default: return tr("spotlight.section.other", "Other")
        }
    }

    function sectionFor(kind) {
        switch (kind) {
        case "folder": return "folders"
        case "pdf": case "document": case "text": case "presentation":
        case "spreadsheet": case "ebook": return "documents"
        case "image": return "images"
        case "music": case "movie": return "media"
        case "code": return "developer"
        default: return "other"
        }
    }

    function fileUrl(path) {
        return "file://" + String(path).split("/").map(encodeURIComponent).join("/")
    }

    function thumbnailFor(file) {
        const name = String(file.path).toLowerCase()
        const bitmap = /\.(png|jpe?g|webp|gif|bmp|avif|heic|tiff?)$/.test(name)
        return file.kind === "image" && bitmap && Number(file.size || 0) < 40 * 1024 * 1024
            ? fileUrl(file.path) : ""
    }

    function rebuild() {
        const previous = root.current < entries.count ? entries.get(root.current) : null
        const previousKey = previous ? previous.type + "\n" + previous.name + "\n" + previous.path : ""
        entries.clear()
        const files = root.fileResults || []
        const actions = root.actionResults || []
        const others = files.length > 0 || actions.length > 0
        for (let row = 0; row < appRows.count; ++row) {
            const app = appRows.objectAt(row)
            if (!app || (others && app.score >= root.fuzzyAppScore))
                continue
            entries.append({ type: "app", row: row, section: "applications", name: app.name,
                             icon: app.iconName, wmClass: app.startupWmClass, path: "",
                             folder: "", preview: "" })
        }
        for (const action of actions) {
            entries.append({ type: "action", row: -1, section: "system", name: String(action.text),
                             icon: action.icon, wmClass: "", path: action.key,
                             folder: "", preview: "" })
        }
        for (const section of root.sectionOrder) {
            for (const file of files) {
                if (root.sectionFor(file.kind) !== section)
                    continue
                entries.append({ type: "file", row: -1, section: section, name: String(file.name),
                                 icon: file.icon || file.fallbackIcon || "", wmClass: "",
                                 path: String(file.path), folder: String(file.folder || ""),
                                 preview: root.thumbnailFor(file) })
            }
        }
        // Keep the selection on the same item while results refine.
        let next = 0
        for (let index = 0; previousKey !== "" && index < entries.count; ++index) {
            const entry = entries.get(index)
            if (entry.type + "\n" + entry.name + "\n" + entry.path === previousKey) {
                next = index
                break
            }
        }
        let sections = 0
        for (let index = 0; index < entries.count; ++index) {
            if (index === 0 || entries.get(index).section !== entries.get(index - 1).section)
                ++sections
        }
        root.showSections = sections > 1
        root.select(next)
    }

    function entryAt(index) {
        return index >= 0 && index < entries.count ? entries.get(index) : null
    }

    function select(index) {
        if (entries.count <= 0) {
            root.current = 0
            return
        }
        root.current = Math.max(0, Math.min(index, entries.count - 1))
        const entry = entries.get(root.current)
        if (entry.type === "app")
            SpotlightController.selectedIndex = entry.row
        resultList.positionViewAtIndex(root.current, ListView.Contain)
    }

    function move(delta) {
        if (entries.count > 0)
            root.select((root.current + delta + entries.count) % entries.count)
    }

    function activate(index) {
        if (index < 0 || index >= entries.count)
            return
        const entry = entries.get(index)
        if (entry.type === "app") {
            root.launchRequested(entry.row)
            return
        }
        if (entry.type === "action") {
            // Close first: Lock and power actions take over the screen.
            const key = entry.path
            SpotlightController.close()
            System.SessionActions.run(key)
            return
        }
        System.FileIndex.open(entry.path)
        SpotlightController.close()
    }

    function launchCurrent() {
        root.activate(root.current)
    }

    function revealCurrent() {
        if (root.current >= entries.count)
            return
        const entry = entries.get(root.current)
        if (entry.type !== "file")
            return
        System.FileIndex.reveal(entry.path)
        SpotlightController.close()
    }

    System.FileQuery {
        id: fileQuery
        text: root.queryText
        limit: 12
        active: root.searchFiles && SpotlightController.open && root.queryText.trim().length >= 2
    }

    // Reads the app rows (any model with name/iconName/startupWmClass roles).
    Instantiator {
        id: appRows
        model: SpotlightController.resultsModel
        delegate: QtObject {
            required property string name
            required property string iconName
            required property string startupWmClass
            required property int score
        }
        onObjectAdded: rebuildTimer.restart()
        onObjectRemoved: rebuildTimer.restart()
    }

    onFileResultsChanged: rebuildTimer.restart()
    onActionResultsChanged: rebuildTimer.restart()

    Timer {
        id: rebuildTimer
        interval: 0
        onTriggered: root.rebuild()
    }

    ListModel { id: entries }

    Rectangle {
        Layout.fillWidth: true
        height: 1
        color: shellMaterial.surface
        Layout.topMargin: 12
        Layout.bottomMargin: 8
    }

    ListView {
        id: resultList

        Layout.fillWidth: true
        implicitHeight: Math.min(contentHeight, root.maximumListHeight)
        Layout.preferredHeight: implicitHeight
        model: entries
        currentIndex: root.current
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        section.property: "section"
        section.delegate: Item {
            required property string section
            width: resultList.width
            height: root.showSections ? 26 : 0
            visible: root.showSections

            Text {
                anchors {
                    left: parent.left
                    leftMargin: 12
                    bottom: parent.bottom
                    bottomMargin: 4
                }
                text: root.sectionTitle(parent.section)
                font: themeTokens.typography.font("label", root.fontFamily)
                color: shellMaterial.textSecondary
                renderType: Text.NativeRendering
            }
        }

        delegate: Rectangle {
            id: resultDelegate

            required property int index
            required property string type
            required property int row
            required property string name
            required property string icon
            required property string wmClass
            required property string path
            required property string folder
            required property string preview
            readonly property bool isApp: type === "app"
            readonly property bool selected: root.current === index

            width: resultList.width
            height: root.resultRowHeight
            // Concentric with the panel corner across the 14 px content inset.
            radius: Math.max(6, themeTokens.value("spotlightRadius", 24) - 14)
            color: selected ? themeTokens.value("accent", shellMaterial.iconAccent) : "transparent"

            RowLayout {
                anchors {
                    fill: parent
                    leftMargin: 12
                    rightMargin: 12
                }
                spacing: themeTokens.value("spacingLarge", 15)

                Item {
                    Layout.preferredWidth: root.resultIconSize
                    Layout.preferredHeight: root.resultIconSize

                    AstreaAppIcon {
                        anchors.fill: parent
                        visible: !thumbnail.visible
                        astreaIconName: resultDelegate.icon
                        appName: resultDelegate.name
                        className: resultDelegate.wmClass
                        title: resultDelegate.name
                        iconRadius: 7
                        maximumPresentationLogicalSize: root.resultIconSize
                    }

                    Image {
                        id: thumbnail
                        anchors.fill: parent
                        visible: resultDelegate.preview !== "" && status === Image.Ready
                        source: resultDelegate.preview
                        sourceSize: Qt.size(root.resultIconSize * 2, root.resultIconSize * 2)
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        cache: false
                    }
                }

                Text {
                    text: resultDelegate.name
                    font: themeTokens.typography.font("body", root.fontFamily)
                    lineHeight: themeTokens.typography.role("body").lineHeight
                    lineHeightMode: Text.ProportionalHeight
                    renderType: Text.NativeRendering
                    color: shellMaterial.textMain
                    Layout.fillWidth: resultDelegate.folder === ""
                    Layout.maximumWidth: resultDelegate.folder === "" ? -1 : resultDelegate.width * 0.55
                    elide: Text.ElideMiddle
                }

                Text {
                    visible: resultDelegate.folder !== ""
                    text: resultDelegate.folder
                    font: themeTokens.typography.font("label", root.fontFamily)
                    renderType: Text.NativeRendering
                    color: resultDelegate.selected ? shellMaterial.textMain : shellMaterial.textSecondary
                    opacity: resultDelegate.selected ? 0.75 : 1
                    horizontalAlignment: Text.AlignRight
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                }
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                // Only a moving pointer selects. Rows reflowing under a still
                // pointer send hover events too, at the same scene position.
                onPositionChanged: function(mouse) {
                    const point = mapToItem(null, mouse.x, mouse.y)
                    const moved = root.pointerSeen
                        && (point.x !== root.lastPointer.x || point.y !== root.lastPointer.y)
                    root.lastPointer = point
                    root.pointerSeen = true
                    if (moved && root.current !== resultDelegate.index)
                        root.select(resultDelegate.index)
                }
                onClicked: root.activate(resultDelegate.index)
            }

            // Apps drag to the Dock. The drag stays on this surface, which
            // covers the output: leaving it would take focus away and close
            // Spotlight.
            DragHandler {
                id: appDragHandler
                objectName: "spotlightAppDragHandler"
                enabled: resultDelegate.isApp
                target: null
                dragThreshold: 8
                grabPermissions: PointerHandler.CanTakeOverFromAnything
                onGrabChanged: function(transition) {
                    if (transition === PointerDevice.GrabExclusive) {
                        SpotlightController.beginAppDrag(resultDelegate.row)
                    } else if (transition === PointerDevice.UngrabExclusive) {
                        SpotlightController.finishAppDrag()
                    } else if (transition === PointerDevice.CancelGrabExclusive) {
                        SpotlightController.cancelAppDrag()
                    }
                }
                onCentroidChanged: {
                    if (active)
                        SpotlightController.moveAppDrag(centroid.scenePosition.x,
                                                        centroid.scenePosition.y)
                }
            }

            AstreaAppIcon {
                objectName: "spotlightAppDragGhost"
                parent: resultDelegate.Window.contentItem
                visible: appDragHandler.active
                z: 1000
                width: 56
                height: 56
                x: appDragHandler.centroid.scenePosition.x - width / 2
                y: appDragHandler.centroid.scenePosition.y - height / 2
                astreaIconName: resultDelegate.icon
                appName: resultDelegate.name
                className: resultDelegate.wmClass
                title: resultDelegate.name
                iconRadius: 12
                maximumPresentationLogicalSize: 56
            }
        }
    }
}
