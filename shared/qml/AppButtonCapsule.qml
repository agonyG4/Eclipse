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
    property int controlHeight: 34
    property int minWidth: 44
    property int horizontalPadding: root.theme.spacingLarge
    property int contentSpacing: root.theme.spacingSmall
    property color accentColor: danger ? root.theme.errorColor : root.theme.accent
    property color foregroundColor: primary ? root.theme.accentForeground : root.theme.textPrimary

    readonly property bool hovered: hoverArea.hovered
    readonly property bool pressed: pressArea.pressed

    signal clicked()

    // Focus arrives by Tab (or an explicit forceActiveFocus), never by merely
    // being enabled: that pulled focus out of fields as soon as a button
    // enabled, and left a stray ring on whichever capsule loaded last.
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: accessibleName.length > 0 ? accessibleName : root.text

    Keys.onSpacePressed: function(event) {
        event.accepted = true
        if (root.enabled)
            root.clicked()
    }
    Keys.onReturnPressed: function(event) {
        event.accepted = true
        if (root.enabled)
            root.clicked()
    }
    Keys.onEnterPressed: function(event) {
        event.accepted = true
        if (root.enabled)
            root.clicked()
    }

    implicitWidth: controlWidth > 0 ? controlWidth : Math.max(minWidth, labelRow.implicitWidth + horizontalPadding * 2)
    implicitHeight: Math.max(controlHeight, Math.ceil(fontPixelSize * root.theme.typography.role("label").lineHeight) + 16)
    radius: height / 2
    opacity: enabled ? 1 : root.theme.opacityDisabled
    color: {
        if (!enabled)
            return root.theme.controlSubtleFill
        if (primary)
            return accentColor
        return hovered ? root.theme.controlHoverFill : root.theme.cardBg
    }
    border.width: 1
    border.color: primary ? Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.55) : root.theme.cardBorder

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
            color: root.enabled ? root.foregroundColor : root.theme.textTertiary
            font.family: root.iconFontFamily
            font.pixelSize: root.iconSize
            font.weight: root.theme.fontWeightMedium
            verticalAlignment: Text.AlignVCenter
        }

        Text {
            visible: root.text !== ""
            text: root.text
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
