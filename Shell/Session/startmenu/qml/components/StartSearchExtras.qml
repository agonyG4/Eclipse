pragma ComponentBehavior: Bound

import QtQuick
import Astrea.Shared as Shared

// The shell actions and files that match a Start menu search, in titled
// sections under the app results. actions come from
// Astrea.Shared SystemActions.matchActions, files from an Astrea.System FileQuery.
Column {
    id: extras

    property var actions: []
    property var files: []
    property var tr: function(key, fallback) { return fallback }
    property string fontFamily: ""
    property color textMain: "white"
    property color textSecondary: Qt.rgba(1, 1, 1, 0.6)
    property color glyphColor: textMain
    property color hoverFill: Qt.rgba(1, 1, 1, 0.08)
    property color pressFill: Qt.rgba(1, 1, 1, 0.12)
    property real rowRadius: 8
    property int rowHeight: 40
    property int bodySize: 14
    property int captionSize: 12

    signal actionTriggered(string key)

    topPadding: 6
    spacing: 2

    Repeater {
        model: [
            { title: extras.tr("shell.startmenu.actions", "Actions"), items: extras.actions, files: false },
            { title: extras.tr("shell.startmenu.files", "Files"), items: extras.files, files: true }
        ]
        delegate: Column {
            id: section
            required property var modelData
            width: extras.width
            visible: modelData.items.length > 0
            spacing: 2
            Text {
                x: 8
                height: 28
                verticalAlignment: Text.AlignBottom
                text: section.modelData.title
                color: extras.textSecondary
                font.family: extras.fontFamily
                font.pixelSize: extras.captionSize
                font.weight: Font.DemiBold
            }
            Repeater {
                model: section.modelData.items
                delegate: Shared.ShellActionItem {
                    id: row
                    required property var modelData
                    width: section.width
                    height: extras.rowHeight
                    radius: extras.rowRadius
                    accessibleName: section.modelData.files ? modelData.name : modelData.text
                    color: pressed ? extras.pressFill : hovered ? extras.hoverFill : "transparent"
                    Shared.ShellActionGlyph {
                        visible: !section.modelData.files
                        x: 14
                        anchors.verticalCenter: parent.verticalCenter
                        name: section.modelData.files ? "" : row.modelData.glyph
                        size: 18
                        color: extras.glyphColor
                    }
                    Shared.ShellAppEntryIcon {
                        visible: section.modelData.files
                        x: 9
                        anchors.verticalCenter: parent.verticalCenter
                        app: section.modelData.files ? ({ name: row.modelData.name, icon: row.modelData.icon }) : null
                        size: 28
                    }
                    Text {
                        id: rowName
                        x: 48
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, parent.width - x - 16)
                        elide: Text.ElideMiddle
                        text: section.modelData.files ? row.modelData.name : row.modelData.text
                        color: extras.textMain
                        font.family: extras.fontFamily
                        font.pixelSize: extras.bodySize
                    }
                    Text {
                        visible: section.modelData.files
                        anchors.left: rowName.right
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideMiddle
                        text: section.modelData.files ? row.modelData.folder : ""
                        color: extras.textSecondary
                        font.family: extras.fontFamily
                        font.pixelSize: extras.captionSize
                    }
                    onActivated: {
                        if (section.modelData.files)
                            StartMenuController.openFile(row.modelData.path)
                        else
                            extras.actionTriggered(row.modelData.key)
                    }
                }
            }
        }
    }
}
