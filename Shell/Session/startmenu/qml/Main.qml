import QtQuick
import QtQuick.Window
import Astrea.Effects
import Astrea.Shared as Shared
import "styles" as Styles

// The Start menu surface: a full-output overlay that hosts one of the four
// looks picked in Settings (Dock config startMenuStyle). Every look fills the
// window, publishes the item Typhon blurs behind it, and leaves clicks on its
// empty space to the catcher below, which closes the menu.
Window {
    id: window

    title: "Astrea Start Menu"
    property bool surfaceReady: false
    property bool presenting: false
    property string menuStyle: "launcher"
    property string surfaceProfile
    property rect startButtonRect
    property rect startBarRect
    visible: surfaceReady && presenting
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.Tool | Qt.WindowStaysOnTopHint

    width: Screen.width > 0 ? Screen.width : 1920
    height: Screen.height > 0 ? Screen.height : 1080

    readonly property var loadedStyle: styleLoader.item

    Binding {
        target: StartMenuController
        property: "closeAnimationMs"
        value: Shared.Motion.startMenuCloseDuration(window.menuStyle)
    }

    property bool hadActiveFocus: false
    property bool focusPending: false

    onVisibleChanged: {
        if (visible) {
            hadActiveFocus = false
        } else {
            focusPending = false
            // Restore the default app view after the close transition so it is
            // ready by the next open, including after a search.
            if (loadedStyle && typeof loadedStyle.resetView === "function")
                loadedStyle.resetView()
        }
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

    // An app menu belongs to the open Start menu: it goes away with it.
    Connections {
        target: StartMenuController
        function onOpenChanged() {
            if (!StartMenuController.open && ContextMenuController.hasActivePresentation)
                ContextMenuController.close()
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
            enabled: StartMenuController.surfaceVisible && !!window.loadedStyle && !!window.loadedStyle.blurItem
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
