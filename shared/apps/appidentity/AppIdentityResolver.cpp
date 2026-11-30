#include "apps/appidentity/AppIdentityResolver.hpp"

#include "apps/appidentity/ExecutableIconCache.hpp"
#include "apps/DesktopEntryParser.hpp"
#include "apps/appidentity/DesktopIdentityScore.hpp"
#include "apps/appidentity/ProcessInspector.hpp"
#include "apps/appidentity/WineExecutableResolver.hpp"

#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QRegularExpression>
#include <QRunnable>

namespace {

// A running AppImage executes from its mount point (/tmp/.mount_XXXX).
bool runsFromAppImage(qint64 pid, const QString &procRoot)
{
    if (pid <= 0)
        return false;
    const QFileInfo exe(procRoot + QLatin1Char('/') + QString::number(pid) + QStringLiteral("/exe"));
    return exe.symLinkTarget().contains(QStringLiteral("/.mount_"));
}


// Never follow an AppImage-supplied symlink outside its mounted tree.
QString mountedFile(const QString &root, const QString &path, qint64 maxSize)
{
    const QFileInfo file(path);
    const QString canonical = file.canonicalFilePath();
    if (canonical.isEmpty() || !canonical.startsWith(root + QLatin1Char('/'))
        || !file.isFile() || !file.isReadable() || file.size() > maxSize)
        return {};
    return canonical;
}

struct MountedAppIdentity {
    QString name;
    QString icon;
};

MountedAppIdentity mountedDesktopIdentity(const QString &appDir, const QString &appImage,
                                          const WindowIdentityInput &input)
{
    if (!QDir::isAbsolutePath(appDir))
        return {};
    const QString root = QFileInfo(appDir).canonicalFilePath();
    if (root.isEmpty() || root == QStringLiteral("/"))
        return {};

    const auto matches = [&](const QString &value) {
        return !value.isEmpty()
            && (value.compare(input.className, Qt::CaseInsensitive) == 0
                || value.compare(input.initialClass, Qt::CaseInsensitive) == 0);
    };
    const QStringList entryRoots = {root, root + QStringLiteral("/usr/share/applications"),
                                    root + QStringLiteral("/share/applications")};
    for (const QString &entryRoot : entryRoots) {
        const QString canonicalEntryRoot = QFileInfo(entryRoot).canonicalFilePath();
        if (canonicalEntryRoot != root && !canonicalEntryRoot.startsWith(root + QLatin1Char('/')))
            continue;
        const auto entries = QDir(entryRoot).entryInfoList({QStringLiteral("*.desktop")},
                                                           QDir::Files, QDir::Name);
        for (const auto &file : entries) {
            if (mountedFile(root, file.absoluteFilePath(), 256 * 1024).isEmpty())
                continue;
            const auto entry = DesktopEntryParser::parse(file.absoluteFilePath(), entryRoot);
            if (!entry || entry->hidden || (!matches(entry->id) && !matches(entry->startupWmClass)))
                continue;

            QStringList paths;
            const QString icon = entry->icon;
            if (QDir::isAbsolutePath(icon)) {
                paths << icon << root + icon;
            } else if (!icon.isEmpty() && !icon.contains(QLatin1Char('/'))
                       && icon != QStringLiteral(".") && icon != QStringLiteral("..")) {
                QStringList names;
                if (icon.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)
                    || icon.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive))
                    names << icon;
                else
                    names << icon + QStringLiteral(".svg") << icon + QStringLiteral(".png");
                const QStringList bases = {root, root + QStringLiteral("/usr/share/pixmaps"),
                    root + QStringLiteral("/share/pixmaps")};
                for (const auto &base : bases)
                    for (const auto &name : names)
                        paths << base + QLatin1Char('/') + name;
                for (const auto &share : {QStringLiteral("/usr/share"), QStringLiteral("/share")}) {
                    const QString theme = root + share + QStringLiteral("/icons/hicolor/");
                    for (const auto &size : {QStringLiteral("scalable"), QStringLiteral("256x256"),
                             QStringLiteral("512x512"), QStringLiteral("128x128"), QStringLiteral("64x64"),
                             QStringLiteral("48x48"), QStringLiteral("32x32"), QStringLiteral("24x24"),
                             QStringLiteral("16x16"), QStringLiteral("96x96"), QStringLiteral("1024x1024")})
                        for (const auto &name : names)
                            paths << theme + size + QStringLiteral("/apps/") + name;
                }
            }
            for (const auto &path : paths) {
                const QString source = mountedFile(root, path, 8 * 1024 * 1024);
                if (source.isEmpty())
                    continue;
                const QString cached = ExecutableIconCache::cacheIconFile(source,
                    appImage + QLatin1Char(':') + QDir(root).relativeFilePath(source));
                if (!cached.isEmpty())
                    return {entry->name, cached};
            }
            return {entry->name, {}};
        }
    }
    return {};
}

} // namespace

