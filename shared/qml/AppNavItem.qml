import QtQuick
import QtQuick.Layouts
import QtQuick.Effects

Item {
    id: root

    height: 40

    property var theme: AppThemeDefault

    required property string label
    property string sym: ""
    // Font the `sym` glyph is drawn with (an icon font).
    property string symFontFamily: ""
    property string iconSource: ""
    // Replaces the glyph with `iconComponent` (the app's own icon item). It
    // defaults to true when an iconSource is given.
    property bool customIcon: iconSource !== ""
    property Component iconComponent: defaultIcon
    // Tint the icon component should use.
    readonly property color iconTint: selected ? accentForeground : activeForeground
    // A small accent dot at the row's end, e.g. "this item is in use".
    property bool indicator: false
    // iconKey is retained for compatibility with existing callers; composed
    // navigation supplies the resolved source instead.
    property string iconKey: ""
    required property bool   selected
    signal clicked()

    Component {
        id: defaultIcon
        Image {
            source: root.iconSource
            sourceSize: Qt.size(36, 36)
            fillMode: Image.PreserveAspectFit
            smooth: true
        }
    }

    readonly property color accent: root.theme.accent
    readonly property bool isLight: root.theme.themeMode === 1
    readonly property color idleForeground: isLight ? root.theme.textSecondary : Qt.rgba(1, 1, 1, 0.78)
    readonly property color accentForeground: root.theme.accentForeground
    readonly property color activeForeground: root.theme.textPrimary
    // ── Fundo ─────────────────────────────────────────────────────────────
    Rectangle {
        id: bgRect
        anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
        radius: 8
        color: root.selected
            ? root.theme.selectedFill
            : hma.containsMouse ? root.theme.rowHoverFill : "transparent"
        border.width: root.selected || hma.containsMouse ? 1 : 0
        border.color: root.selected ? root.theme.selectedBorder : root.theme.hairline

        Behavior on color { ColorAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") } }
        Behavior on border.color { ColorAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") } }

        // Subtle left indicator for selected state
        Rectangle {
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            width: 3
            height: root.selected ? parent.height * 0.5 : 0
            radius: 1.5
            color: root.accent
            opacity: root.selected ? 1.0 : 0.0
            Behavior on height { NumberAnimation { duration: root.theme.animationSlow; easing: Motion.curve("curves.enter") } }
            Behavior on opacity { NumberAnimation { duration: root.theme.animationNormal } }
        }
    }

    // ── Conteúdo ──────────────────────────────────────────────────────────
    RowLayout {
        anchors { fill: parent; leftMargin: 16; rightMargin: 12 }
        spacing: 12

        Rectangle {
            width: 28
            height: 28
            radius: 8
            color: root.selected ? root.accent : (hma.containsMouse ? (root.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.1)) : (root.isLight ? Qt.rgba(0, 0, 0, 0.04) : Qt.rgba(1, 1, 1, 0.05)))
            Behavior on color { ColorAnimation { duration: root.theme.animationNormal; easing: Motion.curve("curves.standard") } }

            // Adds a gentle inner shadow / highlight effect overlay
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: "transparent"
                border.width: 1
                border.color: root.isLight ? Qt.rgba(0, 0, 0, root.selected ? 0.08 : 0.05) : Qt.rgba(1, 1, 1, root.selected ? 0.2 : 0.08)
            }

            Text {
                anchors.centerIn: parent
                text:           root.sym
                color:          root.selected ? root.accentForeground : (hma.containsMouse ? root.activeForeground : root.idleForeground)
                font.pixelSize: 18
                font.family: root.symFontFamily
                visible:        !root.customIcon
                Behavior on color { ColorAnimation { duration: root.theme.animationFast } }

                // Active glow for the icon
                layer.enabled: root.selected && visible
                layer.effect: MultiEffect {
                    shadowEnabled: true
                    shadowColor: root.accent
                    shadowBlur: 0.8
                    shadowHorizontalOffset: 0
                    shadowVerticalOffset: 0
                }
            }

            Loader {
                id: navIcon
                anchors.centerIn: parent
                width: 18
                height: 18
                active: root.customIcon
                visible: root.customIcon
                sourceComponent: root.iconComponent
            }
        }

        Text {
            objectName: "navigationLabel"
            text:        root.label
            color:       root.selected ? root.activeForeground : (hma.containsMouse ? root.activeForeground : root.idleForeground)
            font: root.theme.typography.font("label")
            lineHeight: root.theme.typography.role("label").lineHeight
            lineHeightMode: Text.ProportionalHeight
            elide:       Text.ElideRight
            Layout.fillWidth: true
            Layout.rightMargin: root.indicator ? 12 : 0
            Behavior on color { ColorAnimation { duration: root.theme.animationFast } }
        }
    }

    Rectangle {
        id: indicatorDot
        objectName: "navigationIndicator"
        anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
        width: 6
        height: 6
        radius: 3
        color: root.accent
        opacity: root.indicator ? 0.9 : 0
        scale: root.indicator ? 1 : 0.2
        Behavior on opacity { NumberAnimation { duration: Motion.duration("shared.appNavItem.ms180Linear"); easing: Motion.curve("shared.appNavItem.ms180Linear") } }
        Behavior on scale { NumberAnimation { duration: Motion.duration("shared.appNavItem.ms260OutBack"); easing: Motion.curve("shared.appNavItem.ms260OutBack") } }
    }

    // ── Interação ─────────────────────────────────────────────────────────
    MouseArea {
        id: hma
        anchors.fill: parent
        hoverEnabled: true
        enabled:      root.enabled
        cursorShape:  root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked:    root.clicked()
    }
}
