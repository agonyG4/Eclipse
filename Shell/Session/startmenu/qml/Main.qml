import QtQuick
import QtQuick.Window
import Astrea.Effects
import "styles" as Styles

// The Start menu surface: a full-output overlay that hosts one of the four
// looks picked in Settings (Dock config startMenuStyle). Every look fills the
// window, publishes the item Typhon blurs behind it, and leaves clicks on its
// empty space to the catcher below, which closes the menu.
Window {
    id: window

    title: "Astrea Start Menu"
    property bool surfaceReady: false
    visible: surfaceReady && StartMenuController.surfaceVisible
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowStaysOnTopHint

    width: Screen.width > 0 ? Screen.width : 1920
    height: Screen.height > 0 ? Screen.height : 1080

    readonly property string menuStyle: typeof DockController !== "undefined" && DockController
        ? DockController.startMenuStyle : "launcher"
    readonly property var loadedStyle: styleLoader.item

    property bool hadActiveFocus: false
    property bool focusPending: false

    onVisibleChanged: {
        if (visible)
            hadActiveFocus = false
        else
            focusPending = false
    }

    onActiveChanged: {
        if (active) {
            hadActiveFocus = true
            if (focusPending && visible && StartMenuController.open) {
                focusPending = false
                if (loadedStyle) loadedStyle.focusSearch()
            }
        } else if (hadActiveFocus && visible && StartMenuController.open
                   && !ContextMenuController.hasActivePresentation) {
            // The shared context menu takes keyboard focus while an app menu
            // is open; that is not the user leaving the Start menu.
            StartMenuController.close()
        }
    }

    // An app menu belongs to the open Start menu: it goes away with it, and
    // the Start menu takes the keyboard back when the app menu closes.
    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (!StartMenuController.open && ContextMenuController.hasActivePresentation)
                ContextMenuController.close()
        }
    }

    Connections {
        target: ContextMenuController
        function onLifecycleChanged() {
            if (ContextMenuController.lifecycle === 0 && window.visible
                    && StartMenuController.open && !window.active)
                window.requestActivate()
        }
    }

    Connections {
        target: StartMenuController
        function onFocusRequested() {
            if (window.active) {
                if (window.loadedStyle) window.loadedStyle.focusSearch()
            } else {
                window.focusPending = true
            }
        }
        function onLaunchFailed(error) {
            console.warn("Start menu launch failed:", error)
        }
    }

    BackdropEffectRegions {
        anchors.fill: parent
        enabled: !!window.loadedStyle && !!window.loadedStyle.blurItem

        BackdropRegion {
            item: window.loadedStyle ? window.loadedStyle.blurItem : null
            // The blur region is binary: it comes and goes with the menu
            // instead of fading.
            enabled: StartMenuController.open && !!window.loadedStyle && !!window.loadedStyle.blurItem
                && window.loadedStyle.blurItem.visible
            radius: window.loadedStyle && Number.isFinite(window.loadedStyle.blurRadius)
                ? window.loadedStyle.blurRadius : 0
        }
    }

    // A click on nothing closes the menu.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        enabled: StartMenuController.open
        onClicked: StartMenuController.close()
    }

    Loader {
        id: styleLoader
        anchors.fill: parent
        focus: true
        source: {
            switch (window.menuStyle) {
            case "launchpad": return "styles/LaunchpadMenu.qml"
            case "windows10": return "styles/Windows10Menu.qml"
            case "windows11": return "styles/Windows11Menu.qml"
            default: return "styles/LauncherMenu.qml"
            }
        }
        onLoaded: {
            if (window.active && StartMenuController.open && item)
                item.focusSearch()
        }
    }
}
