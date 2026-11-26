import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Astrea.Shared as Shared
import Astrea.System
import "../../components" as Components
import "../../components/controls" as Controls
import "../../components/form" as Form

Item {
    id: root
    objectName: "dockPage"

    readonly property var controller: SettingsController.dock
    readonly property var hoverIndicatorValues: ["plate", "none"]
    readonly property var hoverIndicatorOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.hover_plate", "Plate"),
        I18n.tr("apps.settings.pages.appearance.dock.option.none", "None")
    ]
    readonly property var pressEffectValues: ["darken", "shrink", "frosted", "none"]
    readonly property var pressEffectOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.press_darken", "Darken"),
        I18n.tr("apps.settings.pages.appearance.dock.option.press_shrink", "Shrink"),
        I18n.tr("apps.settings.pages.appearance.dock.option.press_frosted", "Frosted glass"),
        I18n.tr("apps.settings.pages.appearance.dock.option.none", "None")
    ]
    readonly property var popupStyleValues: ["floating", "attached"]
    readonly property var popupStyleOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.floating", "Floating"),
        I18n.tr("apps.settings.pages.appearance.dock.option.attached", "Attached to bar")
    ]

    TopbarPreferences { id: topbarPreferences }
    ColorDialog {
        id: microphoneColorDialog
        title: I18n.tr("settings.menu_bar.microphone_color", "Microphone indicator color")
        onAccepted: topbarPreferences.microphoneColor = selectedColor.toString()
    }
    readonly property bool magnificationSelected: controller.hoverEffect === "magnification"
    readonly property bool taskbarSelected: controller.style === "taskbar"
    readonly property var alignmentOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.center", "Center"),
        I18n.tr("apps.settings.pages.appearance.dock.option.left", "Left")
    ]

    readonly property var startMenuKeys: ["launcher", "launchpad", "windows11", "windows10"]
    readonly property var startMenuOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.start_launcher", "Launcher"),
        I18n.tr("apps.settings.pages.appearance.dock.option.start_launchpad", "Launchpad"),
        I18n.tr("apps.settings.pages.appearance.dock.option.start_windows11", "W11"),
        I18n.tr("apps.settings.pages.appearance.dock.option.start_windows10", "W10")
    ]
    readonly property var clickAnimationKeys: ["shrink", "bounce", "none"]
    readonly property var clickAnimationOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.anim_shrink", "Shrink"),
        I18n.tr("apps.settings.pages.appearance.dock.option.anim_bounce", "Bounce"),
        I18n.tr("apps.settings.pages.appearance.dock.option.anim_none", "None")
    ]
    readonly property var launchAnimationKeys: ["bounce", "pulse", "none"]
    readonly property var launchAnimationOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.anim_bounce", "Bounce"),
        I18n.tr("apps.settings.pages.appearance.dock.option.anim_pulse", "Pulse"),
        I18n.tr("apps.settings.pages.appearance.dock.option.anim_none", "None")
    ]

    function statusItemLabel(item) {
        if (item.label === "network")
            return I18n.tr("apps.settings.pages.appearance.dock.status.network", "Network")
        if (item.label === "bluetooth")
            return I18n.tr("apps.settings.pages.appearance.dock.status.bluetooth", "Bluetooth")
        if (item.label === "volume")
            return I18n.tr("apps.settings.pages.appearance.dock.status.volume", "Volume")
        return item.label
    }

    Component.onCompleted: controller.refreshStatusItems()
    onTaskbarSelectedChanged: if (taskbarSelected) controller.refreshStatusItems()
    readonly property var wallpaperController: SettingsController.wallpaper
    property bool showAdvanced: false
    readonly property var positionOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.bottom", "Bottom"),
        I18n.tr("apps.settings.pages.appearance.dock.option.left", "Left"),
        I18n.tr("apps.settings.pages.appearance.dock.option.right", "Right")
    ]
    readonly property var hoverOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.none", "None"),
        I18n.tr("apps.settings.pages.appearance.dock.option.lift", "Lift"),
        I18n.tr("apps.settings.pages.appearance.dock.option.magnification", "Magnification")
    ]
    readonly property var autoHideOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.never", "Never"),
        I18n.tr("apps.settings.pages.appearance.dock.option.intelligent", "Intelligent"),
        I18n.tr("apps.settings.pages.appearance.dock.option.always", "Always")
    ]
    readonly property var indicatorOptions: [
        I18n.tr("apps.settings.pages.appearance.dock.option.line", "Line"),
        I18n.tr("apps.settings.pages.appearance.dock.option.dot", "Dot"),
        I18n.tr("apps.settings.pages.appearance.dock.option.none", "None")
    ]

    function indexOf(values, value) {
        return Math.max(0, values.indexOf(value))
    }

    function unit(value) {
        return Math.round(value) + " "
            + I18n.tr("apps.settings.pages.appearance.dock.unit.pixels", "px")
    }

    function compactNumber(value, decimals) {
        var text = Number(value).toFixed(decimals)
        while (text.indexOf(".") >= 0 && (text.endsWith("0") || text.endsWith(".")))
            text = text.slice(0, -1)
        return text
    }

    function scaleUnit(value) {
        return compactNumber(value, 2) + "×"
    }

    component StyleCard: FocusScope {
        id: styleCard

        property string styleId: "dock"
        property string label: ""
        property string description: ""
        readonly property bool selected: root.controller.style === styleId
        readonly property bool hovered: styleMouse.containsMouse
        readonly property bool taskbarShape: styleId === "taskbar"

        activeFocusOnTab: true
        implicitHeight: 176
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Accessible.role: Accessible.Button
        Accessible.name: label

        function activate() {
            styleCard.forceActiveFocus()
            root.controller.setStyle(styleCard.styleId)
            root.controller.flush()
        }

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                styleCard.activate()
                event.accepted = true
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: Components.Theme.cardRadius
            color: styleCard.selected
                ? Qt.rgba(Components.Theme.accent.r, Components.Theme.accent.g,
                          Components.Theme.accent.b, 0.06)
                : styleCard.hovered
                    ? (Components.Theme.isLight ? Qt.rgba(0, 0, 0, 0.035) : Qt.rgba(1, 1, 1, 0.055))
                    : "transparent"
            border.width: styleCard.selected || styleCard.activeFocus ? 2 : 1
            border.color: styleCard.selected || styleCard.activeFocus
                ? Components.Theme.accent : Components.Theme.cardBorder
            scale: styleMouse.pressed ? 0.985 : 1.0
            Behavior on border.color {
                ColorAnimation { duration: Components.Theme.animationQuick; easing: Shared.Motion.curve("curves.outCubic") }
            }
            Behavior on scale {
                NumberAnimation { duration: Components.Theme.animationQuick; easing: Shared.Motion.curve("curves.outCubic") }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 6

            // A miniature desktop on the current wallpaper.
            Rectangle {
                id: miniDesktop
                Layout.fillWidth: true
                Layout.preferredHeight: 104
                radius: Components.Theme.cardRadius - 4
                color: Components.Theme.isLight ? "#d9dde4" : "#2a2d33"
                clip: true

                Image {
                    anchors.fill: parent
                    source: root.wallpaperController ? root.wallpaperController.effectivePreviewUrl : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize.width: 360
                    smooth: true
                }

                // Floating Dock.
                Rectangle {
                    visible: !styleCard.taskbarShape
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 7
                    width: dockIcons.implicitWidth + 12
                    height: 22
                    radius: 8
                    color: Components.Theme.isLight ? Qt.rgba(1, 1, 1, 0.62) : Qt.rgba(0.12, 0.12, 0.14, 0.62)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.22)

                    Row {
                        id: dockIcons
                        anchors.centerIn: parent
                        spacing: 4
                        Repeater {
                            model: 6
                            Rectangle {
                                required property int index
                                width: index === 2 ? 17 : 14
                                height: width
                                anchors.bottom: parent.bottom
                                radius: 4
                                color: index === 2 ? Components.Theme.accent : Qt.rgba(1, 1, 1, 0.78)
                            }
                        }
                    }
                }

                // Taskbar.
                Rectangle {
                    visible: styleCard.taskbarShape
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 18
                    color: Components.Theme.isLight ? Qt.rgba(0.95, 0.95, 0.96, 0.82) : Qt.rgba(0.11, 0.11, 0.12, 0.82)

                    Row {
                        anchors.centerIn: parent
                        spacing: 4
                        Grid {
                            anchors.verticalCenter: parent.verticalCenter
                            columns: 3
                            spacing: 1
                            Repeater {
                                model: 9
                                Rectangle { width: 2.5; height: 2.5; radius: 1.25; color: Components.Theme.accent }
                            }
                        }
                        Repeater {
                            model: 5
                            Item {
                                required property int index
                                width: 11
                                height: 14
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 9
                                    height: 9
                                    radius: 2
                                    color: Components.Theme.isLight ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(1, 1, 1, 0.78)
                                }
                                Rectangle {
                                    visible: index < 3
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.bottom: parent.bottom
                                    width: index === 1 ? 6 : 3
                                    height: 1.5
                                    radius: 1
                                    color: index === 1 ? Components.Theme.accent : Components.Theme.textSecondary
                                }
                            }
                        }
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: "12:00"
                        font.pixelSize: 7
                        color: Components.Theme.isLight ? "#222" : "#eee"
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: styleCard.label
                color: Components.Theme.textPrimary
                font.family: Components.Theme.fontFamily
                font.pixelSize: Components.Theme.fontSizeSmall
                font.weight: styleCard.selected ? Components.Theme.fontWeightDemiBold
                                                : Components.Theme.fontWeightMedium
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }

            Text {
                Layout.fillWidth: true
                text: styleCard.description
                color: Components.Theme.textSecondary
                font.family: Components.Theme.fontFamily
                font.pixelSize: Components.Theme.fontSizeSmall - 1
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }
        }

        MouseArea {
            id: styleMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: styleCard.activate()
        }
    }

    Form.ScrollPage {
        id: scrollPage
        objectName: "dockScrollPage"
        anchors.fill: parent
        contentMargins: 32
        maxWidth: 900

        Form.PageHeader {
            title: I18n.tr("settings.nav.dock", "Dock")
            subtitle: I18n.tr("apps.settings.pages.appearance.dock.subtitle_style", "Choose a Dock or a taskbar, then make it yours.")
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.style", "STYLE")
            Layout.bottomMargin: 12
        }

        Form.FormCard {
            objectName: "dockStyleCard"
            Layout.bottomMargin: 24
            margins: 8

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 10

                StyleCard {
                    objectName: "dockStyleOption-dock"
                    styleId: "dock"
                    label: I18n.tr("apps.settings.pages.appearance.dock.option.style_dock", "Dock")
                    description: I18n.tr("apps.settings.pages.appearance.dock.option.style_dock_hint", "Floating, with magnification")
                }

                StyleCard {
                    objectName: "dockStyleOption-taskbar"
                    styleId: "taskbar"
                    label: I18n.tr("apps.settings.pages.appearance.dock.option.style_taskbar", "Taskbar")
                    description: I18n.tr("apps.settings.pages.appearance.dock.option.style_taskbar_hint", "Full-width bar with Start and clock")
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.essentials", "ESSENTIALS")
            Layout.bottomMargin: 12
            visible: !root.taskbarSelected
        }

        Form.FormCard {
            objectName: "dockEssentialsCard"
            Layout.bottomMargin: 24
            visible: !root.taskbarSelected

            Form.SettingRow {
                objectName: "iconSizeRow"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.icon_size", "Icon size")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.icon_size", "Choose the resting size of Dock icons")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "iconSizeSlider"
                    from: 32
                    to: 64
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.iconSize
                    detentEnabled: true
                    detentValue: root.controller.defaultIconSize
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setIconSize(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.hover_effect", "Hover effect")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.hover_effect", "Choose how icons respond to pointer movement")

                Controls.SelectButton {
                    width: 180
                    label: root.hoverOptions[root.indexOf(["none", "lift", "magnification"], root.controller.hoverEffect)]
                    options: root.hoverOptions
                    selectedIndex: root.indexOf(["none", "lift", "magnification"], root.controller.hoverEffect)
                    onSelected: index => root.controller.setHoverEffect(["none", "lift", "magnification"][index])
                }
            }
            Form.SettingRow {
                objectName: "magnificationScaleRow"
                visible: root.magnificationSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.magnification_strength", "Magnification strength")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.magnification_strength", "Set how large hovered icons become")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "magnificationScaleSlider"
                    enabled: root.magnificationSelected
                    from: 1.0
                    to: 2.0
                    stepSize: 0.05
                    modelValueEnabled: true
                    modelValue: root.controller.magnificationScale
                    detentEnabled: true
                    detentValue: root.controller.defaultMagnificationScale
                    valueText: root.scaleUnit(displayedValue)
                    onValueEdited: editedValue => root.controller.setMagnificationScale(editedValue)
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                visible: !root.taskbarSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.position", "Position")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.position", "Choose which screen edge owns the Dock")

                Controls.SelectButton {
                    width: 180
                    label: root.positionOptions[root.indexOf(["bottom", "left", "right"], root.controller.position)]
                    options: root.positionOptions
                    selectedIndex: root.indexOf(["bottom", "left", "right"], root.controller.position)
                    onSelected: index => root.controller.setPosition(["bottom", "left", "right"][index])
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.auto_hide", "Auto-hide")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.auto_hide", "Choose when the Dock collapses while staying edge-revealable")
                isLast: true

                Controls.SelectButton {
                    width: 180
                    label: root.autoHideOptions[root.indexOf(["never", "intelligent", "always"], root.controller.autoHide)]
                    options: root.autoHideOptions
                    selectedIndex: root.indexOf(["never", "intelligent", "always"], root.controller.autoHide)
                    onSelected: index => root.controller.setAutoHide(["never", "intelligent", "always"][index])
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.taskbar", "TASKBAR")
            Layout.bottomMargin: 12
            visible: root.taskbarSelected
        }

        Form.FormCard {
            objectName: "taskbarEssentialsCard"
            visible: root.taskbarSelected
            Layout.bottomMargin: 24

            Form.SettingRow {
                objectName: "taskbarHeightRow"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_height", "Taskbar height")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_height", "48 px matches Windows 11")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "taskbarHeightSlider"
                    from: 32
                    to: 72
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.taskbarHeight
                    detentEnabled: true
                    detentValue: root.controller.defaultTaskbarHeight
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setTaskbarHeight(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }

            Form.SettingRow {
                objectName: "taskbarIconSizeRow"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.icon_size", "Icon size")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_icon_size", "The taskbar grows with its icons")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "taskbarIconSizeSlider"
                    from: 16
                    to: 40
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.taskbarIconSize
                    detentEnabled: true
                    detentValue: root.controller.defaultTaskbarIconSize
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setTaskbarIconSize(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_alignment", "Alignment")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_alignment", "Where Start and the apps sit on the bar")

                Controls.SelectButton {
                    objectName: "taskbarAlignmentSelect"
                    width: 180
                    label: root.alignmentOptions[root.indexOf(["center", "left"], root.controller.taskbarAlignment)]
                    options: root.alignmentOptions
                    selectedIndex: root.indexOf(["center", "left"], root.controller.taskbarAlignment)
                    onSelected: index => { root.controller.setTaskbarAlignment(["center", "left"][index]); root.controller.flush() }
                }
            }

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.auto_hide", "Auto-hide")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_auto_hide", "Choose when the taskbar slides off the screen edge")

                Controls.SelectButton {
                    width: 180
                    label: root.autoHideOptions[root.indexOf(["never", "intelligent", "always"], root.controller.autoHide)]
                    options: root.autoHideOptions
                    selectedIndex: root.indexOf(["never", "intelligent", "always"], root.controller.autoHide)
                    onSelected: index => root.controller.setAutoHide(["never", "intelligent", "always"][index])
                }
            }

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_previews", "Window thumbnails on hover")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_previews", "Show a running app's windows when the pointer rests on it")
                isLast: true

                Controls.ToggleSwitch {
                    objectName: "taskbarPreviewsToggle"
                    checked: root.controller.windowPreviewsEnabled
                    onToggled: targetChecked => { root.controller.setWindowPreviewsEnabled(targetChecked); root.controller.flush() }
                }
            }
        }

        Form.FormCard {
            visible: root.taskbarSelected
            Layout.bottomMargin: 24

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_workspaces", "Show workspaces")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_workspaces", "Workspace dots next to the Astrea button")
                isLast: true

                Controls.ToggleSwitch {
                    objectName: "taskbarWorkspacesToggle"
                    checked: root.controller.taskbarShowWorkspaces
                    onToggled: targetChecked => { root.controller.setTaskbarShowWorkspaces(targetChecked); root.controller.flush() }
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.start_menu", "START MENU")
            Layout.bottomMargin: 12
        }

        Form.FormCard {
            objectName: "startMenuCard"
            Layout.bottomMargin: 24

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.start_menu_style", "Style")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.start_menu_style", "What the Super key and the Astrea button open")
                isLast: !exitRow.visible && !blurRow.visible

                Controls.SelectButton {
                    objectName: "startMenuStyleSelect"
                    width: 180
                    label: root.startMenuOptions[Math.max(0, root.indexOf(root.startMenuKeys, root.controller.startMenuStyle))]
                    options: root.startMenuOptions
                    selectedIndex: root.indexOf(root.startMenuKeys, root.controller.startMenuStyle)
                    onSelected: index => { root.controller.setStartMenuStyle(root.startMenuKeys[index]); root.controller.flush() }
                }
            }
            Form.SettingRow {
                id: exitRow
                visible: root.controller.startMenuStyle === "windows10"
                    || root.controller.startMenuStyle === "windows11"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.start_menu_exit", "Close animation")
                isLast: !recommendedRow.visible

                Controls.SelectButton {
                    width: 190
                    options: [
                        I18n.tr("apps.settings.pages.appearance.dock.option.start_menu_exit_default", "Default"),
                        I18n.tr("apps.settings.pages.appearance.dock.option.start_menu_exit_edge", "Below the screen")
                    ]
                    selectedIndex: root.controller.startMenuExitToScreenEdge ? 1 : 0
                    label: options[selectedIndex]
                    onSelected: index => {
                        root.controller.setStartMenuExitToScreenEdge(index === 1)
                        root.controller.flush()
                    }
                }
            }

            Form.SettingRow {
                id: recommendedRow
                visible: root.controller.startMenuStyle === "windows11"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.start_menu_recommended", "Show Recommended")
                isLast: true

                Controls.ToggleSwitch {
                    checked: root.controller.startMenuShowRecommended
                    onToggled: targetChecked => {
                        root.controller.setStartMenuShowRecommended(targetChecked)
                        root.controller.flush()
                    }
                }
            }

            Form.SettingRow {
                id: blurRow
                visible: root.controller.startMenuStyle === "launchpad"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.launchpad_blur", "Background blur")
                isLast: true

                Controls.Slider {
                    from: 1
                    to: 6
                    stepSize: 1
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    modelValueEnabled: true
                    modelValue: root.controller.launchpadBlurPasses
                    onValueEdited: value => root.controller.setLaunchpadBlurPasses(Math.round(value))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.taskbar_animations", "ANIMATIONS")
            Layout.bottomMargin: 12
            visible: root.taskbarSelected
        }

        Form.FormCard {
            objectName: "taskbarAnimationsCard"
            visible: root.taskbarSelected
            Layout.bottomMargin: 24

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_click_animation", "On click")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_click_animation", "How an icon reacts when you click it")

                Controls.SelectButton {
                    objectName: "taskbarClickAnimationSelect"
                    width: 180
                    label: root.clickAnimationOptions[Math.max(0, root.indexOf(root.clickAnimationKeys, root.controller.taskbarClickAnimation))]
                    options: root.clickAnimationOptions
                    selectedIndex: root.indexOf(root.clickAnimationKeys, root.controller.taskbarClickAnimation)
                    onSelected: index => { root.controller.setTaskbarClickAnimation(root.clickAnimationKeys[index]); root.controller.flush() }
                }
            }

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_launch_animation", "While an app opens")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_launch_animation", "The icon moves until the app shows its window")

                Controls.SelectButton {
                    objectName: "taskbarLaunchAnimationSelect"
                    width: 180
                    label: root.launchAnimationOptions[Math.max(0, root.indexOf(root.launchAnimationKeys, root.controller.taskbarLaunchAnimation))]
                    options: root.launchAnimationOptions
                    selectedIndex: root.indexOf(root.launchAnimationKeys, root.controller.taskbarLaunchAnimation)
                    onSelected: index => { root.controller.setTaskbarLaunchAnimation(root.launchAnimationKeys[index]); root.controller.flush() }
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.clock", "CLOCK")
            Layout.bottomMargin: 12
            visible: root.taskbarSelected
        }

        Form.FormCard {
            objectName: "taskbarClockCard"
            visible: root.taskbarSelected
            Layout.bottomMargin: 24

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_clock", "Show clock")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_clock", "Time at the right end of the taskbar")
                isLast: !root.controller.taskbarShowClock

                Controls.ToggleSwitch {
                    objectName: "taskbarClockToggle"
                    checked: root.controller.taskbarShowClock
                    onToggled: targetChecked => { root.controller.setTaskbarShowClock(targetChecked); root.controller.flush() }
                }
            }

            Form.SettingRow {
                visible: root.controller.taskbarShowClock
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_date", "Show date")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_date", "The date under the time")
                isLast: true

                Controls.ToggleSwitch {
                    objectName: "taskbarDateToggle"
                    checked: root.controller.taskbarShowDate
                    onToggled: targetChecked => { root.controller.setTaskbarShowDate(targetChecked); root.controller.flush() }
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.status_icons", "STATUS ICONS")
            Layout.bottomMargin: 12
            visible: root.taskbarSelected
        }

        Form.FormCard {
            objectName: "taskbarStatusCard"
            visible: root.taskbarSelected
            Layout.bottomMargin: 24

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.taskbar_status", "Status icons in the taskbar")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.taskbar_status", "Network, Bluetooth, volume and tray apps move from the top bar to the taskbar. Press and hold an icon, then drag it to move it.")
                isLast: !root.controller.taskbarShowStatus || root.controller.statusItems.length === 0

                Controls.ToggleSwitch {
                    objectName: "taskbarStatusToggle"
                    checked: root.controller.taskbarShowStatus
                    onToggled: targetChecked => { root.controller.setTaskbarShowStatus(targetChecked); root.controller.flush() }
                }
            }

            Repeater {
                model: root.controller.taskbarShowStatus ? root.controller.statusItems : []

                Form.SettingRow {
                    required property var modelData
                    required property int index
                    objectName: "taskbarStatusItem-" + modelData.key
                    label: root.statusItemLabel(modelData)
                    sublabel: modelData.builtin
                        ? I18n.tr("apps.settings.pages.appearance.dock.sublabel.status_builtin", "System icon")
                        : I18n.tr("apps.settings.pages.appearance.dock.sublabel.status_tray", "Tray app")
                    isLast: index === root.controller.statusItems.length - 1

                    Controls.ToggleSwitch {
                        checked: root.controller.taskbarHiddenStatus.indexOf(modelData.key) < 0
                        onToggled: targetChecked => root.controller.setStatusItemHidden(modelData.key, !targetChecked)
                    }
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.windows", "WINDOWS")
            Layout.bottomMargin: 12
            visible: !root.taskbarSelected
        }

        Form.FormCard {
            objectName: "dockWindowsCard"
            Layout.bottomMargin: 24
            visible: !root.taskbarSelected

            Form.SettingRow {
                visible: !root.taskbarSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.minimize_to_application", "Minimize windows into application icon")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.minimize_to_application", "Windows minimize into their app icon instead of a thumbnail at the end of the Dock")

                Controls.ToggleSwitch {
                    objectName: "minimizeToApplicationToggle"
                    checked: root.controller.minimizeToApplication
                    onToggled: targetChecked => { root.controller.setMinimizeToApplication(targetChecked); root.controller.flush() }
                }
            }
            Form.SettingRow {
                visible: !root.taskbarSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.window_previews", "Window previews on hover")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.window_previews", "Show all windows when hovering over an app with multiple windows")

                Controls.ToggleSwitch {
                    objectName: "windowPreviewsToggle"
                    checked: root.controller.windowPreviewsEnabled
                    onToggled: targetChecked => { root.controller.setWindowPreviewsEnabled(targetChecked); root.controller.flush() }
                }
            }
            Form.SettingRow {
                visible: !root.taskbarSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.separate_unpinned_apps", "Separate pinned and recent apps")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.separate_unpinned_apps", "Show a divider between pinned apps and other running apps")

                Controls.ToggleSwitch {
                    objectName: "separateUnpinnedAppsToggle"
                    checked: root.controller.separateUnpinnedApps
                    onToggled: targetChecked => { root.controller.setSeparateUnpinnedApps(targetChecked); root.controller.flush() }
                }
            }
            Form.SettingRow {
                visible: !root.taskbarSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.show_trash", "Show Trash in the Dock")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.show_trash", "Show the Trash at the end of the Dock")
                isLast: true

                Controls.ToggleSwitch {
                    objectName: "showTrashToggle"
                    checked: root.controller.showTrash
                    onToggled: targetChecked => { root.controller.setShowTrash(targetChecked); root.controller.flush() }
                }
            }
        }

        Item {
            objectName: "dockAdvancedToggle"
            visible: !root.taskbarSelected
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            Layout.bottomMargin: root.showAdvanced ? 12 : 24

            Row {
                anchors.left: parent.left
                anchors.leftMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "\u203A"
                    rotation: root.showAdvanced ? 90 : 0
                    color: Components.Theme.accent
                    font.pixelSize: 18
                    Behavior on rotation {
                        NumberAnimation { duration: Components.Theme.animationQuick; easing: Shared.Motion.curve("curves.outCubic") }
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.showAdvanced
                        ? I18n.tr("apps.settings.pages.appearance.dock.action.hide_advanced", "Hide advanced options")
                        : I18n.tr("apps.settings.pages.appearance.dock.action.show_advanced", "Show advanced options")
                    color: Components.Theme.accent
                    font.family: Components.Theme.fontFamily
                    font.pixelSize: Components.Theme.fontSizeSmall
                    font.weight: Components.Theme.fontWeightMedium
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.showAdvanced = !root.showAdvanced
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.appearance_advanced", "LOOK")
            Layout.bottomMargin: 12
            visible: !root.taskbarSelected && root.showAdvanced
        }

        Form.FormCard {
            objectName: "dockLookCard"
            Layout.bottomMargin: 24
            visible: !root.taskbarSelected && root.showAdvanced

            Form.SettingRow {
                objectName: "itemSpacingRow"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.icon_spacing", "Icon spacing")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.icon_spacing", "Set the distance between neighboring icons")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "itemSpacingSlider"
                    from: 0
                    to: 24
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.itemSpacing
                    detentEnabled: true
                    detentValue: root.controller.defaultItemSpacing
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setItemSpacing(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                objectName: "panelPaddingRow"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.panel_padding", "Panel padding")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.panel_padding", "Set the space between the panel edge and icons")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "panelPaddingSlider"
                    from: 0
                    to: 32
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.panelPadding
                    detentEnabled: true
                    detentValue: root.controller.defaultPanelPadding
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setPanelPadding(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.floating", "Floating Dock")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.floating", "Keep the configured edge distance when the Dock is floating")

                Controls.ToggleSwitch {
                    checked: root.controller.floating
                    onToggled: targetChecked => { root.controller.setFloating(targetChecked); root.controller.flush() }
                }
            }
            Form.SettingRow {
                objectName: "edgeMarginRow"
                visible: root.controller.floating
                label: I18n.tr("apps.settings.pages.appearance.dock.label.edge_margin", "Distance from screen edge")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.edge_margin", "Preserved while Floating Dock is disabled")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "edgeMarginSlider"
                    from: 0
                    to: 48
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.edgeMargin
                    detentEnabled: true
                    detentValue: root.controller.defaultEdgeMargin
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setEdgeMargin(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                objectName: "cornerRadiusRow"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.corner_radius", "Corner radius")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.corner_radius", "Round the Dock panel corners")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "cornerRadiusSlider"
                    from: 0
                    to: 48
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.cornerRadius
                    detentEnabled: true
                    detentValue: root.controller.defaultCornerRadius
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setCornerRadius(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                objectName: "magnificationRadiusRow"
                visible: root.magnificationSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.magnification_radius", "Magnification radius")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.magnification_radius", "Set how far magnification reaches along the Dock")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "magnificationRadiusSlider"
                    enabled: root.magnificationSelected
                    from: 1.0
                    to: 4.0
                    stepSize: 0.05
                    modelValueEnabled: true
                    modelValue: root.controller.magnificationRadius
                    detentEnabled: true
                    detentValue: root.controller.defaultMagnificationRadius
                    valueText: root.scaleUnit(displayedValue)
                    onValueEdited: editedValue => root.controller.setMagnificationRadius(editedValue)
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.indicator_style", "Indicator style")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.indicator_style", "Show which running applications are active")

                Controls.SelectButton {
                    width: 180
                    label: root.indicatorOptions[root.indexOf(["line", "dot", "none"], root.controller.indicatorStyle)]
                    options: root.indicatorOptions
                    selectedIndex: root.indexOf(["line", "dot", "none"], root.controller.indicatorStyle)
                    onSelected: index => root.controller.setIndicatorStyle(["line", "dot", "none"][index])
                }
            }
            Form.SettingRow {
                objectName: "indicatorSizeRow"
                visible: root.controller.indicatorStyle !== "none"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.indicator_size", "Indicator size")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.indicator_size", "Set line thickness or dot diameter")
                isLast: true

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "indicatorSizeSlider"
                    enabled: root.controller.indicatorStyle !== "none"
                    from: 1
                    to: 12
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.indicatorSize
                    detentEnabled: true
                    detentValue: root.controller.defaultIndicatorSize
                    valueText: root.unit(displayedValue)
                    onValueEdited: editedValue => root.controller.setIndicatorSize(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.icon_feedback", "ICON FEEDBACK")
            Layout.bottomMargin: 12
            visible: !root.taskbarSelected && root.showAdvanced
        }

        Form.FormCard {
            objectName: "iconFeedbackCard"
            Layout.bottomMargin: 24
            visible: !root.taskbarSelected && root.showAdvanced

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.hover_indicator", "Hover indicator")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.hover_indicator", "Show a plate behind the icon under the pointer")

                Controls.SelectButton {
                    objectName: "hoverIndicatorSelect"
                    width: 180
                    label: root.hoverIndicatorOptions[root.indexOf(root.hoverIndicatorValues, root.controller.hoverIndicator)]
                    options: root.hoverIndicatorOptions
                    selectedIndex: root.indexOf(root.hoverIndicatorValues, root.controller.hoverIndicator)
                    onSelected: index => root.controller.setHoverIndicator(root.hoverIndicatorValues[index])
                }
            }
            Form.SettingRow {
                visible: root.controller.hoverIndicator !== "none"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.hover_strength", "Hover strength")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.hover_strength", "Set how visible the plate is")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "hoverStrengthSlider"
                    enabled: root.controller.hoverIndicator !== "none"
                    from: 4
                    to: 40
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.hoverIndicatorStrength
                    detentEnabled: true
                    detentValue: root.controller.defaultHoverIndicatorStrength
                    valueText: Math.round(displayedValue) + "%"
                    onValueEdited: editedValue => root.controller.setHoverIndicatorStrength(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.press_effect", "Press effect")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.press_effect", "Choose what an icon does while you hold it")

                Controls.SelectButton {
                    objectName: "pressEffectSelect"
                    width: 180
                    label: root.pressEffectOptions[root.indexOf(root.pressEffectValues, root.controller.pressEffect)]
                    options: root.pressEffectOptions
                    selectedIndex: root.indexOf(root.pressEffectValues, root.controller.pressEffect)
                    onSelected: index => root.controller.setPressEffect(root.pressEffectValues[index])
                }
            }
            Form.SettingRow {
                visible: root.controller.pressEffect !== "none"
                label: I18n.tr("apps.settings.pages.appearance.dock.label.press_strength", "Press strength")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.press_strength", "Set how far the icon darkens or shrinks")
                isLast: true

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "pressStrengthSlider"
                    enabled: root.controller.pressEffect !== "none"
                    from: 10
                    to: 60
                    stepSize: 1
                    modelValueEnabled: true
                    modelValue: root.controller.pressEffectStrength
                    detentEnabled: true
                    detentValue: root.controller.defaultPressEffectStrength
                    valueText: Math.round(displayedValue) + "%"
                    onValueEdited: editedValue => root.controller.setPressEffectStrength(Math.round(editedValue))
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.motion", "MOTION")
            Layout.bottomMargin: 12
            visible: root.taskbarSelected || root.showAdvanced
        }

        Form.FormCard {
            objectName: "dockMotionCard"
            Layout.bottomMargin: 24
            visible: root.taskbarSelected || root.showAdvanced

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.animations", "Animations")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.animations", "Animate Dock and Taskbar movement and hover transitions")
                isLast: root.taskbarSelected && !root.controller.animationsEnabled

                Controls.ToggleSwitch {
                    checked: root.controller.animationsEnabled
                    onToggled: targetChecked => { root.controller.setAnimationsEnabled(targetChecked); root.controller.flush() }
                }
            }
            Form.SettingRow {
                objectName: "animationSpeedRow"
                isLast: root.taskbarSelected
                visible: root.controller.animationsEnabled
                label: I18n.tr("apps.settings.pages.appearance.dock.label.animation_speed", "Animation speed")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.animation_speed", "Adjust how quickly Dock and Taskbar transitions complete")

                Controls.Slider {
                    showEndpointGlyphs: false
                    showValueLabel: true
                    showValueTooltip: false
                    objectName: "animationSpeedSlider"
                    enabled: root.controller.animationsEnabled
                    from: 0.25
                    to: 4.0
                    stepSize: 0.05
                    modelValueEnabled: true
                    modelValue: root.controller.animationSpeed
                    detentEnabled: true
                    detentValue: root.controller.defaultAnimationSpeed
                    valueText: root.scaleUnit(displayedValue)
                    onValueEdited: editedValue => root.controller.setAnimationSpeed(editedValue)
                    onPressedChanged: if (!pressed) root.controller.flush()
                }
            }
            Form.SettingRow {
                visible: !root.taskbarSelected
                label: I18n.tr("apps.settings.pages.appearance.dock.label.minimized_thumbnails", "Show minimized windows")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.minimized_thumbnails", "Show minimized windows as thumbnails at the end of the Dock")
                isLast: true

                Controls.ToggleSwitch {
                    objectName: "minimizedThumbnailsToggle"
                    checked: root.controller.minimizedThumbnailsEnabled
                    onToggled: targetChecked => { root.controller.setMinimizedThumbnailsEnabled(targetChecked); root.controller.flush() }
                }
            }
        }

        Form.SectionHeader {
            text: I18n.tr("apps.settings.pages.appearance.dock.text.menu_bar_desktop", "MENU BAR & DESKTOP")
            Layout.bottomMargin: 12
        }

        Form.FormCard {
            objectName: "menuBarCard"
            Layout.bottomMargin: 24

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.popup_style", "Popover style")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.popup_style",
                                  "Float menus below the bar, or slide them out from under it")

                Controls.SelectButton {
                    objectName: "popupStyleSelect"
                    width: 180
                    label: root.popupStyleOptions[root.indexOf(root.popupStyleValues, topbarPreferences.popupStyle)]
                    options: root.popupStyleOptions
                    selectedIndex: root.indexOf(root.popupStyleValues, topbarPreferences.popupStyle)
                    onSelected: index => topbarPreferences.popupStyle = root.popupStyleValues[index]
                }
            }
            Form.SettingRow {
                label: I18n.tr("settings.menu_bar.microphone_always", "Always show microphone control")
                sublabel: I18n.tr("settings.menu_bar.microphone_always_description",
                                  "Keep the control in the menu bar when the microphone is idle")

                Controls.ToggleSwitch {
                    objectName: "microphoneAlwaysVisibleToggle"
                    checked: topbarPreferences.microphoneAlwaysVisible
                    onToggled: value => topbarPreferences.microphoneAlwaysVisible = value
                    accessibleName: I18n.tr("settings.menu_bar.microphone_always", "Always show microphone control")
                }
            }
            Form.SettingRow {
                label: I18n.tr("settings.menu_bar.microphone_color", "Microphone indicator color")

                RowLayout {
                    spacing: 8
                    Rectangle {
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                        radius: width / 2
                        color: topbarPreferences.microphoneColor
                        border.color: Components.Theme.cardBorder
                    }
                    Controls.Button {
                        objectName: "microphoneColorButton"
                        label: I18n.tr("settings.menu_bar.choose_microphone_color", "Choose color")
                        controlWidth: 132
                        onClicked: {
                            microphoneColorDialog.selectedColor = topbarPreferences.microphoneColor
                            microphoneColorDialog.open()
                        }
                    }
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.click_wallpaper_reveal", "Click wallpaper to reveal desktop")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.click_wallpaper_reveal", "Clicking an empty spot of the wallpaper moves every window to the screen edges. Super+D always works.")

                Controls.ToggleSwitch {
                    objectName: "clickWallpaperRevealToggle"
                    accessibleName: I18n.tr("apps.settings.pages.appearance.dock.label.click_wallpaper_reveal", "Click wallpaper to reveal desktop")
                    enabled: SettingsController.animations.available && !SettingsController.animations.busy
                    checked: SettingsController.animations.clickWallpaperRevealsDesktop
                    onToggled: targetChecked => SettingsController.animations.setClickWallpaperRevealsDesktop(targetChecked)
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.follow_moved_window", "Follow window when moving to a workspace")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.follow_moved_window", "Moving the focused window to another workspace also switches to that workspace.")

                Controls.ToggleSwitch {
                    objectName: "followMovedWindowToggle"
                    accessibleName: I18n.tr("apps.settings.pages.appearance.dock.label.follow_moved_window", "Follow window when moving to a workspace")
                    enabled: SettingsController.animations.available && !SettingsController.animations.busy
                    checked: SettingsController.animations.followMovedWindow
                    onToggled: targetChecked => SettingsController.animations.setFollowMovedWindow(targetChecked)
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.window_slide_back", "Slide back overlapping windows")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.window_slide_back", "Raising a window slides the windows that covered it out of the way, then back underneath it.")

                Controls.ToggleSwitch {
                    objectName: "windowSlideBackToggle"
                    accessibleName: I18n.tr("apps.settings.pages.appearance.dock.label.window_slide_back", "Slide back overlapping windows")
                    enabled: SettingsController.animations.available && !SettingsController.animations.busy
                    checked: SettingsController.animations.windowSlideBack
                    onToggled: targetChecked => SettingsController.animations.setWindowSlideBack(targetChecked)
                }
            }
            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.fullscreen_workspace", "Open fullscreen windows in their own workspace")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.fullscreen_workspace", "A window entering fullscreen moves to a new workspace and returns to its original one when it leaves fullscreen.")
                isLast: true

                Controls.ToggleSwitch {
                    objectName: "fullscreenWorkspaceToggle"
                    accessibleName: I18n.tr("apps.settings.pages.appearance.dock.label.fullscreen_workspace", "Open fullscreen windows in their own workspace")
                    enabled: SettingsController.animations.available && !SettingsController.animations.busy
                    checked: SettingsController.animations.fullscreenWorkspace
                    onToggled: targetChecked => SettingsController.animations.setFullscreenWorkspace(targetChecked)
                }
            }
        }

        Text {
            visible: root.controller.lastError !== ""
            Layout.fillWidth: true
            Layout.bottomMargin: 24
            text: root.controller.lastError
            color: Components.Theme.errorColor
            font.family: Components.Theme.typography.role("caption").family
            font.pixelSize: Components.Theme.typography.role("caption").pixelSize
            lineHeight: Components.Theme.typography.role("caption").lineHeight
            lineHeightMode: Text.ProportionalHeight
            font.letterSpacing: Components.Theme.typography.role("caption").letterSpacing
            wrapMode: Text.WordWrap
        }

        Form.FormCard {
            objectName: "dockRestoreFooter"
            Layout.bottomMargin: 32

            Form.SettingRow {
                label: I18n.tr("apps.settings.pages.appearance.dock.label.restore_defaults", "Restore defaults")
                sublabel: I18n.tr("apps.settings.pages.appearance.dock.sublabel.restore_defaults", "Reset every Dock setting except your pinned apps")
                isLast: true

                Controls.ButtonCapsule {
                    objectName: "restoreDefaultsButton"
                    label: I18n.tr("apps.settings.pages.appearance.dock.action.restore", "Restore")
                    accessibleName: I18n.tr(
                        "apps.settings.pages.appearance.dock.action.restore_defaults",
                        "Restore Defaults")
                    enabled: !root.controller.isDefault
                    onClicked: root.controller.restoreDefaults()
                }
            }
        }
    }

    Item {
        id: restoreToast
        objectName: "dockRestoreToast"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        width: Math.min(parent.width - 32, 360)
        height: 44
        visible: root.controller.canUndoRestore
        enabled: visible
        z: 20
        opacity: visible ? 1 : 0

        Rectangle {
            anchors.fill: parent
            radius: Components.Theme.controlRadius
            color: Components.Theme.popupBg
            border.width: 1
            border.color: Components.Theme.cardBorder
        }

        Row {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 8
            spacing: 12

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - undoButton.implicitWidth - parent.spacing)
                text: I18n.tr(
                    "apps.settings.pages.appearance.dock.status.restored",
                    "Dock settings restored")
                color: Components.Theme.textPrimary
                font.family: Components.Theme.typography.role("caption").family
                font.pixelSize: Components.Theme.typography.role("caption").pixelSize
                lineHeight: Components.Theme.typography.role("caption").lineHeight
                lineHeightMode: Text.ProportionalHeight
                font.letterSpacing: Components.Theme.typography.role("caption").letterSpacing
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
            }

            Controls.Button {
                id: undoButton
                objectName: "dockRestoreUndoButton"
                anchors.verticalCenter: parent.verticalCenter
                label: I18n.tr(
                    "apps.settings.pages.appearance.dock.action.undo",
                    "Undo")
                flat: true
                enabled: root.controller.canUndoRestore
                onClicked: root.controller.undoRestore()
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: Components.Theme.animationQuick
                easing: Shared.Motion.curve("curves.outCubic")
            }
        }
    }
}
