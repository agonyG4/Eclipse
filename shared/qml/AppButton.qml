import QtQuick

Rectangle {
    id: root

    property var theme: AppThemeDefault

    property string label: ""
    property string text: label
    property int textFormat: Text.AutoText
    property string iconSource: ""
    property string iconText: ""
    property string iconFontFamily: root.theme.iconFontFamily
    property bool primary: false
    property bool danger: false
    property bool flat: false
    property int fontPixelSize: root.theme.typography.role("label").pixelSize
    property int iconSize: 16
    property int controlWidth: 0
    property int controlHeight: root.theme.controlHeight
    property int minWidth: 36
    property int horizontalPadding: root.theme.spacingMedium
    property int contentSpacing: root.theme.spacingSmall
    property color accentColor: danger ? root.theme.errorColor : root.theme.accent
    property color foregroundColor: primary ? root.theme.accentForeground : root.theme.textPrimary
    property color mutedForegroundColor: root.theme.textSecondary

    readonly property bool hovered: hoverArea.hovered
    readonly property bool pressed: pressArea.pressed
    readonly property bool isLight: root.theme.themeMode === 1
    readonly property color subtleBg: root.theme.controlSubtleFill
    readonly property color flatHoverBg: root.theme.flatHoverFill
    readonly property color flatPressedBg: root.theme.flatPressedFill
    readonly property color hoverBg: root.theme.controlHoverFill
    readonly property color pressedBg: root.theme.controlPressedFill

    readonly property real iconContentWidth: iconText !== "" || iconSource !== ""
        ? iconSize + labelRow.spacing : 0

    signal clicked()

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: root.text
    Accessible.onPressAction: if (root.enabled) root.clicked()

    Keys.onPressed: event => {
        if (root.enabled && (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                             || event.key === Qt.Key_Enter)) {
            event.accepted = true
            if (!event.isAutoRepeat)
                root.clicked()
        }
    }

    implicitWidth: controlWidth > 0 ? controlWidth : Math.max(minWidth,
        (text !== "" ? labelText.implicitWidth : 0) + iconContentWidth + horizontalPadding * 2)
    implicitHeight: Math.max(controlHeight, labelRow.implicitHeight + root.theme.spacingMedium)
    radius: root.theme.pillControls ? height / 2 : root.theme.controlRadius
    scale: root.pressed && root.enabled ? root.theme.pressScale : 1
    Behavior on scale { enabled: root.theme.pressScale < 1; NumberAnimation { duration: root.theme.animationQuick; easing.type: Easing.OutCubic } }
    gradient: root.primary && root.enabled && root.theme.primaryGradient ? primaryGradient : null
    opacity: enabled ? 1 : root.theme.opacityDisabled
    color: {
        if (!enabled)
            return subtleBg
        if (primary)
            return accentColor
        if (flat)
            return hovered ? flatHoverBg : "transparent"
        return hovered ? hoverBg : root.theme.buttonFill
    }
    border.width: flat || (primary && root.theme.polished) ? 0 : 1
    border.color: primary ? Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.55) : root.theme.buttonBorder

    Gradient {
        id: primaryGradient
        GradientStop { position: 0; color: Qt.lighter(root.accentColor, root.hovered ? 1.16 : 1.10) }
        GradientStop { position: 1; color: root.hovered ? Qt.lighter(root.accentColor, 1.05) : root.accentColor }
    }

    AppEdgeHighlight {
        theme: root.theme
        anchors { left: parent.left; right: parent.right; top: parent.top }
        radius: root.radius
        color: root.flat || !root.enabled ? "transparent"
            : root.primary ? root.theme.edgeHighlightOnAccent : root.theme.edgeHighlight
    }

    Behavior on color { ColorAnimation { duration: root.theme.animationQuick; easing: Motion.curve("curves.standard") } }
    Behavior on border.color { ColorAnimation { duration: root.theme.animationQuick; easing: Motion.curve("curves.standard") } }

    HoverHandler { id: hoverArea; enabled: root.enabled }

    AppPressTint {
        theme: root.theme
        anchors.fill: parent
        radius: root.radius
        pressed: root.enabled && root.pressed
        onAccent: root.primary
    }

    Row {
        id: labelRow
        anchors.centerIn: parent
        spacing: (root.text !== "" && (root.iconText !== "" || root.iconSource !== "")) ? root.contentSpacing : 0

        Image {
            visible: root.iconSource !== ""
            source: root.iconSource
            width: root.iconSize
            height: root.iconSize
            sourceSize: Qt.size(width, height)
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
            opacity: root.enabled ? 1 : root.theme.opacityMuted
        }

        Text {
            visible: root.iconText !== "" && root.iconSource === ""
            text: root.iconText
            color: root.enabled ? (root.primary ? root.foregroundColor : root.mutedForegroundColor) : root.theme.textTertiary
            font.family: root.iconFontFamily
            font.pixelSize: root.iconSize
            font.weight: root.theme.fontWeightMedium
            verticalAlignment: Text.AlignVCenter
        }

        Text {
            id: labelText
            visible: root.text !== ""
            width: Math.min(implicitWidth, Math.max(0,
                root.width - root.iconContentWidth - root.horizontalPadding * 2))
            text: root.text
            textFormat: root.textFormat
            color: root.enabled ? root.foregroundColor : root.theme.textTertiary
            font.family: root.theme.typography.role("label").family
            font.letterSpacing: root.theme.typography.role("label").letterSpacing
            font.pixelSize: root.fontPixelSize
            font.weight: root.theme.fontWeightMedium
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
    }

    AppFocusRing {
        theme: root.theme
        active: root.activeFocus
        controlRadius: root.radius
    }

    MouseArea {
        id: pressArea
        anchors.fill: parent
        enabled: root.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
