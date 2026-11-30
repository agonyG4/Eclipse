.pragma library

// "Just now", "12 min ago", "3 h ago", "Yesterday" or a date, through the
// caller's translator.
function relativeTime(secondsAgo, launchedAt, tr) {
    const s = Math.max(0, Number(secondsAgo) || 0)
    if (s < 60)
        return tr("shell.startmenu.time.now", "Just now")
    if (s < 3600)
        return tr("shell.startmenu.time.minutes", "%1 min ago").replace("%1", Math.floor(s / 60))
    if (s < 86400)
        return tr("shell.startmenu.time.hours", "%1 h ago").replace("%1", Math.floor(s / 3600))
    if (s < 172800)
        return tr("shell.startmenu.time.yesterday", "Yesterday")
    return launchedAt ? Qt.formatDate(launchedAt, Qt.DefaultLocaleShortDate) : ""
}

function letters(apps) {
    const seen = {}
    const result = []
    for (let i = 0; i < apps.length; ++i) {
        const letter = apps[i].letter
        if (!(letter in seen)) {
            seen[letter] = i
            result.push(letter)
        }
    }
    return { list: result, firstIndex: seen }
}

// The freedesktop main categories StartMenuController files apps under, in
// display order, with their English names.
var categoryOrder = ["utilities", "development", "education", "games", "graphics", "internet",
                     "multimedia", "office", "science", "settings", "system", "other"]
var categoryNames = {
    utilities: "Utilities", development: "Development", education: "Education",
    games: "Games", graphics: "Graphics", internet: "Internet", multimedia: "Multimedia",
    office: "Office", science: "Science", settings: "Settings", system: "System", other: "Other"
}

function categoryName(key, tr) {
    const known = categoryNames.hasOwnProperty(key) ? key : "other"
    return tr("shell.startmenu.category." + known, categoryNames[known])
}

// System actions (settings, power, user folders) come from Astrea.Shared
// SystemActions.js; key is what runSystemAction takes.
function runSystemAction(controller, key) {
    switch (key) {
    case "settings": controller.openSettings(); break
    case "lock": case "sleep": case "restart": case "shutdown": case "logout":
        controller.power(key); break
    default: controller.openFolder(key)
    }
}
