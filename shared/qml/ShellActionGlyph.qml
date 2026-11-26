import QtQuick
import QtQuick.Shapes

// Line glyphs for shell actions (power, folders, arrows), drawn on a
// 24-unit grid and scaled to `size`.
Item {
    id: root

    property string name: ""
    property color color: "white"
    property real size: 16
    property real strokeWidth: 1.7

    readonly property var paths: ({
        "power": "M12 2v10 M18.4 6.6a9 9 0 1 1-12.77.04",
        "search": "M19 11a8 8 0 1 1-16 0a8 8 0 1 1 16 0 M21 21l-4.3-4.3",
        "chevron-right": "M9 18l6-6-6-6",
        "chevron-left": "M15 18l-6-6 6-6",
        "chevron-down": "M6 9l6 6 6-6",
        "chevron-up": "M18 15l-6-6-6 6",
        "settings": "M15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0 M19 12a7 7 0 1 1-14 0a7 7 0 1 1 14 0 M12 2.5v2.5 M12 19v2.5 M2.5 12h2.5 M19 12h2.5 M5.3 5.3l1.75 1.75 M16.95 16.95l1.75 1.75 M5.3 18.7l1.75-1.75 M16.95 7.05l1.75-1.75",
        "folder": "M3 6.5A1.5 1.5 0 0 1 4.5 5H9l2 2.5h8.5A1.5 1.5 0 0 1 21 9v9.5a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 18.5Z",
        "document": "M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8Z M14 3v5h5 M9 13h6 M9 17h6",
        "download": "M12 4v11 M7 10l5 5 5-5 M5 20h14",
        "pictures": "M5 4h14a1 1 0 0 1 1 1v14a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1Z M4 16l5-5 5 5 M13 14l2-2 5 5 M16.5 8.5a1.5 1.5 0 1 1-3 0a1.5 1.5 0 1 1 3 0",
        "music": "M9 18V6l11-2v12 M9 18a3 3 0 1 1-6 0a3 3 0 1 1 6 0 M20 16a3 3 0 1 1-6 0a3 3 0 1 1 6 0",
        "videos": "M4 6h11a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1Z M16 10l5-3v10l-5-3",
        "user": "M16 8a4 4 0 1 1-8 0a4 4 0 1 1 8 0 M4 21a8 8 0 0 1 16 0",
        "lock": "M6 11h12a1 1 0 0 1 1 1v8a1 1 0 0 1-1 1H6a1 1 0 0 1-1-1v-8a1 1 0 0 1 1-1Z M8 11V7a4 4 0 0 1 8 0v4",
        "sleep": "M20 14.5A8 8 0 1 1 9.5 4a6.5 6.5 0 0 0 10.5 10.5Z",
        "restart": "M20 12a8 8 0 1 1-2.3-5.6 M20 4v5h-5",
        "logout": "M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4 M16 17l5-5-5-5 M21 12H9",
        "grid": "M4 4h6v6H4Z M14 4h6v6h-6Z M4 14h6v6H4Z M14 14h6v6h-6Z",
        "list": "M8 6h13 M8 12h13 M8 18h13 M3.5 6h.5 M3.5 12h.5 M3.5 18h.5",
        "menu": "M4 6h16 M4 12h16 M4 18h16",
        "library": "M5 4h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1Z M15 4h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1h-4a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1Z M5 14h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1v-4a1 1 0 0 1 1-1Z M14.5 14.5h2v2h-2Z M17.5 14.5h2v2h-2Z M14.5 17.5h2v2h-2Z M17.5 17.5h2v2h-2Z",
        "close": "M6 6l12 12 M18 6L6 18",
        "pin": "M9 4h6 M10 4v5l-3 4h10l-3-4V4 M12 13v7",
        "unpin": "M9 4h6 M10 4v5l-3 4h10l-3-4V4 M12 13v7 M4 4l16 16",
        "open": "M14 4h6v6 M20 4l-9 9 M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5",
        "taskbar": "M3 17h18v3H3Z M7 18.5h.5 M10.5 18.5h.5",
        "clock": "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0 M12 7v5l3 2",
        "hide": "M3 3l18 18 M10.6 5.1A10.4 10.4 0 0 1 12 5c6 0 10 7 10 7a17 17 0 0 1-3.1 3.9 M6.6 6.6C3.7 8.4 2 12 2 12s4 7 10 7a9.7 9.7 0 0 0 5.4-1.6 M9.9 9.9a3 3 0 0 0 4.2 4.2",
        "eye": "M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12Z M15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0",
        "minus": "M6 12h12",
        "plus": "M12 6v12 M6 12h12",
        "apps": "M9.5 4.5L16.5 19 M14.5 4.5L7.5 19 M4.5 14.5h15",
        "more": "M5.75 12h.5 M11.75 12h.5 M17.75 12h.5",
        "check": "M5 12.5l4.5 4.5L19 7.5"
    })

    width: size
    height: size

    Shape {
        width: 24
        height: 24
        visible: root.name !== ""
        layer.enabled: true
        layer.samples: 4
        layer.smooth: true
        transform: Scale { xScale: root.size / 24; yScale: root.size / 24 }

        ShapePath {
            strokeColor: root.color
            strokeWidth: root.strokeWidth * 24 / Math.max(1, root.size)
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.paths[root.name] || "" }
        }
    }
}
