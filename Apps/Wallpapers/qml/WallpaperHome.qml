import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Astrea.Shared as Shared

Item {
    id: root
    property var theme
    readonly property alias backdropItem: showcase
    readonly property real backdropScroll: flick.contentY
    property var items: []
    property var recent: []
    property var currentKeys: []
    property string pendingKey: ""
    property string featuredKey: ""
    property bool previewPlaying: false
    readonly property var featured: {
        const seen = new Set()
        return recent.concat(items).filter(item => {
            if (seen.has(item.key) || !item.preview) return false
            seen.add(item.key)
            return true
        }).slice(0, 5)
    }
    readonly property var hero: featured.find(item => item.key === featuredKey) || featured[0] || items[0] || null
    readonly property bool current: !!hero && currentKeys.includes(hero.key)
    readonly property var browseItems: items.filter(item => !recent.slice(0, 4).some(r => r.key === item.key)).slice(0, 4)
    signal browse()
    signal customize(var item)
    signal apply(var item)
    signal contextRequested(var item, real x, real y)

    function choose(delta) {
        if (!featured.length) return
        const index = featured.findIndex(item => hero && item.key === hero.key)
        featuredKey = featured[(index + delta + featured.length) % featured.length].key
        previewPlaying = false
    }
    readonly property string heroKey: hero ? hero.key : ""
    onHeroKeyChanged: previewPlaying = false

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: body.height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        ColumnLayout {
            id: body
            width: flick.width
            spacing: 18

            Item {
                id: showcase
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(320, Math.min(465, flick.height * 0.61))
                Rectangle {
                    anchors.fill: parent
                    color: root.theme.cardBg
                }
                WallpaperPreview {
                    anchors.fill: parent
                    source: root.hero ? root.hero.preview || "" : ""
                    animated: !!root.hero && !!root.hero.animatedPreview
                    animate: root.previewPlaying
                    radius: 0
                    previewLogicalWidth: 1024
                    maximumPixelWidth: 1536
                }
                // Cheap gradients, no shader layer or offscreen blur.
                Rectangle {
                    anchors { left: parent.left; right: parent.right; top: parent.top }
                    height: 100
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#b0000000" }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 0.38; color: "#09000000" }
                        GradientStop { position: 0.79; color: "#c0000000" }
                        GradientStop { position: 1; color: root.theme.isLight ? "#f6f7fa" : "#1c1c1e" }
                    }
                }
                ColumnLayout {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 54; rightMargin: 54; bottomMargin: 51 }
                    spacing: 9
                    Text {
                        Layout.fillWidth: true
                        text: root.current ? qsTr("CURRENT WALLPAPER") : qsTr("FROM YOUR LIBRARY")
                        font.family: root.theme.fontFamily
                        font.pixelSize: 11
                        font.letterSpacing: 1.4
                        font.weight: Font.DemiBold
                        color: "#d6d6dc"
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.hero ? root.hero.name || qsTr("Wallpaper") : qsTr("Make your desktop yours")
                        font.family: root.theme.fontFamily
                        font.pixelSize: 34
                        font.weight: Font.DemiBold
                        color: "white"
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: !root.hero ? qsTr("Add pictures or install an animated wallpaper provider.")
                            : (root.hero.width > 0 && root.hero.height > 0 ? root.hero.width + " × " + root.hero.height + "  ·  " : "")
                                + (root.hero.source === "paper" ? qsTr("Desktop picture") : ({scene:qsTr("Animated scene"),video:qsTr("Video wallpaper"),web:qsTr("Web wallpaper")})[root.hero.type] || qsTr("Animated wallpaper"))
                        color: "#d1d1d6"
                        font.pixelSize: root.theme.fontSizeNormal
                        elide: Text.ElideRight
                    }
                    RowLayout {
                        spacing: 8
                        Rectangle {
                            visible: root.current
                            radius: 18
                            implicitHeight: 34
                            implicitWidth: activeLabel.implicitWidth + 28
                            color: Qt.rgba(0, 0, 0, 0.42)
                            border.width: 1
                            border.color: "#50ffffff"
                            Text {
                                id: activeLabel
                                anchors.centerIn: parent
                                text: qsTr("✓ Active wallpaper")
                                color: "white"
                                font.pixelSize: root.theme.fontSizeNormal
                            }
                        }
                        Shared.AppButton {
                            theme: root.theme
                            visible: !root.current
                            primary: true
                            radius: 18
                            iconText: root.current ? "" : ""
                            text: !root.hero ? qsTr("Open Library") : root.pendingKey === root.hero.key ? qsTr("Applying…") : root.current ? qsTr("Active wallpaper") : qsTr("Set as wallpaper")
                            enabled: !root.hero || (!root.current && root.pendingKey !== root.hero.key)
                            onClicked: root.hero ? root.apply(root.hero) : root.browse()
                        }
                        Shared.AppButton {
                            visible: !!root.hero
                            theme: root.theme
                            radius: 18
                            iconText: ""
                            text: qsTr("Customize")
                            onClicked: if (root.hero) root.customize(root.hero)
                        }
                        Shared.AppButton {
                            visible: !!root.hero && !!root.hero.animatedPreview
                            theme: root.theme
                            radius: 18
                            iconText: root.previewPlaying ? "" : ""
                            text: root.previewPlaying ? qsTr("Pause preview") : qsTr("Play preview")
                            onClicked: root.previewPlaying = !root.previewPlaying
                        }
                    }
                }
                IconButton {
                    anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                    theme: root.theme
                    visible: root.featured.length > 1
                    iconText: ""
                    tip: qsTr("Previous wallpaper")
                    foregroundColor: "white"
                    mutedForegroundColor: "white"
                    onClicked: root.choose(-1)
                }
                IconButton {
                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    theme: root.theme
                    visible: root.featured.length > 1
                    iconText: ""
                    tip: qsTr("Next wallpaper")
                    foregroundColor: "white"
                    mutedForegroundColor: "white"
                    onClicked: root.choose(1)
                }
                Row {
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 18 }
                    spacing: 7
                    Repeater {
                        model: root.featured
                        delegate: Rectangle {
                            required property var modelData
                            width: 22
                            height: 22
                            color: "transparent"
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.name || qsTr("Wallpaper")
                            Accessible.onPressAction: { root.featuredKey = modelData.key; root.previewPlaying = false }
                            Rectangle {
                                anchors.centerIn: parent
                                width: root.hero && root.hero.key === modelData.key ? 18 : 6
                                height: 6
                                radius: 3
                                color: root.hero && root.hero.key === modelData.key ? root.theme.textPrimary : root.theme.textTertiary
                            }
                            TapHandler { onTapped: { root.featuredKey = modelData.key; root.previewPlaying = false } }
                        }
                    }
                }
            }

            Repeater {
                model: [
                    {title:qsTr("Recently used"), items:root.recent.slice(0, 4)},
                    {title:qsTr("Your library"),items:root.browseItems}
                ]
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: 25
                    Layout.rightMargin: 25
                    visible: modelData.items.length > 0
                    spacing: 11
                    RowLayout {
                        Layout.fillWidth: true
                        Shared.TitleText {
                            Layout.fillWidth: true
                            text: modelData.title
                            color: root.theme.textPrimary
                            font.pixelSize: root.theme.fontSizeSubtitle
                        }
                        Shared.AppButton {
                            theme: root.theme
                            flat: true
                            text: qsTr("View library")
                            iconText: ""
                            onClicked: root.browse()
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Repeater {
                            model: modelData.items
                            delegate: WallpaperTile {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.preferredHeight: Math.round(width * 9/16) + 30
                                theme: root.theme
                                item: modelData
                                current: root.currentKeys.includes(item.key)
                                applying: root.pendingKey === item.key && !current
                                onActivated: root.customize(item)
                                onPropertiesRequested: root.customize(item)
                                onContextRequested: (x,y) => root.contextRequested(item,x,y)
                            }
                        }
                        Repeater {
                            model: Math.max(0, 4 - modelData.items.length)
                            delegate: Item { Layout.fillWidth: true; Layout.preferredWidth: 1 }
                        }
                    }
                }
            }
            Item { Layout.preferredHeight: 12 }
        }
    }
}
