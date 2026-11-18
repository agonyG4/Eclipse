import QtQuick
import "components"

// Shown below the bar while the menu bar is edited: hidden items can be added
// back, and the edit session ends from here.
PopupCard {
    id: root
    objectName: "editMenuBarGallery"

    ShellBarTheme { id: theme }

    property var barController: null
    property var popupController: null
    readonly property var store: barController ? barController.statusOrderStore : null
    readonly property var hiddenItems: store ? store.hiddenItems : []
    readonly property int rowHeight: 40

    implicitWidth: 340
    cardPadding: 16
    contentSpacing: 10
    focus: visible

    function finish() {
        if (root.barController)
            root.barController.menuBarEditing = false
        if (root.popupController)
            root.popupController.close()
    }

    onVisibleChanged: if (visible) forceActiveFocus()
    Keys.onEscapePressed: root.finish()

    PopupHeader {
        title: "Edit Menu Bar"
    }

    Text {
        objectName: "editMenuBarHint"
        width: parent.width
        wrapMode: Text.WordWrap
        text: root.hiddenItems.length > 0
            ? "Drag items in the menu bar to rearrange them. Add hidden items back below."
            : "Drag items in the menu bar to rearrange them. Click − to remove one."
        color: theme.shellTextSecondary
        font: theme.typography.font("caption")
        lineHeight: theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
        renderType: Text.NativeRendering
    }

    Column {
        id: itemList
        objectName: "editMenuBarItems"
        width: parent.width
        spacing: 2

        Repeater {
            id: itemRepeater
            model: root.hiddenItems

            delegate: Item {
                id: row
                required property var modelData
                objectName: "editMenuBarRow"
                readonly property string itemKey: modelData.key
                width: itemList.width
                height: root.rowHeight

                MenuItem {
                    width: parent.width - 40
                    height: parent.height
                    icon: row.modelData.icon !== "" ? row.modelData.icon : row.modelData.glyph
                    text: row.modelData.title !== "" ? row.modelData.title : row.modelData.key
                    onClicked: root.store.setHidden(row.itemKey, false)
                }

                Rectangle {
                    objectName: "editMenuBarAddButton"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28
                    height: 28
                    radius: 14
                    color: addMouse.pressed ? "#1f9d3a" : addMouse.containsMouse ? "#34c759" : "#2fb350"

                    Rectangle {
                        anchors.centerIn: parent
                        width: 12
                        height: 2
                        radius: 1
                        color: "white"
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: 2
                        height: 12
                        radius: 1
                        color: "white"
                    }

                    MouseArea {
                        id: addMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.store.setHidden(row.itemKey, false)
                    }
                }
            }
        }
    }

    Item {
        width: parent.width
        height: 32

        Text {
            id: resetLabel
            objectName: "editMenuBarReset"
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: "Reset to Default"
            color: resetMouse.containsMouse ? theme.shellTextActive : theme.shellTextSecondary
            font: theme.typography.font("label")
            renderType: Text.NativeRendering

            MouseArea {
                id: resetMouse
                anchors.fill: parent
                anchors.margins: -6
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.store) root.store.resetToDefault()
            }
        }

        Rectangle {
            objectName: "editMenuBarDone"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(72, doneLabel.implicitWidth + 28)
            height: 30
            radius: height / 2
            color: doneMouse.pressed ? theme.shellPressed
                : doneMouse.containsMouse ? theme.shellHover : theme.shellSeparator
            Behavior on color { ColorAnimation { duration: theme.animationFast } }

            Text {
                id: doneLabel
                anchors.centerIn: parent
                text: "Done"
                color: theme.shellTextActive
                font: theme.typography.font("label")
                renderType: Text.NativeRendering
            }

            MouseArea {
                id: doneMouse
                objectName: "editMenuBarDoneMouse"
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.finish()
            }
        }
    }
}
