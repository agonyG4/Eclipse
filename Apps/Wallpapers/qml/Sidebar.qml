import QtQuick
import QtQuick.Layouts
import Astrea.Shared as Shared

Shared.AppSidebarFrame {
    id: root

    property string view: "all"
    property var groups: []
    property int pictureCount: 0
    property int animatedCount: 0
    property bool engineInstalled: false
    signal select(string id)
    signal newGroup()

    Shared.TitleText {
        x: 22
        height: 44
        verticalAlignment: Text.AlignVCenter
        text: "Wallpapers"
        color: root.theme.textPrimary
        font.pixelSize: root.theme.fontSizeSubtitle
        font.weight: root.theme.fontWeightBold
    }

    Shared.AppNavItem {
        width: parent.width
        theme: root.theme
        label: "All Wallpapers"
        sym: ""
        symFontFamily: root.theme.iconFontFamily
        selected: root.view === "all"
        onClicked: root.select("all")
    }
    Shared.AppNavItem {
        width: parent.width
        theme: root.theme
        label: "Pictures  ·  " + root.pictureCount
        sym: ""
        symFontFamily: root.theme.iconFontFamily
        selected: root.view === "pictures"
        onClicked: root.select("pictures")
    }
    Shared.AppNavItem {
        width: parent.width
        theme: root.theme
        label: root.engineInstalled ? "Animated  ·  " + root.animatedCount : "Animated"
        sym: ""
        symFontFamily: root.theme.iconFontFamily
        selected: root.view === "animated"
        onClicked: root.select("animated")
    }

    Shared.AppNavItem {
        width: parent.width
        theme: root.theme
        label: "Settings"
        sym: ""
        symFontFamily: root.theme.iconFontFamily
        selected: root.view === "settings"
        onClicked: root.select("settings")
    }

    Item { width: 1; height: 14 }
    Shared.AppSectionHeader {
        x: 22
        theme: root.theme
        text: "GROUPS"
    }
    Item { width: 1; height: 4 }

    Repeater {
        model: root.groups
        delegate: Shared.AppNavItem {
            required property var modelData
            width: parent.width
            theme: root.theme
            label: modelData.name + "  ·  " + modelData.count
            sym: modelData.rotating ? "" : ""
            symFontFamily: root.theme.iconFontFamily
            indicator: modelData.rotating
            selected: root.view === "group:" + modelData.id
            onClicked: root.select("group:" + modelData.id)
        }
    }

    Shared.AppNavItem {
        width: parent.width
        theme: root.theme
        label: "New Group"
        sym: ""
        symFontFamily: root.theme.iconFontFamily
        selected: false
        opacity: 0.8
        onClicked: root.newGroup()
    }
}
