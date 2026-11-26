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

// Shell actions a Start menu search can find: settings, power and the user
// folders. key is what runSystemAction takes.
function systemActions(tr) {
    return [
        { key: "settings", glyph: "settings", text: tr("shell.startmenu.settings", "Settings"), words: "settings preferences control" },
        { key: "lock", glyph: "lock", text: tr("shell.startmenu.lock", "Lock"), words: "lock screen" },
        { key: "sleep", glyph: "sleep", text: tr("shell.startmenu.sleep", "Sleep"), words: "sleep suspend" },
        { key: "restart", glyph: "restart", text: tr("shell.startmenu.restart", "Restart"), words: "restart reboot" },
        { key: "shutdown", glyph: "power", text: tr("shell.startmenu.shutdown", "Shut down"), words: "shut down power off poweroff" },
        { key: "logout", glyph: "logout", text: tr("shell.startmenu.sign_out", "Sign out"), words: "sign out log out logout" },
        { key: "home", glyph: "folder", text: tr("shell.startmenu.home", "Home"), words: "home folder" },
        { key: "documents", glyph: "document", text: tr("shell.startmenu.documents", "Documents"), words: "documents folder" },
        { key: "downloads", glyph: "download", text: tr("shell.startmenu.downloads", "Downloads"), words: "downloads folder" },
        { key: "pictures", glyph: "pictures", text: tr("shell.startmenu.pictures", "Pictures"), words: "pictures images photos folder" },
        { key: "music", glyph: "music", text: tr("shell.startmenu.music", "Music"), words: "music audio folder" },
        { key: "videos", glyph: "videos", text: tr("shell.startmenu.videos", "Videos"), words: "videos movies folder" }
    ]
}

function folded(text) {
    return String(text).toLowerCase().normalize("NFD").replace(/[̀-ͯ]/g, "")
}

// The system actions whose name (in the UI language or English) starts a
// word with the query.
function matchActions(query, tr, limit) {
    const needle = folded(String(query).trim())
    if (needle.length === 0)
        return []
    return systemActions(tr).filter(action => {
        const words = folded(action.text + " " + action.words).split(/\s+/)
        return folded(action.text).startsWith(needle) || words.some(word => word.startsWith(needle))
    }).slice(0, limit)
}

function runSystemAction(controller, key) {
    switch (key) {
    case "settings": controller.openSettings(); break
    case "lock": case "sleep": case "restart": case "shutdown": case "logout":
        controller.power(key); break
    default: controller.openFolder(key)
    }
}