class ResolveTask : public QRunnable {
public:
    ResolveTask(AppIdentityResolver *resolver, const WindowIdentityInput &input, quint64 generation)
        : m_resolver(resolver), m_input(input), m_generation(generation) {}

    void run() override {
        AppIdentity identity = m_resolver->resolveDeep(m_input);
        QMetaObject::invokeMethod(m_resolver, "onDeepResolved",
                                  Qt::QueuedConnection,
                                  Q_ARG(WindowIdentityInput, m_input),
                                  Q_ARG(AppIdentity, identity),
                                  Q_ARG(quint64, m_generation));
    }

private:
    AppIdentityResolver *m_resolver;
    WindowIdentityInput m_input;
    quint64 m_generation;
};

AppIdentityResolver::AppIdentityResolver(QObject *parent)
    : QObject(parent), m_procRoot(QStringLiteral("/proc"))
{
    qRegisterMetaType<WindowIdentityInput>();
    qRegisterMetaType<AppIdentity>();
    m_steamIndex = new SteamMetadataIndex(this);
}

AppIdentityResolver::~AppIdentityResolver() {
    QThreadPool::globalInstance()->waitForDone();
}

void AppIdentityResolver::initialize(const QString &customHome, const QString &customProc) {
    m_procRoot = customProc.isEmpty() ? QStringLiteral("/proc") : customProc;
    if (!m_desktopIndex || !m_ownsDesktopIndex) {
        m_desktopIndex = new DesktopEntryCatalog(this);
        m_ownsDesktopIndex = true;
    }
    m_desktopIndex->initialize(customHome);
    m_steamIndex->initialize(customHome);
}

void AppIdentityResolver::initialize(DesktopEntryCatalog *catalog, const QString &customProc) {
    m_procRoot = customProc.isEmpty() ? QStringLiteral("/proc") : customProc;
    m_desktopIndex = catalog;
    m_ownsDesktopIndex = false;
    const QString homeDir = catalog ? catalog->snapshot()->homeDir : QString();
    m_steamIndex->initialize(homeDir);
}

AppIdentity AppIdentityResolver::resolveSync(const WindowIdentityInput &input) {
    const QString fingerprint = input.metadataFingerprint.isEmpty()
        ? (input.className + QLatin1Char('|') + input.initialClass + QLatin1Char('|')
           + input.title + QLatin1Char('|') + input.initialTitle).toLower()
        : input.metadataFingerprint;
    const QString cacheKey = input.address + QLatin1Char(':') + QString::number(input.pid)
                              + QLatin1Char(':') + fingerprint
                              + QLatin1Char(':') + QString::number(input.themeRevision)
                              + QLatin1Char(':') + QString::number(input.desktopIndexRevision)
                              + QLatin1Char(':') + QString::number(input.steamIndexRevision)
                              + (input.windowIcon.isEmpty() ? QString() : QLatin1Char(':') + QString::number(qHash(input.windowIcon)));
    AppIdentity identity;
    if (m_cache.lookup(cacheKey, identity))
        return identity;

    identity = resolveFast(input);
    identity.windowId = input.address;
    identity.pid = input.pid;
    identity.openGeneration = input.openGeneration;
    identity.metadataFingerprint = fingerprint;
    identity.themeRevision = input.themeRevision;
    identity.desktopIndexRevision = input.desktopIndexRevision;
    identity.steamIndexRevision = input.steamIndexRevision;
    if (!identity.iconPending)
        m_cache.insert(cacheKey, identity);
    return identity;
}

void AppIdentityResolver::resolveAsync(const WindowIdentityInput &input, quint64 generation) {
    AppIdentity identity = resolveSync(input);
    if (identity.iconPending)
        QThreadPool::globalInstance()->start(new ResolveTask(this, input, generation));
    else
        emit identityResolved(input.address, identity);
}

