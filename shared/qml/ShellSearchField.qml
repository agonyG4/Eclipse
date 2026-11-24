import QtQuick
import QtQuick.Controls.Basic as Basic
import Qt5Compat.GraphicalEffects as Legacy

Basic.TextField {
    id: root

    property ShellMaterialTheme material: ownMaterial

    ShellMaterialTheme { id: ownMaterial; typographySurface: "spotlight" }

    implicitWidth: 340
    implicitHeight: 42
    leftPadding: 44
    rightPadding: 14
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    renderType: TextInput.NativeRendering
    font: material.typography.font("body")
    color: material.textMain
    placeholderTextColor: material.textSecondary
    selectionColor: material.tokens.value("accent", material.iconAccent)
    selectedTextColor: material.tokens.value("accentForeground", "white")
    Accessible.name: placeholderText

    background: ShellCard {
        material: root.material
        color: material.tooltipSurface
        cardRadius: Math.min(height / 2, material.radiusLarge)
        border.color: root.activeFocus ? material.borderHover : material.border
    }

    Item {
        x: 13
        anchors.verticalCenter: parent.verticalCenter
        width: 20
        height: 20

        Text {
            anchors.centerIn: parent
            visible: !themedIcon.visible
            text: "\u2315"
            font.family: root.font.family
            font.pixelSize: 21
            color: root.material.textLight
        }

        Image {
            id: themedIcon
            anchors.fill: parent
            readonly property var state: root.material.state
            source: {
                if (!state || !state.themedNavigationIcon)
                    return ""
                const revision = state.navigationIconOverridesRevision
                return state.navigationIconTheme && state.navigationIconWeight
                    ? state.themedNavigationIcon("search") : ""
            }
            visible: status === Image.Ready
            sourceSize: Qt.size(width, height)
            fillMode: Image.PreserveAspectFit
            layer.enabled: visible
            layer.effect: Legacy.ColorOverlay { color: root.material.textLight }
        }
    }
}
