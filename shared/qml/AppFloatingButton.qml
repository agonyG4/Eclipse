import QtQuick
Rectangle {
    id: root

    property var theme: AppThemeDefault

    property string label: ""
    property string text: label
    property string iconSource: ""
    property string iconText: ""
    property string iconFontFamily: root.theme.iconFontFamily
    property bool primary: false
    property bool danger: false
    property string accessibleName: ""
    property int fontPixelSize: root.theme.typography.role("label").pixelSize
    property int iconSize: 16
    property int controlWidth: 0
    property int controlHeight: 36
    property int minWidth: 36
    property int horizontalPadding: text === "" ? 0 : root.theme.spacingLarge
    property int contentSpacing: root.theme.spacingSmall
    property color accentColor: danger ? root.theme.errorColor : root.theme.accent
    property color foregroundColor: primary ? root.theme.accentForeground : root.theme.textPrimary
    property color mutedForegroundColor: root.theme.textSecondary

    readonly property bool hovered: hoverArea.hovered
    readonly property bool pressed: pressArea.pressed
    readonly property bool isLight: root.theme.themeMode === 1
    readonly property color subtleBg: root.theme.controlSubtleFill
    readonly property color hoverBg: root.theme.controlHoverFill
    readonly property color pressedBg: root.theme.controlPressedFill

    signal clicked()

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: accessibleName.length > 0 ? accessibleName : root.text
    Accessible.onPressAction: if (root.enabled) root.clicked()

    Keys.onPressed: event => {
        if (root.enabled && (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                             || event.key === Qt.Key_Enter)) {
            event.accepted = true
            if (!event.isAutoRepeat)
                root.clicked()
        }
    }

    implicitWidth: controlWidth > 0 ? controlWidth : (text === "" ? implicitHeight : Math.max(minWidth, labelRow.implicitWidth + horizontalPadding * 2))
    implicitHeight: controlHeight
    radius: height / 2
    opacity: enabled ? 1 : root.theme.opacityDisabled
    color: {
        if (!enabled)
            return subtleBg
        if (primary)
            return pressed ? Qt.darker(accentColor, 1.12) : accentColor
        return pressed ? pressedBg : (hovered ? hoverBg : root.theme.cardBg)
    }
    border.width: 1
    border.color: primary ? Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.55) : root.theme.cardBorder
    scale: enabled && pressed ? 0.97 : 1.0

    Behavior on color { ColorAnimation { duration: root.theme.animationQuick; easing: Motion.curve("curves.standard") } }
    Behavior on border.color { ColorAnimation { duration: root.theme.animationQuick; easing: Motion.curve("curves.standard") } }
    Behavior on scale { NumberAnimation { duration: root.theme.animationQuick; easing: Motion.curve("curves.standard") } }

    HoverHandler { id: hoverArea; enabled: root.enabled }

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
            color: root.enabled
                ? (root.primary ? root.foregroundColor : (root.text === "" ? root.mutedForegroundColor : root.foregroundColor))
                : root.theme.textTertiary
            font.family: root.iconFontFamily
            font.pixelSize: root.iconSize
            font.weight: root.theme.fontWeightMedium
            verticalAlignment: Text.AlignVCenter
        }

        Text {
            visible: root.text !== ""
            text: root.text
            color: root.enabled ? root.foregroundColor : root.theme.textTertiary
            font.family: root.theme.fontFamily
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