AppIdentity AppIdentityResolver::resolveFast(const WindowIdentityInput &input) {
    AppIdentity result;
    // An exact .desktop identity beats the icon the window sends through
    // xdg_toplevel_icon: Electron apps (Claude) pass a raw, unpadded window
    // icon that differs from their themed one and appears only after the
    // window is mapped.
    if (!input.windowIcon.isEmpty()
        && input.className.compare(QStringLiteral("gamescope"), Qt::CaseInsensitive) != 0) {
        AppIdentity exact = resolveDesktopEntry(input, 8);
        if (!exact.iconName.isEmpty()) {
            exact.stableKey = input.address;
            exact.source = QStringLiteral("desktop-entry");
            return exact;
        }
    }
    if (!input.windowIcon.isEmpty()) {
        result.stableKey = input.address;
        result.iconName = input.windowIcon;
        result.displayName = input.title.isEmpty() ? input.className : input.title;
        result.source = QStringLiteral("window-icon");
        // Gamescope may forward only a damaged 32px X11 icon. Keep it as a
        // temporary fallback while the worker extracts the original PE icon.
        result.iconPending = input.className.compare(QStringLiteral("gamescope"), Qt::CaseInsensitive) == 0;
        result.showFallbackText = false;
        return result;
    }
    result.stableKey = input.address;
    result.showFallbackText = true;
    result.source = QStringLiteral("fallback");

    // An exact .desktop identity (StartupWMClass, desktop ID, domain-prefixed
    // ID) is authoritative; the alias table below only covers apps that have
    // no usable entry.
    result = resolveDesktopEntry(input, 8);
    if (!result.iconName.isEmpty()) {
        result.source = QStringLiteral("desktop-entry");
        return result;
    }

    result = resolveAliases(input);
    if (!result.iconName.isEmpty()) {
        result.source = QStringLiteral("alias");
        return result;
    }

    result = resolveSteamAppId(input);
    if (!result.iconName.isEmpty()) {
        result.source = QStringLiteral("steam-appid");
        return result;
    }

    const QString checkText = (input.className + QLatin1Char(' ') + input.initialClass
                               + QLatin1Char(' ') + input.title + QLatin1Char(' ') + input.initialTitle).toLower();
    const bool needsDeep = checkText.contains(QStringLiteral(".exe"))
                        || checkText.contains(QStringLiteral("gamescope"))
                        || checkText.contains(QStringLiteral("wine"))
                        || checkText.contains(QStringLiteral("proton"))
                        || checkText.contains(QStringLiteral("pressure-vessel"))
                        || checkText.contains(QStringLiteral("steam_app_"))
                        || checkText.contains(QStringLiteral("unidentified game"))
                        || runsFromAppImage(input.pid, m_procRoot);

    if (needsDeep) {
        result.iconPending = true;
        result.showFallbackText = false;
        result.source = QStringLiteral("deep-pending");
        return result;
    }

    result = resolveDesktopEntry(input);
    if (!result.iconName.isEmpty()) {
        result.source = QStringLiteral("desktop-entry");
        return result;
    }

    result = resolveThemeFallback(input);
    if (!result.iconName.isEmpty()) {
        result.source = QStringLiteral("theme");
        return result;
    }
    return result;
}

