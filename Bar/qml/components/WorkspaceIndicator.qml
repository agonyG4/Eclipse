import QtQuick

// The workspace dots as a menu bar item, so the edit gallery can hide it or
// place it on either side of the bar.
TopbarIndicator {
    id: root
    objectName: "workspaceIndicator"

    ShellBarTheme { id: theme }

    property var workspaceModel: null
    property alias strip: workspaceStrip
    orderKey: "builtin:workspaces"
    editTitle: "Workspaces"
    editGlyph: "󰕰"
    interactive: false
    reorderable: !!statusLayout
    horizontalPadding: theme.spacingSmall * 2
    height: 34

    WorkspaceStrip {
        id: workspaceStrip
        objectName: "workspaceStrip"
        workspaceModel: root.workspaceModel
        activationAvailable: false
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
    }
}
