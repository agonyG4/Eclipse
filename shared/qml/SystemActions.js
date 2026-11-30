.pragma library

// Shell actions a search can find (Start menu, Spotlight): settings, power
// and the user folders. Astrea.System SessionActions.run(key) performs
// them. glyph names the shell's symbol, icon a freedesktop icon name; text
// is translated through the caller's tr(key, fallback), and the English
// words keep matching in any language.
function systemActions(tr) {
    return [
        { key: "settings", glyph: "settings", icon: "preferences-system", text: tr("shell.startmenu.settings", "Settings"), words: "settings preferences control panel configuracoes" },
        { key: "lock", glyph: "lock", icon: "system-lock-screen", text: tr("shell.startmenu.lock", "Lock"), words: "lock screen bloquear" },
        { key: "sleep", glyph: "sleep", icon: "system-suspend", text: tr("shell.startmenu.sleep", "Sleep"), words: "sleep suspend suspender" },
        { key: "restart", glyph: "restart", icon: "system-reboot", text: tr("shell.startmenu.restart", "Restart"), words: "restart reboot reiniciar" },
        { key: "shutdown", glyph: "power", icon: "system-shutdown", text: tr("shell.startmenu.shutdown", "Shut down"), words: "shut down shutdown power off poweroff desligar" },
        { key: "logout", glyph: "logout", icon: "system-log-out", text: tr("shell.startmenu.sign_out", "Sign out"), words: "sign out log out logout sair encerrar sessao" },
        { key: "home", glyph: "folder", icon: "user-home", text: tr("shell.startmenu.home", "Home"), words: "home folder pasta pessoal" },
        { key: "documents", glyph: "document", icon: "folder-documents", text: tr("shell.startmenu.documents", "Documents"), words: "documents folder documentos" },
        { key: "downloads", glyph: "download", icon: "folder-download", text: tr("shell.startmenu.downloads", "Downloads"), words: "downloads folder" },
        { key: "pictures", glyph: "pictures", icon: "folder-pictures", text: tr("shell.startmenu.pictures", "Pictures"), words: "pictures images photos folder imagens fotos" },
        { key: "music", glyph: "music", icon: "folder-music", text: tr("shell.startmenu.music", "Music"), words: "music audio folder musicas" },
        { key: "videos", glyph: "videos", icon: "folder-videos", text: tr("shell.startmenu.videos", "Videos"), words: "videos movies folder filmes" }
    ]
}

function folded(text) {
    return String(text).toLowerCase().normalize("NFD").replace(/[̀-ͯ]/g, "")
}

// The actions whose name (in the UI language or English) or one of whose
// words starts with the query, accents ignored.
function matchActions(query, tr, limit) {
    const needle = folded(String(query).trim())
    if (needle.length === 0)
        return []
    return systemActions(tr).filter(action => {
        const name = folded(action.text)
        const words = (name + " " + folded(action.words)).split(/\s+/)
        return name.startsWith(needle) || words.some(word => word.startsWith(needle))
    }).slice(0, limit)
}