AppIdentity AppIdentityResolver::resolveDeep(const WindowIdentityInput &input) {
    AppIdentity result;
    result.stableKey = input.address;
    result.windowId = input.address;
    result.pid = input.pid;
    result.openGeneration = input.openGeneration;
    result.metadataFingerprint = input.metadataFingerprint;
    result.themeRevision = input.themeRevision;
    result.desktopIndexRevision = input.desktopIndexRevision;
    result.steamIndexRevision = input.steamIndexRevision;
    result.showFallbackText = true;
    result.source = QStringLiteral("deep-resolved");

    if (input.className.compare(QStringLiteral("gamescope"), Qt::CaseInsensitive) == 0) {
        QFile cmdline(m_procRoot + QLatin1Char('/') + QString::number(input.pid)
                      + QStringLiteral("/cmdline"));
        if (cmdline.open(QIODevice::ReadOnly)) {
            // Preserve argv boundaries: Windows executable paths often contain spaces.
            const auto arguments = cmdline.read(256 * 1024).split('\0');
            for (const auto &argument : arguments) {
                const QString path = QString::fromUtf8(argument);
                const QFileInfo executable(path);
                if (!path.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)
                    || !executable.isAbsolute() || !executable.isFile())
                    continue;
                const QString icon = ExecutableIconCache::iconForExecutable(executable.canonicalFilePath());
                if (icon.isEmpty())
                    continue;
                result.iconPath = icon;
                result.iconName = icon;
                result.displayName = input.title.isEmpty() ? executable.completeBaseName() : input.title;
                result.showFallbackText = false;
                result.source = QStringLiteral("gamescope-exe-icon");
                return result;
            }
        }
        if (!input.windowIcon.isEmpty()) {
            result.iconName = input.windowIcon;
            result.displayName = input.title;
            result.showFallbackText = false;
            result.source = QStringLiteral("window-icon");
            return result;
        }
    }

    ProcessInspector::ProcInfo proc = ProcessInspector::inspectProcess(input.pid, m_procRoot);
    QVector<qint64> ancestors = ProcessInspector::getAncestors(input.pid, 5, m_procRoot);

    QString steamAppId;
    if (proc.env.contains(QStringLiteral("SteamAppId")))
        steamAppId = proc.env.value(QStringLiteral("SteamAppId"));
    else if (proc.env.contains(QStringLiteral("SteamGameId")))
        steamAppId = proc.env.value(QStringLiteral("SteamGameId"));
    else if (proc.env.contains(QStringLiteral("STEAM_COMPAT_APP_ID")))
        steamAppId = proc.env.value(QStringLiteral("STEAM_COMPAT_APP_ID"));

    if (steamAppId.isEmpty()) {
        for (qint64 apid : ancestors) {
            auto ainfo = ProcessInspector::inspectProcess(apid, m_procRoot);
            if (ainfo.env.contains(QStringLiteral("SteamAppId"))) {
                steamAppId = ainfo.env.value(QStringLiteral("SteamAppId"));
                break;
            }
        }
    }

    if (steamAppId.isEmpty()) {
        static const QRegularExpression appidRe(QStringLiteral("steam://rungameid/(\\d+)"));
        auto match = appidRe.match(proc.cmdline);
        if (match.hasMatch())
            steamAppId = match.captured(1);
    }

    // Under xwayland-satellite the window pid is the proxy, not Wine: find
    // the process running the window's .exe and read its Steam id instead.
    const QString exeName = input.className.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)
        ? input.className
        : QString();
    const qint64 winePid = exeName.isEmpty()
        ? 0
        : WineExecutableResolver::findProcessForExe(exeName, input.pid, m_procRoot);
    if (steamAppId.isEmpty() && winePid > 0 && winePid != input.pid) {
        const auto wineProc = ProcessInspector::inspectProcess(winePid, m_procRoot);
        for (const char *key : {"SteamAppId", "SteamGameId", "STEAM_COMPAT_APP_ID"}) {
            const QString value = wineProc.env.value(QString::fromLatin1(key));
            if (!value.isEmpty() && value != QStringLiteral("0")) {
                steamAppId = value;
                break;
            }
        }
    }

    if (steamAppId.isEmpty() && !proc.cwd.isEmpty()) {
        static const QRegularExpression compatRe(QStringLiteral("steamapps/compatdata/(\\d+)"));
        auto match = compatRe.match(proc.cwd);
        if (match.hasMatch())
            steamAppId = match.captured(1);
    }

    if (!steamAppId.isEmpty()) {
        auto steamApp = m_steamIndex->getAppInfo(steamAppId);
        if (steamApp) {
            result.displayName = steamApp->name;
            result.iconPath = m_steamIndex->findIconPath(steamAppId);
            result.iconName = QStringLiteral("steam_icon_") + steamAppId;
            result.source = QStringLiteral("steam-deep");
            result.showFallbackText = result.iconPath.isEmpty();
            return result;
        }
    }

    // A running AppImage: its mounted .DirIcon, else the icon read from the
    // AppImage file itself.
    const QString appImage = proc.env.value(QStringLiteral("APPIMAGE"));
    if (!appImage.isEmpty()) {
        const QString appDir = proc.env.value(QStringLiteral("APPDIR"));
        const auto mounted = mountedDesktopIdentity(appDir, appImage, input);
        QString icon = mounted.icon;
        if (icon.isEmpty() && QDir::isAbsolutePath(appDir)) {
            const QString root = QFileInfo(appDir).canonicalFilePath();
            const QString source = root.isEmpty() || root == QStringLiteral("/") ? QString()
                : mountedFile(root, root + QStringLiteral("/.DirIcon"), 8 * 1024 * 1024);
            if (!source.isEmpty())
                icon = ExecutableIconCache::cacheIconFile(source, appImage);
        }
        if (icon.isEmpty())
            icon = ExecutableIconCache::iconForExecutable(appImage);
        if (!icon.isEmpty()) {
            result.iconPath = icon;
            result.iconName = icon;
            result.displayName = mounted.name.isEmpty()
                ? QFileInfo(appImage).completeBaseName() : mounted.name;
            result.showFallbackText = false;
            result.source = mounted.icon.isEmpty() ? QStringLiteral("appimage-icon")
                                                  : QStringLiteral("appimage-desktop");
            return result;
        }
    }

    QString exeStem = WineExecutableResolver::parseExeStem(proc.cmdline, input.className);
    if (!exeStem.isEmpty()) {
        // The icon embedded in the running .exe is authoritative; desktop
        // entries only match by a fuzzy name.
        const QString hostExe = winePid > 0
            ? WineExecutableResolver::hostExecutablePath(winePid, m_procRoot)
            : QString();
        const QString icon = ExecutableIconCache::iconForExecutable(hostExe);
        if (!icon.isEmpty()) {
            result.iconPath = icon;
            result.iconName = icon;
            result.displayName = exeStem;
            result.showFallbackText = false;
            result.source = QStringLiteral("exe-icon");
            return result;
        }
        const auto desktopSnap = m_desktopIndex ? m_desktopIndex->getEntries() : nullptr;
        if (desktopSnap) {
            for (const auto &entry : desktopSnap->entries) {
                if (entry.hidden || entry.noDisplay)
                    continue;
                if (entry.id.contains(exeStem, Qt::CaseInsensitive) || entry.name.contains(exeStem, Qt::CaseInsensitive)) {
                    result.iconName = entry.icon;
                    result.displayName = entry.name;
                    result.source = QStringLiteral("wine-desktop-match");
                    return result;
                }
            }
        }
        result.displayName = exeStem;
        result.iconName = QStringLiteral("application-x-executable");
        result.source = QStringLiteral("wine-fallback");
        return result;
    }

    {
        AppIdentity deResult = resolveDesktopEntry(input);
        if (!deResult.iconName.isEmpty()) {
            result.iconName = deResult.iconName;
            result.displayName = deResult.displayName;
            result.source = QStringLiteral("desktop-deep");
            return result;
        }
    }

    {
        AppIdentity fbResult = resolveThemeFallback(input);
        result.iconName = fbResult.iconName;
        result.displayName = fbResult.displayName;
        result.source = fbResult.source;
        return result;
    }
}

