import QtQuick
import QtQuick.Controls as QQC2
QQC2.Slider {
    id: root

    property var theme: AppThemeDefault

    implicitWidth: 216 + (showValueLabel ? valueLabelWidth + valueLabelGap : 0)
    implicitHeight: 32
    clip: false

    // The presentation can hide the endpoint glyphs without changing the
    // inherited Slider interaction contract.
    property bool showEndpointGlyphs: true
    property bool detentEnabled: false
    property real detentValue: 0
    property real detentSnapDistancePx: 8
    property real detentReleaseDistancePx: 14
    property string valueText: ""
    property bool showValueTooltip: true
    // Shows valueText beside the track, like the percentages on the Audio page.
    property bool showValueLabel: false
    property real valueLabelWidth: 56
    readonly property real valueLabelGap: 10
    property bool modelValueEnabled: false
    property real modelValue: value

    signal valueEdited(real value)

    property bool detentLatched: false
    property real pulseScale: 1.0
    property int pulseSerial: 0

    leftPadding: showEndpointGlyphs
        ? endpointSize + endpointGap - thumbWidth / 2
        : 0
    rightPadding: showValueLabel ? valueLabelWidth + valueLabelGap : leftPadding

    readonly property real trackHeight: root.theme.sliderTrackHeight
    readonly property real thumbWidth: root.theme.sliderThumbWidth
    readonly property real thumbHeight: root.theme.sliderThumbHeight
    readonly property real endpointSize: 18
    readonly property real endpointGap: 13
    readonly property real handleTravel: Math.max(0, availableWidth - thumbWidth)
    readonly property real trackStart: leftPadding + thumbWidth / 2
    readonly property real trackEnd: trackStart + handleTravel
    readonly property real trackWidth: Math.max(0, trackEnd - trackStart)
    readonly property real detentPosition: to === from
        ? 0
        : Math.max(0, Math.min(1, (detentValue - from) / (to - from)))
    readonly property real detentVisualPosition: mirrored ? 1 - detentPosition : detentPosition
    readonly property real effectiveVisualPosition: detentLatched
        ? detentVisualPosition
        : visualPosition
    readonly property real displayedValue: detentLatched ? detentValue : value
    readonly property color neutralTrackColor: Qt.rgba(
        root.theme.textTertiary.r,
        root.theme.textTertiary.g,
        root.theme.textTertiary.b,
        root.theme.isLight ? 0.28 : 0.36)
    readonly property color thumbSurface: root.theme.isLight
        ? Qt.rgba(1, 1, 1, 0.98)
        : Qt.rgba(
            root.theme.textPrimary.r,
            root.theme.textPrimary.g,
            root.theme.textPrimary.b,
            0.98)
    readonly property color thumbBorder: Qt.rgba(
        root.theme.textPrimary.r,
        root.theme.textPrimary.g,
        root.theme.textPrimary.b,
        root.theme.isLight ? 0.18 : 0.28)
    readonly property color thumbShadow: Qt.rgba(0, 0, 0, root.theme.isLight ? 0.18 : 0.46)
    readonly property color endpointColor: root.theme.isLight
        ? root.theme.textSecondary
        : root.theme.textTertiary

    property bool tooltipVisible: false
    property bool keyboardEditPending: false

    function syncNativeValueFromModel() {
        if (!root.modelValueEnabled || root.pressed || root.keyboardEditPending)
            return

        const difference = root.value - root.modelValue
        if (difference >= -0.000001 && difference <= 0.000001)
            return

        root.value = root.modelValue
    }

    function handleNativeMove() {
        if (!root.detentEnabled || !root.pressed || root.keyboardEditPending) {
            root.detentLatched = false
            root.valueEdited(root.value)
            return
        }

        const distance = Math.abs(root.visualPosition - root.detentVisualPosition)
            * root.handleTravel
        const threshold = root.detentLatched
            ? root.detentReleaseDistancePx
            : root.detentSnapDistancePx
        if (distance <= threshold) {
            if (!root.detentLatched) {
                root.detentLatched = true
                root.pulseSerial += 1
            }
            root.valueEdited(root.detentValue)
            return
        }

        root.detentLatched = false
        root.valueEdited(root.value)
    }

    onMoved: root.handleNativeMove()
    onModelValueChanged: root.syncNativeValueFromModel()
    onModelValueEnabledChanged: {
        if (modelValueEnabled)
            root.syncNativeValueFromModel()
        else
            detentLatched = false
    }
    onDetentEnabledChanged: if (!detentEnabled) detentLatched = false
    onPressedChanged: {
        if (pressed) {
            hoverTooltipTimer.stop()
            tooltipVisible = showValueTooltip && valueText !== ""
        } else {
            hoverTooltipTimer.stop()
            tooltipVisible = false
        }
        if (!pressed) {
            detentLatched = false
            root.syncNativeValueFromModel()
        }
    }
    onHoveredChanged: {
        if (!hovered) {
            hoverTooltipTimer.stop()
            tooltipVisible = false
        } else if (!pressed && showValueTooltip) {
            hoverTooltipTimer.restart()
        }
    }
    onShowValueTooltipChanged: {
        if (!showValueTooltip) {
            hoverTooltipTimer.stop()
            tooltipVisible = false
        }
    }
    onEnabledChanged: {
        if (!enabled) {
            hoverTooltipTimer.stop()
            tooltipVisible = false
            detentLatched = false
        }
    }
    onValueTextChanged: if (valueText === "") tooltipVisible = false

    Keys.priority: Keys.BeforeItem
    Keys.onPressed: function(event) {
        const keyboardKey = event.key === Qt.Key_Left || event.key === Qt.Key_Right
            || event.key === Qt.Key_Up || event.key === Qt.Key_Down
            || event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown
            || event.key === Qt.Key_Home || event.key === Qt.Key_End
        if (keyboardKey) {
            root.keyboardEditPending = true
            keyboardEditReset.restart()
        }
        event.accepted = false
    }

    Timer {
        id: keyboardEditReset
        interval: 0
        repeat: false
        onTriggered: {
            root.keyboardEditPending = false
            root.syncNativeValueFromModel()
        }
    }

    Timer {
        id: hoverTooltipTimer
        interval: 350
        repeat: false
        onTriggered: if (root.showValueTooltip && root.enabled && root.hovered
                         && !root.pressed && root.valueText !== "")
                         root.tooltipVisible = true
    }

    SequentialAnimation {
        id: pulseAnimation
        NumberAnimation {
            target: root
            property: "pulseScale"
            to: 1.06
            duration: Motion.duration("settings.slider.ms50Linear")
            easing: Motion.curve("curves.standard")
        }
        NumberAnimation {
            target: root
            property: "pulseScale"
            to: 1.0
            duration: Motion.duration("settings.slider.ms70InOutCubic"); easing: Motion.curve("settings.slider.ms70InOutCubic")
        }
    }

    onPulseSerialChanged: pulseAnimation.restart()

    background: Item {
        implicitWidth: root.implicitWidth
        implicitHeight: root.trackHeight

        Item {
            visible: root.showEndpointGlyphs
            width: root.endpointSize
            height: root.endpointSize
            x: 0
            y: (root.height - height) / 2
            opacity: root.enabled ? 1 : root.theme.opacityDisabled

            Rectangle {
                width: 8
                height: 12
                radius: 3
                anchors.centerIn: parent
                color: root.endpointColor
                opacity: 0.8
            }
            Rectangle {
                width: 4
                height: 8
                radius: 2
                anchors.centerIn: parent
                color: root.theme.cardBg
                opacity: 0.45
            }
        }

        Item {
            visible: root.showEndpointGlyphs
            width: root.endpointSize
            height: root.endpointSize
            x: root.width - width
            y: (root.height - height) / 2
            opacity: root.enabled ? 1 : root.theme.opacityDisabled

            Rectangle {
                width: 14
                height: 12
                radius: 3
                anchors.centerIn: parent
                color: root.endpointColor
                opacity: 0.8
            }
            Rectangle {
                width: 10
                height: 8
                radius: 2
                anchors.centerIn: parent
                color: root.theme.cardBg
                opacity: 0.45
            }
        }

        Text {
            visible: root.showValueLabel
            x: root.width - width
            width: root.valueLabelWidth
            height: root.height
            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignVCenter
            text: root.valueText
            color: root.theme.textPrimary
            opacity: root.enabled ? 1 : root.theme.opacityMuted
            font.family: root.theme.typography.role("body").family
            font.pixelSize: root.theme.typography.role("body").pixelSize
            lineHeight: root.theme.typography.role("body").lineHeight
            lineHeightMode: Text.ProportionalHeight
            font.letterSpacing: root.theme.typography.role("body").letterSpacing
            font.features: { "tnum": 1 }
            elide: Text.ElideRight
        }

        Rectangle {
            x: root.trackStart
            y: (root.height - height) / 2
            width: root.trackWidth
            height: root.trackHeight
            radius: height / 2
            color: root.neutralTrackColor
            opacity: root.enabled ? 1 : root.theme.opacityMuted

            Rectangle {
                width: root.effectiveVisualPosition * parent.width
                height: parent.height
                radius: height / 2
                color: root.theme.accent
            }

            Rectangle {
                id: detentMarker
                objectName: "sliderDefaultDetentMarker"
                visible: root.detentEnabled
                x: Math.max(0, Math.min(parent.width - width,
                                         root.detentVisualPosition * parent.width - width / 2))
                y: -2
                width: 2.5
                height: parent.height + 4
                radius: width / 2
                color: root.detentMarkerColor
                opacity: root.enabled
                    ? (root.detentLatched ? 0.88 : 0.42)
                    : root.theme.opacityMuted

                Behavior on opacity {
                    NumberAnimation {
                        duration: root.theme.animationMicro
                        easing: Motion.curve("curves.standard")
                    }
                }
            }
        }
    }

    readonly property color detentMarkerColor: root.theme.isLight
        ? root.theme.textSecondary
        : root.theme.textPrimary

    handle: Item {
        id: handleItem
        width: root.thumbWidth
        height: root.thumbHeight
        x: root.leftPadding + root.effectiveVisualPosition * (root.availableWidth - width)
        y: (root.height - height) / 2
        scale: Math.max(root.pulseScale, root.pressed
            ? root.theme.sliderThumbPressScale
            : (root.hovered ? root.theme.sliderThumbHoverScale : 1.0))
        opacity: root.enabled ? 1 : root.theme.opacityMuted

        // 0 at rest, 1 while held; drives the shadow so the thumb reads as lifted.
        property real lift: root.pressed && root.theme.polished ? 1 : 0

        // Stock keeps its single offset rectangle.
        Rectangle {
            visible: root.theme.sliderThumbShadow && !root.theme.polished
            x: 0
            y: 2
            width: parent.width
            height: parent.height
            radius: height / 2
            color: root.thumbShadow
        }

        // Polished shadow. At rest it is the macOS knob's: a crisp hairline
        // that sits one pixel low (box-shadow 0 1 1 1 at 10% black, drawn as
        // two stacked pills). Held, the iOS-style diffuse shadow (0 3 8 at
        // 15%) fades in under it, so the thumb comes forward. Plain pills
        // stand in for the blur, so there is no offscreen pass.
        Loader {
            active: root.theme.polished && root.theme.sliderThumbShadow
            sourceComponent: Item {
                readonly property real k: root.theme.isLight ? 1 : 1.8

                Repeater {
                    model: [ { spread: 1.0, alpha: 0.075 }, { spread: 1.75, alpha: 0.03 } ]
                    Rectangle {
                        required property var modelData
                        x: -modelData.spread
                        y: 1 - modelData.spread
                        width: handleItem.width + 2 * modelData.spread
                        height: handleItem.height + 2 * modelData.spread
                        radius: height / 2
                        color: Qt.rgba(0, 0, 0, modelData.alpha * parent.k)
                    }
                }

                Repeater {
                    model: 5
                    Rectangle {
                        required property int index
                        readonly property real spread: (index + 1) / 5 * 7
                        visible: handleItem.lift > 0
                        x: -spread
                        y: 3 - spread
                        width: handleItem.width + 2 * spread
                        height: handleItem.height + 2 * spread
                        radius: height / 2
                        color: Qt.rgba(0, 0, 0, 0.016 * parent.k * handleItem.lift)
                    }
                }
            }
        }

        Rectangle {
            id: handleBody
            anchors.fill: parent
            radius: height / 2
            color: root.thumbSurface
            border.width: 1
            border.color: root.theme.vQuiet && root.theme.isLight ? Qt.rgba(0, 0, 0, 0.22)
                : (root.theme.polished && root.theme.isLight ? Qt.rgba(0, 0, 0, 0.05) : root.thumbBorder)
            gradient: root.theme.vRefined || root.theme.vGlass ? thumbGradient : null
            Gradient {
                id: thumbGradient
                GradientStop { position: 0; color: root.thumbSurface }
                GradientStop { position: 1; color: Qt.darker(root.thumbSurface, root.theme.isLight ? 1.04 : 1.08) }
            }
        }

        // Grabbing settles with a small overshoot; letting go returns plainly.
        Behavior on scale {
            NumberAnimation {
                readonly property bool grab: root.pressed && root.theme.polished
                duration: grab
                    ? Motion.duration("settings.slider.ms240OutBackOvershoot1_4")
                    : root.theme.animationMicro
                easing: grab
                    ? Motion.curve("settings.slider.ms240OutBackOvershoot1_4")
                    : Motion.curve("curves.standard")
            }
        }
        Behavior on lift {
            NumberAnimation {
                duration: root.theme.animationMicro
                easing: Motion.curve("curves.standard")
            }
        }
        Behavior on opacity {
            NumberAnimation {
                duration: root.theme.animationMicro
            }
        }
    }

    Item {
        id: tooltipLayer
        visible: root.showValueTooltip && root.enabled && root.tooltipVisible
                 && root.valueText !== ""
        enabled: false
        z: 10
        width: tooltipSurface.width
        height: tooltipSurface.height
        x: root.handle.x + root.handle.width / 2 - width / 2
        y: root.handle.y - height - 6
        opacity: visible ? 1 : 0

        Rectangle {
            id: tooltipSurface
            width: tooltipLabel.implicitWidth + 16
            height: tooltipLabel.implicitHeight + 8
            radius: root.theme.controlRadius
            color: root.theme.popupBg
            border.width: 1
            border.color: root.theme.cardBorder

            Text {
                id: tooltipLabel
                anchors.centerIn: parent
                text: root.valueText
                color: root.theme.textPrimary
                font.family: root.theme.typography.role("caption").family
                font.pixelSize: root.theme.typography.role("caption").pixelSize
                lineHeight: root.theme.typography.role("caption").lineHeight
                lineHeightMode: Text.ProportionalHeight
                font.letterSpacing: root.theme.typography.role("caption").letterSpacing
                font.weight: root.theme.typography.role("caption").weight
            }
        }
    }
}
