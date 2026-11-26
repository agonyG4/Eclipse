pragma Singleton
import QtQuick

QtObject {
    readonly property MotionRegistry registry: MotionRegistry {}
    readonly property var entries: registry.values
    readonly property bool enabled: registry.enabled
    readonly property real speed: registry.speed

    function rawDuration(key, themeBase = undefined) {
        const entry = entries[key]
        if (!entry) return Number.isFinite(themeBase) ? themeBase : 0
        return !entry.durationOverridden && Number.isFinite(themeBase) ? themeBase : entry.duration
    }
    function scopeFor(key) {
        if (key.startsWith("theme.topbar.")) return "topbar"
        if (key.startsWith("theme.app.")) return "shared"
        return key.split(".")[0]
    }
    function componentSpeed(scope) {
        const configured = entries.componentSpeeds
        return configured && Number.isFinite(configured[scope]) ? configured[scope] : 1
    }
    function adjust(base, localSpeed = 1, scope = "") {
        return enabled ? Math.max(0, Math.round(base / speed / componentSpeed(scope) / Math.max(0.25, localSpeed))) : 0
    }
    function duration(key, localSpeed = 1, themeBase = undefined, scope = undefined) {
        return adjust(rawDuration(key, themeBase), localSpeed, scope === undefined ? scopeFor(key) : scope)
    }
    function curve(key) {
        const entry = entries[key]
        return entry ? entry.curve : entries["curves.linear"].curve
    }
    function number(key, field) {
        const entry = entries[key]
        return entry ? entry[field] : 0
    }
    function startMenuCloseDuration(style) {
        const key = "startMenu." + style + "."
        return Math.max(duration(key + "close"), duration(key + "fadeClose"))
    }
}