void AppIdentityResolver::onDeepResolved(const WindowIdentityInput &input, const AppIdentity &identity, quint64 generation) {
    if (generation != input.openGeneration)
        return;
    if (identity.windowId != input.address || identity.pid != input.pid)
        return;
    if (identity.metadataFingerprint != input.metadataFingerprint)
        return;
    if (identity.themeRevision != m_themeRevision)
        return;
    if (identity.desktopIndexRevision != desktopIndexRevision())
        return;
    if (identity.steamIndexRevision != steamIndexRevision())
        return;

    const QString cacheKey = input.address + QLatin1Char(':') + QString::number(input.pid)
                             + QLatin1Char(':') + input.metadataFingerprint
                             + QLatin1Char(':') + QString::number(input.themeRevision)
                             + QLatin1Char(':') + QString::number(input.desktopIndexRevision)
                             + QLatin1Char(':') + QString::number(input.steamIndexRevision)
                              + (input.windowIcon.isEmpty() ? QString() : QLatin1Char(':') + QString::number(qHash(input.windowIcon)));
    m_cache.insert(cacheKey, identity);
    emit identityResolved(input.address, identity);
}

AppIdentity AppIdentityResolver::resolveAliases(const WindowIdentityInput &input) {
    AppIdentity result;
    const QString cls = input.className.toLower().trimmed();
    const QString initCls = input.initialClass.toLower().trimmed();

    // Whole-token match so "zen" does not claim "zenity" and "code" does not
    // claim "xcode" or "codeblocks".
    const auto tokens = [](const QString &value) {
        return value.split(QRegularExpression(QStringLiteral("[^a-z0-9]+")), Qt::SkipEmptyParts);
    };
    const QStringList clsTokens = tokens(cls);
    const QStringList initTokens = tokens(initCls);
    const auto hasToken = [&](const QString &token) {
        return clsTokens.contains(token) || initTokens.contains(token);
    };

    if (cls == QStringLiteral("org.vinegarhq.sober") || initCls == QStringLiteral("org.vinegarhq.sober")) {
        result.iconName = QStringLiteral("org.vinegarhq.Sober");
        return result;
    }
    if (hasToken(QStringLiteral("zen"))) {
        result.iconName = QStringLiteral("zen-browser");
        return result;
    }
    if (hasToken(QStringLiteral("kitty"))) {
        result.iconName = QStringLiteral("kitty");
        return result;
    }
    if (hasToken(QStringLiteral("code")) || hasToken(QStringLiteral("cursor"))) {
        result.iconName = QStringLiteral("visual-studio-code");
        return result;
    }
    if (hasToken(QStringLiteral("spotify"))) {
        result.iconName = QStringLiteral("spotify");
        return result;
    }
    if (hasToken(QStringLiteral("discord"))) {
        result.iconName = QStringLiteral("discord");
        return result;
    }
    if (hasToken(QStringLiteral("obsidian"))) {
        result.iconName = QStringLiteral("obsidian");
        return result;
    }
    if (hasToken(QStringLiteral("obs")) || hasToken(QStringLiteral("obsproject"))) {
        result.iconName = QStringLiteral("com.obsproject.Studio");
        return result;
    }
    return result;
}

