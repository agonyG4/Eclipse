import QtQuick
import "../components"

// The workspace dots as a menu bar item, so the edit gallery can hide it or
// place it on either side of the bar.
TopbarIndicator {
    id: root
    objectName: "workspaceIndicator"

    ShellBarTheme { id: theme }

    property var workspaceModel: null
    // Typhon's workspace controller (BarController.workspaceController).
    property var workspaceController: null
    property alias strip: workspaceStrip
    orderKey: "builtin:workspaces"
    editTitle: "Workspaces"
    editGlyph: "󰕰"
    interactive: false
    reorderable: !!statusLayout
    horizontalPadding: theme.spacingSmall * 2
    height: 34
    // The dots are not a button: no hover or pressed plate behind them.
    hoverColor: "transparent"
    pressedColor: "transparent"
    // The dots take their own clicks, except while the bar is being edited.
    contentZ: 1

    WorkspaceStrip {
        id: workspaceStrip
        objectName: "workspaceStrip"
        workspaceModel: root.workspaceModel
        activationAvailable: !root.editing && !!root.workspaceController
            && root.workspaceController.activationAvailable
        onWorkspaceActivated: workspaceId => root.workspaceController.activateWorkspace(workspaceId)
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
    }
}
