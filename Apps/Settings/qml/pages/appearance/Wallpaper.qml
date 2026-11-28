import QtQuick
import Astrea.Shared as MotionShared
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Effects
import "../../components" as Components
import "../../components/controls" as Controls
import "../../components/form" as Form
import "../../components/feedback" as Feedback
import "../../components/menu" as WallpaperMenu

Item {
    id: root
    objectName: "wallpaperPage"

    readonly property var controller: SettingsController.wallpaper
    readonly property var animatedEngine: controller && typeof controller.animatedEngine !== "undefined" ? controller.animatedEngine : null
    readonly property var transitions: [
        I18n.tr("apps.settings.pages.paper.wallpaper.option.simple", "Simple"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.fade", "Fade"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.left", "Left"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.right", "Right"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.top", "Top"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.bottom", "Bottom"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.wipe", "Wipe"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.wave", "Wave"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.grow", "Grow"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.center", "Center"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.outer", "Outer"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.any", "Any"),
        I18n.tr("apps.settings.pages.paper.wallpaper.option.random", "Random")
    ]
    property string pendingWallpaperPath: ""
    property bool pendingAddsToLibrary: false
    property string pendingRemovalId: ""
    property string pendingRemovalName: ""
    property string contextWallpaperId: ""
    property string contextWallpaperName: ""
    property bool contextWallpaperRemovable: false
    property bool contextWallpaperIsCurrent: false

    function openWallpaperPicker(addOnly) {
        if (root.controller.busy)
            return
        root.pendingAddsToLibrary = addOnly
        root.pendingWallpaperPath = ""
        wallpaperFileDialog.open()
    }

    function clearPendingWallpaperState() {
        root.pendingWallpaperPath = ""
        root.pendingAddsToLibrary = false
        wallpaperNameInput.clear()
    }

    function isManagedUserWallpaper(wallpaper) {
        return wallpaper && wallpaper.managedUser === true
    }

    function openWallpaperContextMenu(wallpaper, x, y) {
        if (root.controller.busy || !root.isManagedUserWallpaper(wallpaper))
            return

        root.contextWallpaperId = wallpaper.logicalId || ""
        root.contextWallpaperName = wallpaper.displayName
            || I18n.tr("apps.settings.pages.paper.wallpaper.text.my_wallpaper", "My Wallpaper")
        root.contextWallpaperRemovable = wallpaper.removable === true
        root.contextWallpaperIsCurrent = wallpaper.isCurrent === true
        if (root.contextWallpaperId !== "")
            wallpaperContextMenu.openAt(x, y)
    }

    function beginWallpaperRemovalFromContext() {
        if (root.controller.busy || root.contextWallpaperId === ""
                || !root.contextWallpaperRemovable || root.contextWallpaperIsCurrent) {
            return
        }
        root.pendingRemovalId = root.contextWallpaperId
        root.pendingRemovalName = root.contextWallpaperName
        wallpaperContextMenu.closeMenu()
        wallpaperRemoveDialog.open()
    }

    function clearPendingRemovalState() {
        root.pendingRemovalId = ""
        root.pendingRemovalName = ""
    }

    function clearWallpaperContextState() {
        root.contextWallpaperId = ""
        root.contextWallpaperName = ""
        root.contextWallpaperRemovable = false
        root.contextWallpaperIsCurrent = false
    }

    function contextWallpaperStillExists() {
        for (const wallpaper of root.controller.wallpapers) {
            if (wallpaper.logicalId === root.contextWallpaperId)
                return true
        }
        return false
    }

    Component.onCompleted: root.controller.refreshLibrary()
    Component.onDestruction: {
        if (root.animatedEngine && typeof root.animatedEngine.releaseLibrary === "function")
            root.animatedEngine.releaseLibrary()
    }

    Form.ScrollPage {
        id: scrollPage
        objectName: "wallpaperScrollPage"
        anchors.fill: parent
        contentMargins: 32
        maxWidth: 900

        Form.PageHeader {
            title: I18n.tr("settings.nav.wallpaper", "Wallpaper")
            subtitle: I18n.tr("apps.settings.pages.paper.wallpaper.subtitle", "Pick the picture behind your windows.")
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.paper.wallpaper.text.current", "CURRENT")
            Layout.bottomMargin: 12
        }

        Rectangle {
            id: currentWallpaperCard
            objectName: "currentWallpaperCard"
            Layout.fillWidth: true
            Layout.bottomMargin: 12
            implicitHeight: currentWallpaperRow.implicitHeight + 32
            radius: Components.Theme.cardRadius
            color: Components.Theme.cardBg
            border.width: 1
            border.color: Components.Theme.cardBorder

            RowLayout {
                id: currentWallpaperRow
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                    margins: 16
                }
                spacing: 16

                Item {
                    id: wallpaperPreview
                    objectName: "wallpaperPreview"
                    Layout.preferredWidth: 180
                    Layout.preferredHeight: 112
                    width: 180
                    height: 112

                    Rectangle {
                        anchors.fill: parent
                        radius: 14
                        color: Components.Theme.cardBg
                        border.width: 1
                        border.color: Components.Theme.cardBorder
                    }

                    Item {
                        id: previewMask
                        anchors.fill: parent
                        visible: false
                        layer.enabled: true

                        Rectangle {
                            anchors.fill: parent
                            radius: 14
                        }
                    }

                    Image {
                        id: previewImage
                        objectName: "wallpaperPreviewImage"
                        anchors.fill: parent
                        source: root.controller.effectivePreviewUrl
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        smooth: true
                        mipmap: true
                        cache: false
                        retainWhileLoading: true
                        sourceSize.width: width
                        sourceSize.height: height
                        layer.enabled: true
                        layer.smooth: true
                        layer.mipmap: true
                        layer.effect: MultiEffect {
                            maskEnabled: true
                            maskSource: previewMask
                            maskThresholdMin: 0.4
                            maskSpreadAtMin: 0.6
                        }

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 4
                            visible: previewImage.status === Image.Error

                            Text {
                                Layout.alignment: Qt.AlignCenter
                                text: "\uf03e"
                                font.family: "JetBrainsMono Nerd Font"
                                font.pixelSize: 22
                                color: Components.Theme.textSecondary
                            }
                            Text {
                                Layout.alignment: Qt.AlignCenter
                                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.preview_fail", "Preview Fail")
                                font.family: Components.Theme.fontFamily
                                font.pixelSize: Components.Theme.typography.role("caption").pixelSize
                                font.weight: Font.Medium
                                color: Components.Theme.textSecondary
                            }
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: 14
                        color: Qt.rgba(0, 0, 0, previewMouse.containsMouse ? 0.45 : 0)
                        Behavior on color { ColorAnimation { duration: MotionShared.Motion.duration("settings.wallpaper.ms150Linear"); easing: MotionShared.Motion.curve("settings.wallpaper.ms150Linear") } }

                        Column {
                            anchors.centerIn: parent
                            spacing: 4
                            visible: previewMouse.containsMouse

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "\uf574"
                                font.family: "JetBrainsMono Nerd Font"
                                font.pixelSize: 22
                                color: "#ffffff"
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.change", "Change")
                                font.family: Components.Theme.fontFamily
                                font.pixelSize: Components.Theme.typography.role("caption").pixelSize
                                font.weight: Font.Medium
                                color: "#ffffff"
                            }
                        }
                    }

                    MouseArea {
                        id: previewMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !root.controller.busy
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: root.openWallpaperPicker(false)
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    Text {
                        Layout.fillWidth: true
                        text: root.controller.currentDisplayName !== ""
                              ? root.controller.currentDisplayName
                              : I18n.tr("apps.settings.pages.paper.wallpaper.text.my_wallpaper", "My Wallpaper")
                        font.family: Components.Theme.typography.role("label").family
                        font.pixelSize: Components.Theme.typography.role("label").pixelSize
                        lineHeight: Components.Theme.typography.role("label").lineHeight
                        lineHeightMode: Text.ProportionalHeight
                        font.letterSpacing: Components.Theme.typography.role("label").letterSpacing
                        font.weight: Components.Theme.typography.role("label").weight
                        color: Components.Theme.textPrimary
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            text: I18n.tr("apps.settings.pages.paper.wallpaper.text.show_on_all_workspaces", "Show on all workspaces")
                            font.family: Components.Theme.typography.role("body").family
                            font.pixelSize: Components.Theme.typography.role("body").pixelSize
                            lineHeight: Components.Theme.typography.role("body").lineHeight
                            lineHeightMode: Text.ProportionalHeight
                            font.letterSpacing: Components.Theme.typography.role("body").letterSpacing
                            color: Components.Theme.textPrimary
                        }
                        Controls.ToggleSwitch {
                            id: allWorkspacesToggle
                            objectName: "allWorkspacesToggle"
                            checked: true
                            enabled: false
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            text: I18n.tr("apps.settings.pages.paper.wallpaper.text.use_blurred_wallpaper", "Use blurred wallpaper")
                            font.family: Components.Theme.typography.role("body").family
                            font.pixelSize: Components.Theme.typography.role("body").pixelSize
                            lineHeight: Components.Theme.typography.role("body").lineHeight
                            lineHeightMode: Text.ProportionalHeight
                            font.letterSpacing: Components.Theme.typography.role("body").letterSpacing
                            color: Components.Theme.textPrimary
                        }
                        Controls.ToggleSwitch {
                            id: blurredWallpaperToggle
                            objectName: "blurredWallpaperToggle"
                            checked: false
                            enabled: false
                        }
                    }

                }
            }
        }

        Form.FormCard {
            id: transitionCard
            objectName: "transitionCard"
            Layout.bottomMargin: 24

            Form.SettingRow {
                id: transitionRow
                label: I18n.tr("apps.settings.pages.paper.wallpaper.label.transition", "Transition")
                sublabel: I18n.tr("apps.settings.pages.paper.wallpaper.sublabel.awww_wallpaper_animation", "How the desktop changes to a new wallpaper")
                isLast: true

                Controls.SelectButton {
                    objectName: "transitionSelector"
                    width: 180
                    label: root.transitions[0]
                    options: root.transitions
                    selectedIndex: 0
                    enabled: false
                }
            }
        }

        // Optional plugin controls are lazy: static Paper works even when
        // Waywallen is not installed or the compositor has no native consumer.
        Loader {
            Layout.fillWidth: true
            Layout.bottomMargin: 24
            active: root.animatedEngine !== null
            visible: active
            sourceComponent: ColumnLayout {
                id: animatedControls
                spacing: 12
                property var engine: root.animatedEngine
                property int selectedDisplay: 0
                property int selectedWallpaper: -1

                Form.SectionHeader {
                    text: I18n.tr("apps.settings.pages.paper.wallpaper.animated.header", "ANIMATED WALLPAPERS")
                }

                Form.FormCard {
                    Form.SettingRow {
                        visible: animatedControls.engine.managedProvider
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.provider", "Wallpaper provider")
                        sublabel: I18n.tr("apps.settings.pages.paper.wallpaper.animated.provider_hint", "Start enables the engine for future sessions. After starting, refresh the library.")
                        Controls.SelectButton {
                            width: 120
                            isButton: true
                            showButtonIcon: false
                            label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.enable_provider", "Start engine")
                            enabled: !animatedControls.engine.busy
                            onSelected: animatedControls.engine.startProvider()
                        }
                    }
                    Form.SettingRow {
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.library", "Wallpaper Engine library")
                        sublabel: animatedControls.engine.busy
                            ? I18n.tr("apps.settings.pages.paper.wallpaper.animated.loading", "Connecting to wallpaper engine...")
                            : (animatedControls.engine.error !== "" ? animatedControls.engine.error
                                : (animatedControls.engine.available
                                    ? I18n.tr("apps.settings.pages.paper.wallpaper.animated.ready", "Native Typhon integration")
                                    : I18n.tr("apps.settings.pages.paper.wallpaper.animated.optional", "Optional engine. Start the daemon to browse your installed wallpapers.")))
                        sublabelTextFormat: Text.PlainText

                        Controls.SelectButton {
                            width: 120
                            isButton: true
                            showButtonIcon: false
                            label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.refresh", "Refresh")
                            enabled: !animatedControls.engine.busy
                            onSelected: animatedControls.engine.refresh(animatedSearch.text)
                        }
                    }

                    Form.SettingRow {
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.search", "Search")
                        Controls.FormTextField {
                            id: animatedSearch
                            width: 230
                            placeholderText: I18n.tr("apps.settings.pages.paper.wallpaper.animated.search_placeholder", "Name or keyword")
                            enabled: !animatedControls.engine.busy
                            onAccepted: animatedControls.engine.refresh(text)
                        }
                    }

                    Form.SettingRow {
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.output", "Display")
                        Controls.SelectButton {
                            width: 200
                            options: animatedControls.engine.displays.map(display => display.alias || display.name)
                            selectedIndex: animatedControls.selectedDisplay
                            label: options[selectedIndex] || I18n.tr("apps.settings.pages.paper.wallpaper.animated.none", "None")
                            enabled: !animatedControls.engine.busy && options.length > 0
                            onSelected: index => { animatedControls.selectedDisplay = index }
                        }
                    }

                    Form.SettingRow {
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.select", "Wallpaper")
                        sublabel: animatedControls.engine.appliedName !== "" ? animatedControls.engine.appliedName : ""
                        sublabelTextFormat: Text.PlainText
                        Controls.SelectButton {
                            width: 240
                            options: animatedControls.engine.wallpapers.map(wallpaper => wallpaper.name)
                            selectedIndex: animatedControls.selectedWallpaper
                            label: options[selectedIndex] || I18n.tr("apps.settings.pages.paper.wallpaper.animated.choose", "Choose wallpaper")
                            enabled: !animatedControls.engine.busy && options.length > 0
                            onSelected: index => { animatedControls.selectedWallpaper = index }
                        }
                    }

                    Form.SettingRow {
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.apply", "Apply selected wallpaper")
                        Controls.SelectButton {
                            width: 120
                            isButton: true
                            showButtonIcon: false
                            label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.apply_button", "Apply")
                            enabled: !animatedControls.engine.busy && animatedControls.selectedWallpaper >= 0
                                && animatedControls.selectedWallpaper < animatedControls.engine.wallpapers.length
                                && animatedControls.selectedDisplay >= 0 && animatedControls.selectedDisplay < animatedControls.engine.displays.length
                            onSelected: animatedControls.engine.apply(animatedControls.engine.wallpapers[animatedControls.selectedWallpaper].id,
                                                     animatedControls.engine.displays[animatedControls.selectedDisplay].id)
                        }
                    }

                    Form.SettingRow {
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.static", "Return to static wallpapers")
                        sublabel: animatedControls.engine.managedProvider
                            ? I18n.tr("apps.settings.pages.paper.wallpaper.animated.disable_provider_hint", "Stops the engine and disables future session activation. Paper remains the static fallback.")
                            : I18n.tr("apps.settings.pages.paper.wallpaper.animated.global", "Stops animated playback on all displays. Paper remains the static fallback.")
                        Controls.SelectButton {
                            width: 120
                            isButton: true
                            showButtonIcon: false
                            label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.stop", "Stop all")
                            enabled: (animatedControls.engine.managedProvider || animatedControls.engine.available) && !animatedControls.engine.busy
                            onSelected: {
                                if (animatedControls.engine.managedProvider)
                                    animatedControls.engine.stopProvider()
                                else
                                    animatedControls.engine.stopAll()
                            }
                        }
                    }

                    Form.SettingRow {
                        label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.resume", "Resume animated playback")
                        isLast: true
                        Controls.SelectButton {
                            width: 120
                            isButton: true
                            showButtonIcon: false
                            label: I18n.tr("apps.settings.pages.paper.wallpaper.animated.start", "Start all")
                            enabled: animatedControls.engine.available && !animatedControls.engine.busy
                            onSelected: animatedControls.engine.resumeAll()
                        }
                    }
                }

                Connections {
                    target: animatedControls.engine
                    function onChanged() {
                        if (animatedControls.engine.busy && animatedControls.engine.wallpapers.length === 0) {
                            animatedControls.selectedDisplay = 0
                            animatedControls.selectedWallpaper = -1
                        }
                    }
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.paper.wallpaper.text.wallpaper_library", "WALLPAPER LIBRARY")
            Layout.bottomMargin: 12
        }

        Rectangle {
            id: wallpaperLibraryCard
            objectName: "wallpaperLibraryCard"
            Layout.fillWidth: true
            implicitHeight: libraryColumn.implicitHeight
            radius: Components.Theme.cardRadius
            color: Components.Theme.cardBg
            border.width: 1
            border.color: Components.Theme.cardBorder

            ColumnLayout {
                id: libraryColumn
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                WallpaperSection {
                    objectName: "dynamicWallpapersSection"
                    title: I18n.tr("apps.settings.pages.paper.wallpaper.label.dynamic_wallpapers", "Dynamic Wallpapers")
                    wallpapers: root.controller.dynamicWallpapers
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Components.Theme.cardBorder
                }

                WallpaperSection {
                    objectName: "userWallpapersSection"
                    title: I18n.tr("apps.settings.pages.paper.wallpaper.text.user_wallpapers", "User Wallpapers")
                    wallpapers: root.controller.userWallpapers
                    showAddButton: true
                    onAddRequested: root.openWallpaperPicker(true)
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Components.Theme.cardBorder
                }

                WallpaperSection {
                    objectName: "landscapesSection"
                    title: I18n.tr("apps.settings.pages.paper.wallpaper.label.landscapes", "Landscapes")
                    wallpapers: root.controller.landscapeWallpapers
                }
            }
        }

    }

    Rectangle {
        id: wallpaperFeedback
        objectName: "wallpaperFeedback"
        visible: root.controller.errorMessage !== ""
        z: 20
        anchors {
            top: parent.top
            right: parent.right
            margins: 12
        }
        width: Math.min(Math.max(parent.width - 24, 0), 360)
        height: feedbackText.implicitHeight + 16
        implicitHeight: feedbackText.implicitHeight + 16
        radius: 8
        color: Qt.rgba(0.85, 0.20, 0.20, 0.14)
        border.width: 1
        border.color: Qt.rgba(1, 0.35, 0.35, 0.32)

        Text {
            id: feedbackText
            anchors {
                left: parent.left
                right: parent.right
                verticalCenter: parent.verticalCenter
                margins: 8
            }
            text: root.controller.errorMessage
            font.family: Components.Theme.fontFamily
            font.pixelSize: Components.Theme.typography.role("caption").pixelSize
            color: Components.Theme.textPrimary
            wrapMode: Text.WordWrap
        }
    }

    WallpaperMenu.ContextMenu {
        id: wallpaperContextMenu
        objectName: "wallpaperContextMenu"

        WallpaperMenu.ContextMenuAction {
            objectName: "wallpaperContextRemoveAction"
            label: I18n.tr("apps.settings.pages.paper.wallpaper.action.remove", "Remove")
            destructive: true
            actionEnabled: !root.controller.busy
                           && root.contextWallpaperRemovable
                           && !root.contextWallpaperIsCurrent
            onTriggered: root.beginWallpaperRemovalFromContext()
        }

        onMenuOpenChanged: {
            if (!menuOpen)
                root.clearWallpaperContextState()
        }
    }

    Connections {
        target: root.controller
        function onSnapshotChanged() {
            if (root.contextWallpaperId !== "" && !root.contextWallpaperStillExists())
                wallpaperContextMenu.closeMenu()
        }
    }

    FileDialog {
        id: wallpaperFileDialog
        objectName: "wallpaperFileDialog"
        title: I18n.tr("apps.settings.pages.paper.wallpaper.text.choose_wallpaper", "Choose a wallpaper")
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"]

        onAccepted: {
            const selectedPath = selectedFile.toString()
            if (selectedPath === "") {
                root.clearPendingWallpaperState()
                return
            }
            root.pendingWallpaperPath = selectedPath
            wallpaperNameDialog.open()
        }
        onRejected: root.clearPendingWallpaperState()
    }

    Dialog {
        id: wallpaperNameDialog
        objectName: "wallpaperNameDialog"
        modal: true
        width: 320
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        anchors.centerIn: Overlay.overlay
        Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.6) }

        background: Rectangle {
            radius: 14
            color: Components.Theme.cardBg
            border.width: 1
            border.color: Components.Theme.cardBorder
        }

        contentItem: ColumnLayout {
            spacing: 16

            Text {
                Layout.fillWidth: true
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.name_this_wallpaper", "Name this wallpaper")
                font.family: Components.Theme.fontFamily
                font.pixelSize: Components.Theme.typography.role("title").pixelSize
                font.weight: Font.Medium
                color: Components.Theme.textPrimary
            }

            TextField {
                id: wallpaperNameInput
                objectName: "wallpaperNameInput"
                Layout.fillWidth: true
                height: 36
                maximumLength: 128
                placeholderText: root.pendingAddsToLibrary
                                 ? I18n.tr("apps.settings.pages.paper.wallpaper.text.placeholder_add_user", "e.g. Mountain Sunset")
                                 : I18n.tr("apps.settings.pages.paper.wallpaper.text.placeholder_change", "e.g. Tokyo Night")
                leftPadding: 12
                rightPadding: 12
                selectByMouse: true
                Keys.onReturnPressed: if (wallpaperNameConfirmButton.enabled) wallpaperNameDialog.accept()
                Keys.onEnterPressed: if (wallpaperNameConfirmButton.enabled) wallpaperNameDialog.accept()
                Keys.onEscapePressed: wallpaperNameDialog.reject()
                background: Rectangle {
                    radius: 8
                    color: Components.Theme.popupBg
                    border.width: 1
                    border.color: wallpaperNameInput.activeFocus
                                   ? Components.Theme.accent
                                   : Components.Theme.cardBorder
                }
            }
        }

        footer: RowLayout {
            spacing: 8

            Button {
                objectName: "wallpaperNameCancelButton"
                Layout.fillWidth: true
                implicitHeight: 34
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.cancel", "Cancel")
                onClicked: wallpaperNameDialog.reject()
                background: Rectangle {
                    radius: 8
                    color: Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Components.Theme.cardBorder
                }
            }

            Button {
                id: wallpaperNameConfirmButton
                objectName: "wallpaperNameConfirmButton"
                Layout.fillWidth: true
                implicitHeight: 34
                enabled: !root.controller.busy
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.confirm", "Confirm")
                onClicked: wallpaperNameDialog.accept()
                background: Rectangle {
                    radius: 8
                    color: wallpaperNameConfirmButton.enabled
                           ? Components.Theme.accent
                           : Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Components.Theme.accent
                }
            }
        }

        onOpened: wallpaperNameInput.forceActiveFocus()
        onAccepted: {
            const selectedPath = root.pendingWallpaperPath
            const displayName = wallpaperNameInput.text.trim()
            const addOnly = root.pendingAddsToLibrary
            root.clearPendingWallpaperState()
            if (addOnly)
                root.controller.addUserWallpaper(selectedPath, displayName)
            else
                root.controller.importAndSelectWallpaper(selectedPath, displayName, root.controller.selectionFit)
        }
        onRejected: root.clearPendingWallpaperState()
        onClosed: root.clearPendingWallpaperState()
    }

    Dialog {
        id: wallpaperRemoveDialog
        objectName: "wallpaperRemoveDialog"
        modal: true
        width: 340
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        anchors.centerIn: Overlay.overlay
        Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.6) }

        background: Rectangle {
            radius: 14
            color: Components.Theme.cardBg
            border.width: 1
            border.color: Components.Theme.cardBorder
        }

        contentItem: ColumnLayout {
            spacing: 10

            Text {
                Layout.fillWidth: true
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.remove_named_wallpaper",
                              "Remove “%1”?").replace("%1", root.pendingRemovalName)
                font.family: Components.Theme.fontFamily
                font.pixelSize: Components.Theme.typography.role("title").pixelSize
                font.weight: Font.Medium
                color: Components.Theme.textPrimary
                wrapMode: Text.WordWrap
            }

            Text {
                Layout.fillWidth: true
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.remove_help",
                              "This removes it from the Astrea managed wallpaper library.")
                font.family: Components.Theme.fontFamily
                font.pixelSize: Components.Theme.typography.role("body").pixelSize
                color: Components.Theme.textSecondary
                wrapMode: Text.WordWrap
            }

            Text {
                Layout.fillWidth: true
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.original_not_affected",
                              "Your original image is not affected.")
                font.family: Components.Theme.fontFamily
                font.pixelSize: Components.Theme.typography.role("body").pixelSize
                color: Components.Theme.textSecondary
                wrapMode: Text.WordWrap
            }
        }

        footer: RowLayout {
            spacing: 8

            Button {
                objectName: "wallpaperRemoveCancelButton"
                Layout.fillWidth: true
                implicitHeight: 34
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.cancel", "Cancel")
                onClicked: wallpaperRemoveDialog.reject()
                background: Rectangle {
                    radius: 8
                    color: Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Components.Theme.cardBorder
                }
            }

            Button {
                objectName: "wallpaperRemoveConfirmButton"
                Layout.fillWidth: true
                implicitHeight: 34
                enabled: !root.controller.busy && root.pendingRemovalId !== ""
                text: I18n.tr("apps.settings.pages.paper.wallpaper.action.remove", "Remove")
                onClicked: wallpaperRemoveDialog.accept()
                background: Rectangle {
                    radius: 8
                    color: parent.enabled ? Components.Theme.accent : Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Components.Theme.accent
                }
            }
        }

        onAccepted: {
            const id = root.pendingRemovalId
            root.clearPendingRemovalState()
            if (id !== "")
                root.controller.removeUserWallpaper(id)
        }
        onRejected: root.clearPendingRemovalState()
        onClosed: root.clearPendingRemovalState()
    }

    component WallpaperSection: ColumnLayout {
        id: section
        property string title: ""
        property var wallpapers: []
        property bool showAddButton: false
        property bool open: true
        signal addRequested()
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 12
            Layout.bottomMargin: 12
            spacing: 8

            Text {
                Layout.fillWidth: true
                text: section.title
                font.family: Components.Theme.fontFamily
                font.pixelSize: Components.Theme.typography.role("label").pixelSize
                font.weight: Font.Medium
                color: Components.Theme.textPrimary
            }

            Rectangle {
                objectName: section.showAddButton ? "userWallpapersAddButton" : ""
                visible: section.showAddButton
                enabled: !root.controller.busy
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                radius: 8
                color: addButtonMouse.containsMouse
                       ? Qt.rgba(Components.Theme.accent.r, Components.Theme.accent.g, Components.Theme.accent.b, 0.15)
                       : Qt.rgba(1, 1, 1, 0.06)
                border.width: 1
                border.color: addButtonMouse.containsMouse ? Components.Theme.accent : Components.Theme.cardBorder
                Behavior on color { ColorAnimation { duration: MotionShared.Motion.duration("settings.wallpaper.ms120Linear"); easing: MotionShared.Motion.curve("settings.wallpaper.ms120Linear") } }

                Text {
                    anchors.centerIn: parent
                    text: "+"
                    font.family: Components.Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.Light
                    color: addButtonMouse.containsMouse ? Components.Theme.accent : Components.Theme.textSecondary
                }

                MouseArea {
                    id: addButtonMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: parent.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: section.addRequested()
                }
            }

            Item {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 26

                Text {
                    anchors.centerIn: parent
                    text: section.open ? "▾" : "▸"
                    font.family: Components.Theme.fontFamily
                    font.pixelSize: 11
                    color: Components.Theme.textSecondary
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: section.open = !section.open
                }
            }
        }

        Item {
            visible: section.open
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 14
            implicitHeight: section.wallpapers.length > 0 ? wallpaperGrid.implicitHeight : emptyLabel.implicitHeight

            Feedback.EmptyState {
                id: emptyLabel
                anchors.left: parent.left
                anchors.right: parent.right
                text: I18n.tr("apps.settings.pages.paper.wallpaper.text.no_wallpapers_found", "No wallpapers found")
                visible: section.wallpapers.length === 0
            }

            Grid {
                id: wallpaperGrid
                width: parent.width
                columns: 3
                spacing: 8
                visible: section.wallpapers.length > 0

                Repeater {
                    model: section.wallpapers

                    delegate: Item {
                        required property var modelData
                        objectName: "wallpaperTile-" + modelData.logicalId
                        property bool isCurrent: modelData.isCurrent === true
                        width: (wallpaperGrid.width - 16) / 3
                        height: width * 0.6 + 28

                        ColumnLayout {
                            z: 0
                            anchors.fill: parent
                            spacing: 6

                            Rectangle {
                                id: tileImage
                                objectName: "wallpaperTileFrame-" + modelData.logicalId
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 14
                                color: Qt.rgba(0.05, 0.11, 0.16, 1)
                                border.width: isCurrent ? 2 : 1
                                border.color: isCurrent
                                               ? Components.Theme.accent
                                               : tileHover.hovered
                                               ? Components.Theme.accent
                                               : Components.Theme.cardBorder
                                Behavior on border.color { ColorAnimation { duration: MotionShared.Motion.duration("settings.wallpaper.ms120Linear"); easing: MotionShared.Motion.curve("settings.wallpaper.ms120Linear") } }

                                Item {
                                    id: tileMask
                                    anchors.fill: parent
                                    visible: false
                                    layer.enabled: true

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 14
                                    }
                                }

                                Image {
                                    objectName: "wallpaperTileImage-" + modelData.logicalId
                                    anchors.fill: parent
                                    source: modelData.previewUrl
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    smooth: true
                                    mipmap: true
                                    cache: true
                                    sourceSize.width: Math.max(1, Math.round(width))
                                    sourceSize.height: Math.max(1, Math.round(height))
                                    layer.enabled: true
                                    layer.effect: MultiEffect {
                                        maskEnabled: true
                                        maskSource: tileMask
                                    }
                                }

                                Feedback.SelectionBadge { selected: isCurrent }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData.displayName || I18n.tr("apps.settings.pages.paper.wallpaper.text.my_wallpaper", "My Wallpaper")
                                font.family: Components.Theme.fontFamily
                                font.pixelSize: Components.Theme.typography.role("caption").pixelSize
                                font.weight: Font.Medium
                                color: Components.Theme.textPrimary
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }

                        HoverHandler {
                            id: tileHover
                            acceptedDevices: PointerDevice.Mouse
                            enabled: !root.controller.busy && (modelData.kind || "image") === "image"
                        }

                        MouseArea {
                            id: tileMouse
                            anchors.fill: parent
                            z: 1
                            enabled: !root.controller.busy && (modelData.kind || "image") === "image"
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.LeftButton) {
                                    root.controller.selectWallpaper(
                                        modelData.logicalId,
                                        root.controller.selectionFit)
                                    return
                                }

                                if (mouse.button === Qt.RightButton) {
                                    const menuPoint = tileMouse.mapToItem(root, mouse.x, mouse.y)
                                    root.openWallpaperContextMenu(
                                        modelData, menuPoint.x, menuPoint.y)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