AppIdentity AppIdentityResolver::resolveSteamAppId(const WindowIdentityInput &input) {
    AppIdentity result;
    const QString cls = input.className;
    if (cls == QStringLiteral("steam_app_default")) {
        result.iconPending = true;
        result.showFallbackText = false;
        return result;
    }

    static const QRegularExpression re(QStringLiteral("^steam_app_(\\d+)$"));
    const auto match = re.match(cls);
    if (match.hasMatch()) {
        const QString appId = match.captured(1);
        result.iconName = QStringLiteral("steam_icon_") + appId;
        result.iconPath = m_steamIndex->findIconPath(appId);
        if (!result.iconPath.isEmpty())
            result.showFallbackText = false;
        if (!input.title.isEmpty())
            result.displayName = input.title;
        return result;
    }
    return result;
}

AppIdentity AppIdentityResolver::resolveDesktopEntry(const WindowIdentityInput &input, int minScore) {
    AppIdentity result;
    if (!m_desktopIndex)
        return result;

    const QString cls = input.className.toLower();
    const QString initCls = input.initialClass.toLower();
    const QString title = input.title.toLower();
    int bestScore = 0;
    QString bestIcon;
    QString bestName;

    auto desktopSnap = m_desktopIndex->getEntries();
    for (const auto &entry : desktopSnap->entries) {
        if (entry.hidden || entry.noDisplay)
            continue;
        const QString entryId = entry.id.toLower();
        const QString entryName = entry.name.toLower();
        const QString wmClass = entry.startupWmClass.toLower();
        const int score = astrea_desktop_identity_score(
            desktopIdentityView(cls), desktopIdentityView(initCls), desktopIdentityView(title),
            desktopIdentityView(entryId), desktopIdentityView(entryName), desktopIdentityView(wmClass),
            input.className == QStringLiteral("org.quickshell"));

        if (score > bestScore) {
            bestScore = score;
            bestIcon = entry.icon;
            bestName = entry.name;
        }
    }

    if (bestScore >= minScore && !bestIcon.isEmpty()) {
        result.iconName = bestIcon;
        result.displayName = bestName;
    }
    return result;
}

AppIdentity AppIdentityResolver::resolveThemeFallback(const WindowIdentityInput &input) {
    AppIdentity result;
    const QString cls = input.className;
    if (cls == QStringLiteral("org.quickshell")) {
        result.iconName = QStringLiteral("application-x-executable");
        return result;
    }
    if (cls.contains(QStringLiteral("steam"), Qt::CaseInsensitive)
        && !cls.contains(QStringLiteral("steam_app_"))) {
        result.iconName = QStringLiteral("steam");
        return result;
    }
    if (!cls.isEmpty()) {
        result.iconName = cls.toLower();
        return result;
    }
    if (!input.title.isEmpty()) {
        result.iconName = input.title.toLower().replace(QLatin1Char(' '), QLatin1Char('-'));
        return result;
    }
    return result;
}
