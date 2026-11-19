import QtQuick
import Astrea.Shared as Shared
import ".." as Components
import "../controls" as Controls

// Settings' navigation row. The row itself is the shared Shared.AppNavItem;
// this wires in Settings' icon font and its tinted symbol icon.
Shared.AppNavItem {
    id: root

    theme: Components.Theme.appTheme
    symFontFamily: tablerIcons.name
    iconComponent: navigationIcon

    FontLoader { id: tablerIcons; source: "qrc:/Astrea/Settings/assets/fonts/tabler-icons-300.ttf" }

    Component {
        id: navigationIcon
        Controls.ThemedIcon {
            objectName: "navigationThemedIcon"
            iconSource: root.iconSource
            readonly property color resolvedTint: root.iconTint
            tint: resolvedTint
        }
    }
}
