import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Effects
Item {
    id: sel

    property var theme: AppThemeDefault

    // ── Interface ─────────────────────────────────────────────────────────
    property string label: ""
    property var    options: []
    property int    selectedIndex: -1
    property string popupDirection: "down" // Adicionando a propriedade
    signal selected(int index)
    property bool isButton: false
    property bool showChevron: true
    property bool showButtonIcon: true

    // ── Styling (Premium Defaults) ───────────────────────────────
    property color accent: sel.theme.accent
    property color textPrimary: sel.theme.textPrimary
    property color textSecondary: sel.theme.textSecondary
    property color cardBg: sel.theme.cardBg
    property color cardBorder: sel.theme.cardBorder
    // Drawn inside the window, where nothing blurs what is behind it:
    // opaque, so the rows underneath do not show through the list.
    property color popupBg: Qt.rgba(sel.theme.popupBg.r, sel.theme.popupBg.g, sel.theme.popupBg.b, 1)

    implicitHeight: sel.theme.polished ? sel.theme.selectHeight : Math.max(36, Math.ceil(sel.theme.typography.role("label").pixelSize * sel.theme.typography.role("label").lineHeight) + 16)

    readonly property int maxVisible: 5
    readonly property int itemH:      sel.theme.menuItemHeight
    readonly property int popupPad:   sel.theme.spacingSmall
    readonly property int visibleRows: Math.min(sel.options.length, sel.maxVisible)
    // Rows are separated by the list spacing, so it counts toward the height.
    readonly property int listH: sel.visibleRows * sel.itemH
        + Math.max(0, sel.visibleRows - 1) * sel.theme.spacingMicro + popupPad * 2
    readonly property bool isLight: sel.theme.themeMode === 1
    readonly property color restingBg: sel.theme.polished ? sel.theme.buttonFill : sel.cardBg
    readonly property color hoverBg: sel.theme.controlHoverFill
    readonly property color popupHoverBg: isLight ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color popupBorder: isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.10)
    readonly property color popupShadow: isLight ? Qt.rgba(0, 0, 0, 0.22) : Qt.rgba(0, 0, 0, 0.73)

    activeFocusOnTab: enabled
    Accessible.role: sel.isButton ? Accessible.Button : Accessible.ComboBox
    Accessible.name: sel.label

    Keys.onPressed: function(event) {
        if (!sel.enabled)
            return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            if (sel.isButton)
                sel.selected(-1)
            else if (dropdown.visible)
                dropdown.close()
            else
                dropdown.open()
            event.accepted = true
        }
    }

    // ── Main Button ───────────────────────────────────────────────────────
    Rectangle {
        id: btnRect
        anchors.fill: parent
        radius: sel.theme.pillControls ? height / 2 : sel.theme.controlRadius
        scale: btnArea.pressed ? sel.theme.pressScale : 1
        Behavior on scale { enabled: sel.theme.pressScale < 1; NumberAnimation { duration: sel.theme.animationQuick; easing.type: Easing.OutCubic } }
        color: !sel.enabled ? sel.cardBg
            : (btnArea.containsMouse ? sel.hoverBg : sel.restingBg)
        border.width: 1
        border.color: sel.enabled && (dropdown.visible || btnArea.pressed || sel.activeFocus)
            ? sel.accent : (sel.theme.polished ? sel.theme.buttonBorder : sel.cardBorder)

        Behavior on color { ColorAnimation { duration: sel.theme.animationNormal } }

        AppEdgeHighlight {
            theme: sel.theme
            anchors { left: parent.left; right: parent.right; top: parent.top }
            radius: parent.radius
        }
        Behavior on border.color { ColorAnimation { duration: sel.theme.animationNormal } }

        AppPressTint {

            theme: sel.theme
            anchors.fill: parent
            radius: parent.radius
            pressed: sel.enabled && btnArea.pressed
        }

        RowLayout {
            anchors { fill: parent; leftMargin: sel.theme.spacingMedium; rightMargin: sel.theme.spacingMedium }
            spacing: sel.theme.spacing
            Text {
                Layout.fillWidth: true
                text: sel.label
                color: sel.enabled ? sel.textPrimary : sel.textSecondary
                font.family: sel.theme.typography.role("label").family
                font.pixelSize: sel.theme.typography.role("label").pixelSize
                font.weight: sel.theme.fontWeightMedium
                elide: Text.ElideRight
                Behavior on color { ColorAnimation { duration: sel.theme.animationFast } }
            }
            Loader {
                active: sel.theme.drawnGlyphs && !sel.isButton && sel.showChevron && sel.enabled
                visible: active
                Layout.alignment: Qt.AlignVCenter
                sourceComponent: AppChevron {
                    color: dropdown.visible ? sel.accent : sel.textSecondary
                }
            }
            Text {
                visible: !sel.theme.drawnGlyphs && !sel.isButton && sel.showChevron && sel.enabled
                text: dropdown.visible ? "⌃" : "⌄"
                color: dropdown.visible ? sel.accent : sel.textSecondary
                font.pixelSize: 13
                Behavior on color { ColorAnimation { duration: sel.theme.animationFast } }

                // Add a subtle rotation instead of snapping character
                rotation: dropdown.visible ? 180 : 0
                Behavior on rotation { NumberAnimation { duration: sel.theme.animationNormal; easing: Motion.curve("curves.move") } }
            }
            Text {
                visible: sel.isButton && sel.showButtonIcon && sel.enabled
                text: "\uf03e" // Icon font usually
                font.family: "JetBrainsMono Nerd Font"
                color: btnArea.containsMouse ? sel.accent : sel.textSecondary
                font.pixelSize: 13
                Behavior on color { ColorAnimation { duration: sel.theme.animationFast } }
            }
        }

        MouseArea {
            id: btnArea
            objectName: "selectButtonMouseArea"
            anchors.fill: parent
            enabled: sel.enabled
            hoverEnabled: sel.enabled
            cursorShape: sel.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: {
                if (sel.isButton) sel.selected(-1)
                else dropdown.visible ? dropdown.close() : dropdown.open()
            }
        }
    }

    // ── Dialog (Popup) ────────────────────────────────────────────────────
    Popup {
        id: dropdown
        y: sel.popupDirection === "up" ? -(sel.listH + 6) : sel.height + 6
        width: Math.max(sel.width, 160)
        height: sel.listH
        padding: sel.popupPad
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        // Keeps the list inside the window when the button sits at an edge.
        margins: sel.theme.spacingSmall
        visible: false
        enabled: sel.enabled && !sel.isButton

        // Anchor the popup scaling based on direction
        transformOrigin: sel.popupDirection === "up" ? Item.Bottom : Item.Top

        background: Rectangle {
            id: popupBgRect
            radius: sel.theme.cornerRadiusLarge
            color: sel.popupBg
            border.width: 1
            border.color: sel.popupBorder

            AppEdgeHighlight {
                theme: sel.theme
                anchors { left: parent.left; right: parent.right; top: parent.top }
                radius: parent.radius
            }

            // Drop shadow directly attached using layer if MultiEffect isn't globally available here
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: sel.popupShadow
                shadowBlur: 1.5
                shadowHorizontalOffset: 0
                shadowVerticalOffset: 6
            }
        }

        // Extremely snappy/premium enter transition
        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: sel.theme.animationNormal; easing: Motion.curve("curves.standard") }
                NumberAnimation { property: "scale"; from: 0.97; to: 1.0; duration: sel.theme.animationNormal; easing: Motion.curve("curves.enter") }
                NumberAnimation { property: "y"; from: sel.popupDirection === "up" ? -(sel.listH + 1) : sel.height - 5; to: sel.popupDirection === "up" ? -(sel.listH + 6) : sel.height + 6; duration: sel.theme.animationSlow; easing: Motion.curve("curves.standard") }
            }
        }
        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1; to: 0; duration: sel.theme.animationFast; easing: Motion.curve("curves.exit") }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.95; duration: sel.theme.animationFast; easing: Motion.curve("curves.exit") }
                NumberAnimation { property: "y"; from: sel.popupDirection === "up" ? -(sel.listH + 6) : sel.height + 6; to: sel.popupDirection === "up" ? -(sel.listH + 2) : sel.height + 2; duration: sel.theme.animationFast; easing: Motion.curve("curves.exit") }
            }
        }

        contentItem: ListView {
            id: listView
            clip: true
            model: sel.options
            spacing: sel.theme.spacingMicro
            boundsBehavior: Flickable.StopAtBounds
            onVisibleChanged: if (visible && sel.selectedIndex >= 0) positionViewAtIndex(sel.selectedIndex, ListView.Contain)

            ScrollBar.vertical: ScrollBar {
                policy: sel.options.length > sel.maxVisible ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }

            delegate: Rectangle {
                id: menuRow
                readonly property bool active: sel.selectedIndex === index
                readonly property bool polished: sel.theme.polished
                // Accent-filled hover (dense) inverts the row's ink.
                readonly property bool inverted: sel.theme.menuHoverAccent && (rowArea.containsMouse || rowArea.pressed)
                readonly property color ink: inverted ? sel.theme.accentForeground
                    : active && !polished ? sel.accent : sel.textPrimary
                width: listView.width
                height: sel.itemH
                radius: sel.theme.pillControls ? height / 2 : sel.theme.cornerRadiusSmall
                color: {
                    if (!polished)
                        return rowArea.pressed
                            ? Qt.rgba(sel.accent.r, sel.accent.g, sel.accent.b, 0.25)
                            : (active ? Qt.rgba(sel.accent.r, sel.accent.g, sel.accent.b, 0.15)
                                      : (rowArea.containsMouse ? sel.popupHoverBg : "transparent"))
                    if (inverted)
                        return sel.accent
                    if (rowArea.pressed)
                        return Qt.rgba(sel.accent.r, sel.accent.g, sel.accent.b, 0.22)
                    if (rowArea.containsMouse || (sel.theme.vQuiet || sel.theme.vSoft) && active)
                        return sel.theme.vQuiet || sel.theme.vSoft ? sel.popupHoverBg
                            : Qt.rgba(sel.accent.r, sel.accent.g, sel.accent.b, 0.14)
                    return "transparent"
                }

                // Menu rows highlight instantly, as on macOS.

                RowLayout {
                    anchors { fill: parent; leftMargin: polished && sel.theme.menuCheckLeading ? sel.theme.spacing : sel.theme.spacingMedium; rightMargin: sel.theme.spacingMedium }
                    spacing: polished ? sel.theme.spacingSmall : 5
                    // Leading check column (macOS menus); keeps labels aligned.
                    Item {
                        visible: polished && sel.theme.menuCheckLeading
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 10
                        Loader {
                            anchors.centerIn: parent
                            active: polished && sel.theme.menuCheckLeading && menuRow.active
                            sourceComponent: AppCheckGlyph { color: menuRow.ink }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData
                        color: menuRow.ink
                        font.family: sel.theme.typography.role("label").family
                        font.pixelSize: sel.theme.typography.role("label").pixelSize
                        font.weight: active && !polished ? sel.theme.fontWeightDemiBold : sel.theme.fontWeightMedium
                        Behavior on color { enabled: !menuRow.polished; ColorAnimation { duration: sel.theme.animationFast } }
                    }
                    Loader {
                        active: polished && !sel.theme.menuCheckLeading && menuRow.active
                        visible: active
                        sourceComponent: AppCheckGlyph { color: sel.accent }
                    }
                    Text {
                        visible: active && !polished
                        text: "✓"
                        color: sel.accent
                        font.pixelSize: sel.theme.typography.role("label").pixelSize
                        font.weight: sel.theme.fontWeightBold
                    }
                }

                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { sel.selected(index); dropdown.close() }
                }
            }
        }
    }
}
