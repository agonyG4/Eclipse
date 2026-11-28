import QtQuick
import Astrea.Shared as Shared

// A flat icon button with an Astrea hover hint.
Shared.AppButton {
    id: button

    property string tip: ""

    flat: true
    minWidth: 34
    Accessible.name: tip

    Shared.AppHoverTooltip {
        theme: button.theme
        targetItem: button
        requested: button.hovered && button.tip !== ""
        label: button.tip
    }
}
