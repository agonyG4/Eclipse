import QtQuick
import QtQuick.Layouts
import QtQuick.Effects

Item {
    id: root

    height: theme.navRowHeight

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
    readonly property color iconTint: !classic ? (solidSelection ? accentForeground
            : selected || hma.containsMouse ? activeForeground : idleForeground)
        : selected ? accentForeground : activeForeground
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
    readonly property string navStyle: root.theme.navStyle
    readonly property bool classic: navStyle === "classic"
    readonly property bool solidSelection: selected && navStyle === "solid"
    readonly property bool hasTile: root.theme.navTileSize > 0
    readonly property bool isLight: root.theme.themeMode === 1
    readonly property color idleForeground: isLight ? root.theme.textSecondary : Qt.rgba(1, 1, 1, 0.78)
    readonly property color accentForeground: root.theme.accentForeground
    readonly property color activeForeground: root.theme.textPrimary
    // ── Fundo ─────────────────────────────────────────────────────────────
    Rectangle {
        id: bgRect
        anchors { fill: parent; leftMargin: 8; rightMargin: 8; topMargin: root.classic ? 0 : 1; bottomMargin: root.classic ? 0 : 1 }
        radius: root.theme.navRadius
        color: {
            if (!root.selected)
                return hma.containsMouse ? root.theme.rowHoverFill : "transparent"
            switch (root.navStyle) {
            case "pill": return Qt.rgba(root.accent.r, root.accent.g, root.accent.b, root.isLight ? 0.13 : 0.17)
            case "plain":
            case "bar": return root.isLight ? Qt.rgba(0, 0, 0, 0.065) : Qt.rgba(1, 1, 1, 0.075)
            case "solid": return root.accent
            default: return root.theme.selectedFill
            }
        }
        border.width: root.classic && (root.selected || hma.containsMouse) ? 1 : 0
        border.color: root.selected ? root.theme.selectedBorder : root.theme.hairline

        Behavior on color { ColorAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") } }
        Behavior on border.color { ColorAnimation { duration: root.theme.animationFast; easing: Motion.curve("curves.standard") } }

        AppEdgeHighlight {
            theme: root.theme
            anchors { left: parent.left; right: parent.right; top: parent.top }
            radius: parent.radius
            color: root.selected ? root.theme.edgeHighlight : "transparent"
        }

        // Subtle left indicator for selected state
        Rectangle {
            visible: root.classic || root.navStyle === "bar"
            anchors { left: parent.left; leftMargin: root.classic ? 0 : 3; verticalCenter: parent.verticalCenter }
            width: root.classic ? 3 : 2.5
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
        anchors { fill: parent; leftMargin: root.hasTile ? 16 : 18; rightMargin: 12 }
        spacing: root.hasTile ? 12 : 10

        Rectangle {
            readonly property real size: root.hasTile ? root.theme.navTileSize : 18
            width: size
            height: size
            radius: root.classic ? 8 : Math.round(size * 0.3)
            color: !root.hasTile ? "transparent"
                : root.classic && root.selected ? root.accent
                : root.solidSelection ? Qt.rgba(1, 1, 1, 0.2)
                : (hma.containsMouse ? (root.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.1)) : (root.isLight ? Qt.rgba(0, 0, 0, 0.04) : Qt.rgba(1, 1, 1, 0.05)))
            gradient: root.hasTile && root.theme.navTileGradient && !root.solidSelection ? tileGradient : null

            Gradient {
                id: tileGradient
                GradientStop { position: 0; color: root.isLight ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(1, 1, 1, root.selected ? 0.16 : 0.11) }
                GradientStop { position: 1; color: root.isLight ? Qt.rgba(0.93, 0.935, 0.95, 0.95) : Qt.rgba(1, 1, 1, root.selected ? 0.08 : 0.045) }
            }
            Behavior on color { ColorAnimation { duration: root.theme.animationNormal; easing: Motion.curve("curves.standard") } }

            // Adds a gentle inner shadow / highlight effect overlay
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: "transparent"
                visible: root.hasTile
                border.width: 1
                border.color: root.isLight ? Qt.rgba(0, 0, 0, root.selected ? 0.08 : 0.05) : Qt.rgba(1, 1, 1, root.selected ? 0.2 : 0.08)
            }

            Text {
                anchors.centerIn: parent
                text:           root.sym
                color:          root.classic ? (root.selected ? root.accentForeground : (hma.containsMouse ? root.activeForeground : root.idleForeground))
                    : root.iconTint
                font.pixelSize: root.hasTile ? 18 : 16
                font.family: root.symFontFamily
                visible:        !root.customIcon
                Behavior on color { ColorAnimation { duration: root.theme.animationFast } }

                // Active glow for the icon
                layer.enabled: root.classic && root.selected && visible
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
                width: root.hasTile || root.classic ? 18 : 17
                height: width
                active: root.customIcon
                visible: root.customIcon
                sourceComponent: root.iconComponent
            }
        }

        Text {
            objectName: "navigationLabel"
            text:        root.label
            color:       root.solidSelection ? root.accentForeground
                : root.selected || hma.containsMouse ? root.activeForeground : root.idleForeground
            font: {
                const f = root.theme.typography.font("label")
                if (!root.classic && root.selected)
                    f.weight = Font.Medium
                return f
            }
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
