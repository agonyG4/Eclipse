import QtQuick

// An application icon from a launcher app record ({name, icon}).
AstreaAppIcon {
    property var app: null
    property int size: 32

    width: size
    height: size
    iconSize: size
    astreaIconName: app ? (app.icon || "") : ""
    appName: app ? (app.name || "") : ""
    title: app ? (app.name || "") : ""
    iconRadius: Math.round(size * 0.22)
    fallbackRadius: Math.round(size * 0.22)
    fallbackFontSize: Math.round(size * 0.42)
    maximumPresentationLogicalSize: size
}
