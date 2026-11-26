import QtQuick
import Astrea.Shared as MotionShared
import ".." as Components

Rectangle {
    id: root

    property string label: ""
    property string text: label
    property string iconSource: ""
    property string iconText: ""
    property string iconFontFamily: Components.Theme.iconFontFamily
    property bool primary: false
    property bool danger: false
    property string accessibleName: ""
    property int fontPixelSize: Components.Theme.typography.role("label").pixelSize
    property int iconSize: 16
    property int controlWidth: 0
    property int controlHeight: 34
    property int minWidth: 44
    property int horizontalPadding: Components.Theme.spacingLarge
    property int contentSpacing: Components.Theme.spacingSmall
    property color accentColor: danger ? Components.Theme.errorColor : Components.Theme.accent
    property color foregroundColor: primary ? Components.Theme.accentForeground : Components.Theme.textPrimary

    readonly property bool hovered: hoverArea.hovered
    readonly property bool pressed: pressArea.pressed

    signal clicked()

    focus: enabled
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
    implicitHeight: Math.max(controlHeight, Math.ceil(fontPixelSize * Components.Theme.typography.role("label").lineHeight) + 16)
    radius: height / 2
    opacity: enabled ? 1 : Components.Theme.opacityDisabled
    color: {
        if (!enabled)
            return Components.Theme.controlSubtleFill
        if (primary)
            return accentColor
        return hovered ? Components.Theme.controlHoverFill : Components.Theme.cardBg
    }
    border.width: 1
    border.color: primary ? Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.55) : Components.Theme.cardBorder

    Behavior on color { ColorAnimation { duration: Components.Theme.animationQuick; easing: MotionShared.Motion.curve("curves.standard") } }
    Behavior on border.color { ColorAnimation { duration: Components.Theme.animationQuick; easing: MotionShared.Motion.curve("curves.standard") } }

    HoverHandler { id: hoverArea; enabled: root.enabled }

    PressTint {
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
            opacity: root.enabled ? 1 : Components.Theme.opacityMuted
        }

        Text {
            visible: root.iconText !== "" && root.iconSource === ""
            text: root.iconText
            color: root.enabled ? root.foregroundColor : Components.Theme.textTertiary
            font.family: root.iconFontFamily
            font.pixelSize: root.iconSize
            font.weight: Components.Theme.fontWeightMedium
            verticalAlignment: Text.AlignVCenter
        }

        Text {
            visible: root.text !== ""
            text: root.text
            color: root.enabled ? root.foregroundColor : Components.Theme.textTertiary
            font.family: Components.Theme.typography.role("label").family
            font.letterSpacing: Components.Theme.typography.role("label").letterSpacing
            font.pixelSize: root.fontPixelSize
            font.weight: Components.Theme.fontWeightMedium
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
    }

    MouseArea {
        id: pressArea
        anchors.fill: parent
        enabled: root.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
