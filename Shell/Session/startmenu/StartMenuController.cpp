#include "startmenu/StartMenuController.hpp"

#include "apps/DesktopEntryCatalog.hpp"
#include "launch/ApplicationLauncher.hpp"

#include <QCollator>
#include <QDBusConnection>
#include <QDirIterator>
#include <QMimeDatabase>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <memory>
#include <utility>
#include <pwd.h>
#include <unistd.h>

namespace {

QString localized(const QHash<QString, QString> &values, const QString &fallback)
{
    if (values.isEmpty())
        return fallback;
    const QString locale = QLocale::system().name();
    if (const auto it = values.constFind(locale); it != values.cend() && !it->isEmpty())
        return *it;
    const QString language = locale.section(QLatin1Char('_'), 0, 0);
    if (const auto it = values.constFind(language); it != values.cend() && !it->isEmpty())
        return *it;
    return fallback;
}

QStringList currentDesktops()
{
    QStringList desktops;
    const QString value = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    for (const QString &part : value.split(QLatin1Char(':'), Qt::SkipEmptyParts))
        desktops.append(part.trimmed().toLower());
    return desktops;
}

bool visibleHere(const DesktopEntryRecord &record, const QStringList &desktops)
{
    // Shell catalog entries have no source file and launch inside the shell.
    if (record.noDisplay || record.hidden || (record.exec.isEmpty() && !record.sourceFilePath.isEmpty()))
        return false;
    const auto matches = [&desktops](const QStringList &list) {
        for (const QString &entry : list) {
            if (desktops.contains(entry.toLower()))
                return true;
        }
        return false;
    };
    if (!record.onlyShowIn.isEmpty() && !matches(record.onlyShowIn))
        return false;
    return record.notShowIn.isEmpty() || !matches(record.notShowIn);
}

// Lower case without accents, so "musica" finds "Música".
QString folded(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString result;
    result.reserve(decomposed.size());
    for (const QChar ch : decomposed) {
        if (ch.category() != QChar::Mark_NonSpacing)
            result.append(ch.toLower());
    }
    return result;
}

QString indexLetter(const QString &name)
{
    const QString key = folded(name).trimmed();
    if (key.isEmpty() || !key.at(0).isLetter())
        return QStringLiteral("#");
    return key.left(1).toUpper();
}

QString defaultStatePath()
{
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.local/state");
    return base + QStringLiteral("/AstreaOS/startmenu.json");
}

} // namespace

QString startMenuCategory(const QStringList &categories)
{
    const auto has = [&categories](std::initializer_list<const char *> names) {
        for (const char *name : names) {
            if (categories.contains(QLatin1StringView(name), Qt::CaseInsensitive))
                return true;
        }
        return false;
    };
    // The freedesktop main categories, in the order a multi-category app
    // is filed under (a game that is also a utility is a game).
    if (has({"Game"}))
        return QStringLiteral("games");
    if (has({"Development"}))
        return QStringLiteral("development");
    if (has({"Graphics"}))
        return QStringLiteral("graphics");
    if (has({"AudioVideo", "Audio", "Video"}))
        return QStringLiteral("multimedia");
    if (has({"Office"}))
        return QStringLiteral("office");
    if (has({"Network"}))
        return QStringLiteral("internet");
    if (has({"Education"}))
        return QStringLiteral("education");
    if (has({"Science"}))
        return QStringLiteral("science");
    if (has({"Settings"}))
        return QStringLiteral("settings");
    if (has({"System"}))
        return QStringLiteral("system");
    if (has({"Utility"}))
        return QStringLiteral("utilities");
    return QStringLiteral("other");
}

StartMenuController::StartMenuController(DesktopEntryCatalog *catalog,
                                         ApplicationLauncher *launcher, QObject *parent)
    : QObject(parent), m_catalog(catalog), m_launcher(launcher), m_statePath(defaultStatePath())
{
    m_closeTimer.setSingleShot(true);
    connect(&m_closeTimer, &QTimer::timeout, this, [this] {
        if (m_open || !m_surfaceVisible)
            return;
        m_surfaceVisible = false;
        emit surfaceVisibleChanged();
    });
    if (m_catalog) {
        connect(m_catalog, &DesktopEntryCatalog::indexUpdated, this,
                &StartMenuController::rebuildApps);
    }
    if (m_launcher) {
        connect(m_launcher, &ApplicationLauncher::launchFailed, this,
                [this](const QString &, const QString &error) { emit launchFailed(error); });
    }
    rebuildApps();
}

void StartMenuController::setStatePath(const QString &path)
{
    m_statePath = path;
    m_stateLoaded = false;
    loadState();
}

void StartMenuController::setDefaultPins(const QStringList &pins)
{
    loadState();
    if (m_pinsSeeded)
        return;
    m_pinsSeeded = true;
    QStringList next;
    for (const QString &pin : pins) {
        if (m_appIndex.contains(pin) && !next.contains(pin))
            next.append(pin);
    }
    m_pins = next;
    saveState();
    emit pinnedChanged();
}

void StartMenuController::show()
{
    refreshFileIndex();
    loadState();
    m_closeTimer.stop();
    if (!m_surfaceVisible) {
        m_surfaceVisible = true;
        emit surfaceVisibleChanged();
    }
    if (!m_open) {
        m_open = true;
        emit openChanged();
    }
    QTimer::singleShot(0, this, [this] { emit focusRequested(); });
}

void StartMenuController::close()
{
    if (!m_open && !m_surfaceVisible)
        return;
    if (m_open) {
        m_open = false;
        emit openChanged();
    }
    m_closeTimer.start(m_closeAnimationMs);
}

void StartMenuController::toggle()
{
    m_open ? close() : show();
}

void StartMenuController::rebuildApps()
{
    m_apps.clear();
    m_appIndex.clear();
    if (m_catalog) {
        const auto snapshot = m_catalog->snapshot();
        const QStringList desktops = currentDesktops();
        QList<QVariantMap> rows;
        QSet<QString> seen;
        if (snapshot) {
            for (const DesktopEntryRecord &record : snapshot->entries) {
                if (!visibleHere(record, desktops) || seen.contains(record.desktopFileName))
                    continue;
                seen.insert(record.desktopFileName);
                const QString name = localized(record.localizedNames, record.name);
                if (name.isEmpty())
                    continue;
                QStringList keywords = record.keywords;
                const QString locale = QLocale::system().name();
                keywords += record.localizedKeywords.value(locale);
                keywords += record.localizedKeywords.value(locale.section(QLatin1Char('_'), 0, 0));
                rows.append(QVariantMap{
                    {QStringLiteral("id"), record.desktopFileName},
                    {QStringLiteral("name"), name},
                    {QStringLiteral("genericName"),
                     localized(record.localizedGenericNames, record.genericName)},
                    {QStringLiteral("comment"), localized(record.localizedComments, record.comment)},
                    {QStringLiteral("icon"), record.icon},
                    {QStringLiteral("category"), startMenuCategory(record.categories)},
                    {QStringLiteral("letter"), indexLetter(name)},
                    {QStringLiteral("search"), folded(name + QLatin1Char(' ')
                         + record.genericName + QLatin1Char(' ') + keywords.join(QLatin1Char(' '))
                         + QLatin1Char(' ') + record.desktopFileName)
                         .replace(QLatin1Char(';'), QLatin1Char(' '))},
                });
            }
        }
        QCollator collator(QLocale::system());
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        collator.setNumericMode(true);
        std::sort(rows.begin(), rows.end(), [&collator](const QVariantMap &a, const QVariantMap &b) {
            const QString la = a.value(QStringLiteral("letter")).toString();
            const QString lb = b.value(QStringLiteral("letter")).toString();
            // "#" (digits, symbols) first, like Windows.
            if ((la == QStringLiteral("#")) != (lb == QStringLiteral("#")))
                return la == QStringLiteral("#");
            return collator.compare(a.value(QStringLiteral("name")).toString(),
                                    b.value(QStringLiteral("name")).toString()) < 0;
        });
        for (const QVariantMap &row : rows) {
            m_appIndex.insert(row.value(QStringLiteral("id")).toString(), m_apps.size());
            m_apps.append(row);
        }
    }
    emit appsChanged();
    emit launchpadAppsChanged();
    emit pinnedChanged();
    emit recentChanged();
}

QVariantMap StartMenuController::appFor(const QString &desktopFileName) const
{
    const int index = m_appIndex.value(desktopFileName, -1);
    return index >= 0 ? m_apps.at(index).toMap() : QVariantMap{};
}

QVariantList StartMenuController::apps() const
{
    if (m_hidden.isEmpty())
        return m_apps;
    QVariantList result;
    result.reserve(m_apps.size());
    for (const QVariant &app : m_apps) {
        if (!m_hidden.contains(app.toMap().value(QStringLiteral("id")).toString()))
            result.append(app);
    }
    return result;
}

QVariantList StartMenuController::hiddenApps() const
{
    QVariantList result;
    for (const QVariant &app : m_apps) {
        if (m_hidden.contains(app.toMap().value(QStringLiteral("id")).toString()))
            result.append(app);
    }
    return result;
}

bool StartMenuController::isHidden(const QString &desktopFileName) const
{
    return m_hidden.contains(desktopFileName);
}

void StartMenuController::setHidden(const QString &desktopFileName, bool hidden)
{
    loadState();
    if (hidden == m_hidden.contains(desktopFileName)
        || (hidden && !m_appIndex.contains(desktopFileName)))
        return;
    if (hidden)
        m_hidden.append(desktopFileName);
    else
        m_hidden.removeAll(desktopFileName);
    if (!saveState()) {
        if (hidden)
            m_hidden.removeAll(desktopFileName);
        else
            m_hidden.append(desktopFileName);
        return;
    }
    emit hiddenChanged();
    emit appsChanged();
    emit launchpadAppsChanged();
    emit recentChanged();
    emit pinnedChanged();
}

QVariantList StartMenuController::actions(const QString &desktopFileName) const
{
    QVariantList result;
    if (!m_catalog)
        return result;
    const auto record = m_catalog->findByDesktopFileName(desktopFileName);
    if (!record)
        return result;
    const QLocale locale;
    for (const DesktopEntryAction &action : record->actions) {
        QString name = action.name;
        for (const QString &key : {locale.name(), locale.name().section(QLatin1Char('_'), 0, 0)}) {
            if (action.localizedNames.contains(key)) {
                name = action.localizedNames.value(key);
                break;
            }
        }
        if (name.isEmpty() || action.exec.isEmpty())
            continue;
        result.append(QVariantMap{{QStringLiteral("id"), action.id},
                                  {QStringLiteral("name"), name},
                                  {QStringLiteral("icon"), action.icon}});
    }
    return result;
}

void StartMenuController::launchAction(const QString &desktopFileName, const QString &actionId)
{
    if (!m_catalog || !m_launcher)
        return;
    const auto record = m_catalog->findByDesktopFileName(desktopFileName);
    if (!record)
        return;
    for (const DesktopEntryAction &action : record->actions) {
        if (action.id != actionId || action.exec.isEmpty())
            continue;
        m_launcher->launchDesktop(ApplicationLaunchRequest{
            record->id, record->desktopFileName, action.exec, record->name,
            action.icon.isEmpty() ? record->icon : action.icon, record->sourceFilePath});
        recordLaunch(desktopFileName);
        close();
        return;
    }
}

void StartMenuController::showInFiles(const QString &desktopFileName)
{
    if (!m_catalog)
        return;
    const auto record = m_catalog->findByDesktopFileName(desktopFileName);
    if (!record)
        return;
    // An AppImage or a loose executable is what the user thinks of as the
    // app; packaged apps only have their .desktop file.
    QString target = record->sourceFilePath;
    const QStringList exec = QProcess::splitCommand(record->exec);
    for (const QString &word : exec) {
        if (word.contains(QLatin1Char('=')) && !word.startsWith(QLatin1Char('/')))
            continue; // env KEY=value prefixes
        if (word == QStringLiteral("env"))
            continue;
        const QFileInfo info(word);
        if (info.isAbsolute() && info.isFile()
            && !info.absolutePath().startsWith(QStringLiteral("/usr/")))
            target = info.absoluteFilePath();
        break;
    }
    if (target.isEmpty())
        return;
    close();
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("/org/freedesktop/FileManager1"),
        QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("ShowItems"));
    call << QStringList{QUrl::fromLocalFile(target).toString()} << QString();
    if (!QDBusConnection::sessionBus().send(call))
        QProcess::startDetached(QStringLiteral("xdg-open"), {QFileInfo(target).absolutePath()});
}

StartMenuController::~StartMenuController()
{
    if (m_indexThread) {
        m_indexThread->requestInterruption();
        m_indexThread->wait();
    }
}

void StartMenuController::refreshFileIndex()
{
    if (m_indexThread
        || (m_indexedAt.isValid() && m_indexedAt.secsTo(QDateTime::currentDateTime()) < 60))
        return;
    auto result = std::make_shared<QVector<IndexedFile>>();
    m_indexThread = QThread::create([result] {
        // The user folders, a few levels deep: enough to find documents,
        // downloads and media by name without crawling the whole home.
        constexpr int kMaximumFiles = 40000;
        constexpr int kMaximumDepth = 4;
        QStringList roots;
        for (const auto location : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation,
                                    QStandardPaths::DownloadLocation, QStandardPaths::PicturesLocation,
                                    QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) {
            const QString path = QStandardPaths::writableLocation(location);
            if (!path.isEmpty() && path != QDir::homePath() && !roots.contains(path))
                roots.append(path);
        }
        QThread *self = QThread::currentThread();
        for (const QString &rootPath : roots) {
            const int rootDepth = rootPath.count(QLatin1Char('/'));
            QDirIterator it(rootPath, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                            QDirIterator::Subdirectories);
            while (it.hasNext() && result->size() < kMaximumFiles) {
                if (self->isInterruptionRequested())
                    return;
                const QString path = it.next();
                if (path.count(QLatin1Char('/')) - rootDepth > kMaximumDepth
                    || path.contains(QStringLiteral("/.")) || path.contains(QStringLiteral("/node_modules/")))
                    continue;
                const QString name = it.fileName();
                result->append({name, name.toCaseFolded(), path});
            }
        }
    });
    // If the controller is destroyed during indexing, its destructor waits
    // for the thread and QObject ownership reclaims it even without a
    // queued finished callback.
    m_indexThread->setParent(this);
    connect(m_indexThread, &QThread::finished, this, [this, result] {
        m_indexThread->deleteLater();
        m_indexThread = nullptr;
        m_files = std::move(*result);
        m_indexedAt = QDateTime::currentDateTime();
        ++m_fileIndexRevision;
        emit fileIndexChanged();
    });
    m_indexThread->start(QThread::LowPriority);
}

QVariantList StartMenuController::searchFiles(const QString &query, int limit) const
{
    QVariantList result;
    const QString needle = query.trimmed().toCaseFolded();
    if (needle.size() < 2 || limit <= 0)
        return result;
    QList<QPair<int, const IndexedFile *>> scored;
    for (const IndexedFile &file : m_files) {
        const int at = file.folded.indexOf(needle);
        if (at < 0)
            continue;
        // Prefix matches first, then word starts, then the rest; shorter
        // names (closer to the query) before longer ones.
        const bool wordStart = at > 0 && !file.folded.at(at - 1).isLetterOrNumber();
        scored.append({(at == 0 ? 0 : wordStart ? 1 : 2) * 1000 + qMin(999, int(file.name.size())), &file});
    }
    std::stable_sort(scored.begin(), scored.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });
    static const QMimeDatabase mimes;
    const QString home = QDir::homePath();
    for (const auto &entry : scored) {
        if (result.size() >= limit)
            break;
        const IndexedFile &file = *entry.second;
        const QFileInfo info(file.path);
        if (!info.exists())
            continue;
        QString folder = info.absolutePath();
        if (folder.startsWith(home))
            folder.replace(0, home.size(), QStringLiteral("~"));
        const QMimeType mime = info.isDir() ? mimes.mimeTypeForName(QStringLiteral("inode/directory"))
                                            : mimes.mimeTypeForFile(info, QMimeDatabase::MatchExtension);
        result.append(QVariantMap{{QStringLiteral("name"), file.name},
                                  {QStringLiteral("path"), file.path},
                                  {QStringLiteral("folder"), folder},
                                  {QStringLiteral("icon"), mime.iconName()},
                                  {QStringLiteral("fallbackIcon"), mime.genericIconName()}});
    }
    return result;
}

void StartMenuController::openFile(const QString &path)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return;
    close();
    QProcess::startDetached(QStringLiteral("xdg-open"), {path});
}

QVariantList StartMenuController::launchpadApps() const
{
    QSet<QString> inFolder;
    for (const Folder &entry : m_folders) {
        for (const QString &app : entry.apps)
            inFolder.insert(app);
    }
    QVariantList ordered;
    ordered.reserve(m_apps.size());
    QSet<QString> placed;
    const auto place = [&](const QString &id) {
        if (placed.contains(id))
            return;
        placed.insert(id);
        if (id.startsWith(QStringLiteral("folder:"))) {
            for (const Folder &entry : m_folders) {
                if (entry.id != id)
                    continue;
                QVariantList children;
                for (const QString &app : entry.apps) {
                    if (!m_hidden.contains(app) && m_appIndex.contains(app))
                        children.append(appFor(app));
                }
                if (!children.isEmpty()) {
                    ordered.append(QVariantMap{{QStringLiteral("id"), entry.id},
                                               {QStringLiteral("folder"), true},
                                               {QStringLiteral("name"), entry.name},
                                               {QStringLiteral("apps"), children}});
                }
                break;
            }
            return;
        }
        if (inFolder.contains(id) || m_hidden.contains(id))
            return;
        const auto it = m_appIndex.constFind(id);
        if (it != m_appIndex.cend())
            ordered.append(m_apps.at(it.value()));
    };
    for (const QString &id : m_launchpadOrder)
        place(id);
    for (const Folder &entry : m_folders)
        place(entry.id);
    for (const QVariant &app : m_apps)
        place(app.toMap().value(QStringLiteral("id")).toString());
    return ordered;
}

StartMenuController::Folder *StartMenuController::folder(const QString &id)
{
    for (Folder &entry : m_folders) {
        if (entry.id == id)
            return &entry;
    }
    return nullptr;
}

QStringList StartMenuController::launchpadOrderIds() const
{
    QStringList order;
    for (const QVariant &entry : launchpadApps())
        order.append(entry.toMap().value(QStringLiteral("id")).toString());
    return order;
}

bool StartMenuController::commitLaunchpad(QStringList order, QList<Folder> folders)
{
    m_launchpadOrder.swap(order);
    m_folders.swap(folders);
    if (!saveState()) {
        m_launchpadOrder.swap(order);
        m_folders.swap(folders);
        return false;
    }
    emit launchpadAppsChanged();
    return true;
}

QString StartMenuController::createFolder(const QString &desktopFileName, const QString &targetId,
                                          const QString &name)
{
    loadState();
    if (desktopFileName == targetId || !m_appIndex.contains(desktopFileName))
        return {};
    QStringList order = launchpadOrderIds();
    QList<Folder> folders = m_folders;
    if (targetId.startsWith(QStringLiteral("folder:"))) {
        for (Folder &entry : folders) {
            if (entry.id == targetId && !entry.apps.contains(desktopFileName))
                entry.apps.append(desktopFileName);
        }
        order.removeAll(desktopFileName);
        return commitLaunchpad(order, folders) ? targetId : QString();
    }
    const qsizetype at = order.indexOf(targetId);
    if (at < 0 || !m_appIndex.contains(targetId))
        return {};
    QString id;
    for (int n = 1; id.isEmpty() || std::any_of(folders.cbegin(), folders.cend(),
                                                  [&id](const Folder &f) { return f.id == id; }); ++n)
        id = QStringLiteral("folder:%1").arg(n);
    folders.append({id, name.trimmed(), {targetId, desktopFileName}});
    order[at] = id;
    order.removeAll(desktopFileName);
    return commitLaunchpad(order, folders) ? id : QString();
}

void StartMenuController::removeFromFolder(const QString &desktopFileName)
{
    loadState();
    QStringList order = launchpadOrderIds();
    QList<Folder> folders = m_folders;
    for (qsizetype index = 0; index < folders.size(); ++index) {
        Folder &entry = folders[index];
        if (!entry.apps.removeAll(desktopFileName))
            continue;
        qsizetype at = order.indexOf(entry.id);
        if (at < 0)
            at = order.size() - 1;
        order.insert(at + 1, desktopFileName);
        if (entry.apps.size() <= 1) {
            // One app left: the folder becomes that app.
            if (at >= 0 && at < order.size() && order.at(at) == entry.id) {
                if (entry.apps.isEmpty())
                    order.removeAt(at);
                else
                    order[at] = entry.apps.first();
            }
            folders.removeAt(index);
        }
        commitLaunchpad(order, folders);
        return;
    }
}

void StartMenuController::renameFolder(const QString &folderId, const QString &name)
{
    loadState();
    Folder *entry = folder(folderId);
    if (!entry || entry->name == name.trimmed())
        return;
    const QString previous = std::exchange(entry->name, name.trimmed());
    if (!saveState()) {
        entry->name = previous;
        return;
    }
    emit launchpadAppsChanged();
}

void StartMenuController::moveInFolder(const QString &folderId, const QString &desktopFileName,
                                       int targetIndex)
{
    loadState();
    Folder *entry = folder(folderId);
    if (!entry)
        return;
    const qsizetype from = entry->apps.indexOf(desktopFileName);
    if (from < 0 || targetIndex < 0 || targetIndex >= entry->apps.size() || from == targetIndex)
        return;
    entry->apps.move(from, targetIndex);
    if (!saveState()) {
        entry->apps.move(targetIndex, from);
        return;
    }
    emit launchpadAppsChanged();
}

void StartMenuController::moveLaunchpadApp(const QString &desktopFileName, int targetIndex)
{
    loadState();
    const QVariantList apps = launchpadApps();
    if (targetIndex < 0 || targetIndex >= apps.size())
        return;

    QStringList order;
    order.reserve(apps.size());
    for (const QVariant &app : apps)
        order.append(app.toMap().value(QStringLiteral("id")).toString());
    const qsizetype sourceIndex = order.indexOf(desktopFileName);
    if (sourceIndex < 0 || sourceIndex == targetIndex)
        return;

    order.move(sourceIndex, targetIndex);
    m_launchpadOrder.swap(order);
    if (!saveState()) {
        m_launchpadOrder.swap(order);
        return;
    }
    emit launchpadAppsChanged();
}

QVariantList StartMenuController::pinned() const
{
    QVariantList result;
    for (const QString &pin : m_pins) {
        const QVariantMap app = appFor(pin);
        if (!app.isEmpty() && !m_hidden.contains(pin))
            result.append(app);
    }
    return result;
}

QVariantList StartMenuController::recent() const
{
    QVariantList result;
    const QDateTime now = QDateTime::currentDateTime();
    for (const RecentEntry &entry : m_recent) {
        QVariantMap app = appFor(entry.desktopFileName);
        if (app.isEmpty() || m_hidden.contains(entry.desktopFileName))
            continue;
        app.insert(QStringLiteral("launchedAt"), entry.launchedAt);
        app.insert(QStringLiteral("secondsAgo"), entry.launchedAt.secsTo(now));
        result.append(app);
    }
    return result;
}

QVariantList StartMenuController::search(const QString &query) const
{
    const QString needle = folded(query).trimmed();
    if (needle.isEmpty())
        return apps();
    QList<QPair<int, QVariantMap>> scored;
    for (const QVariant &value : m_apps) {
        const QVariantMap app = value.toMap();
        if (m_hidden.contains(app.value(QStringLiteral("id")).toString()))
            continue;
        const QString name = folded(app.value(QStringLiteral("name")).toString());
        int score = -1;
        if (name.startsWith(needle))
            score = 0;
        else if (name.contains(QLatin1Char(' ') + needle))
            score = 1;
        else if (name.contains(needle))
            score = 2;
        else if (needle.size() >= 3
                 && (QLatin1Char(' ') + app.value(QStringLiteral("search")).toString())
                        .contains(QLatin1Char(' ') + needle))
            score = 3;
        if (score >= 0)
            scored.append({score, app});
    }
    std::stable_sort(scored.begin(), scored.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });
    QVariantList result;
    for (const auto &entry : scored)
        result.append(entry.second);
    return result;
}

void StartMenuController::launch(const QString &desktopFileName)
{
    if (!m_catalog || !m_launcher)
        return;
    const auto record = m_catalog->findByDesktopFileName(desktopFileName);
    if (!record.has_value()) {
        emit launchFailed(QStringLiteral("unknown application %1").arg(desktopFileName));
        return;
    }
    m_launcher->launchDesktop(ApplicationLaunchRequest{
        record->id, record->desktopFileName, record->exec, record->name, record->icon,
        record->sourceFilePath});
    recordLaunch(desktopFileName);
    close();
}

void StartMenuController::recordLaunch(const QString &desktopFileName)
{
    loadState();
    m_recent.erase(std::remove_if(m_recent.begin(), m_recent.end(),
                                  [&desktopFileName](const RecentEntry &entry) {
                                      return entry.desktopFileName == desktopFileName;
                                  }),
                   m_recent.end());
    m_recent.prepend({desktopFileName, QDateTime::currentDateTime()});
    while (m_recent.size() > kMaximumRecent)
        m_recent.removeLast();
    saveState();
    emit recentChanged();
}

bool StartMenuController::isPinned(const QString &desktopFileName) const
{
    return m_pins.contains(desktopFileName);
}

void StartMenuController::setPinned(const QString &desktopFileName, bool pinned)
{
    loadState();
    if (pinned == m_pins.contains(desktopFileName) || !m_appIndex.contains(desktopFileName))
        return;
    if (pinned) {
        if (m_pins.size() >= kMaximumPins)
            return;
        m_pins.append(desktopFileName);
    } else {
        m_pins.removeAll(desktopFileName);
    }
    m_pinsSeeded = true;
    saveState();
    emit pinnedChanged();
}

void StartMenuController::movePin(const QString &desktopFileName, int targetIndex)
{
    const int from = m_pins.indexOf(desktopFileName);
    if (from < 0)
        return;
    const int to = std::clamp(targetIndex, 0, int(m_pins.size()) - 1);
    if (from == to)
        return;
    m_pins.move(from, to);
    saveState();
    emit pinnedChanged();
}

void StartMenuController::placePin(const QString &desktopFileName, const QString &target)
{
    const auto index = m_pins.indexOf(target);
    if (index >= 0)
        movePin(desktopFileName, int(index));
}

void StartMenuController::moveFooterShortcut(const QString &shortcut, int targetIndex)
{
    loadState();
    const auto from = m_footerShortcuts.indexOf(shortcut);
    if (from < 0 || targetIndex < 0 || targetIndex >= m_footerShortcuts.size()
        || from == targetIndex)
        return;

    m_footerShortcuts.move(from, targetIndex);
    if (!saveState()) {
        m_footerShortcuts.move(targetIndex, from);
        return;
    }
    emit footerShortcutsChanged();
}

void StartMenuController::clearRecent()
{
    if (m_recent.isEmpty())
        return;
    m_recent.clear();
    saveState();
    emit recentChanged();
}

void StartMenuController::power(const QString &action)
{
    QString program;
    QStringList arguments;
    if (action == QStringLiteral("lock")) {
        program = QStringLiteral("loginctl");
        arguments = {QStringLiteral("lock-session")};
    } else if (action == QStringLiteral("sleep")) {
        program = QStringLiteral("systemctl");
        arguments = {QStringLiteral("suspend")};
    } else if (action == QStringLiteral("restart")) {
        program = QStringLiteral("systemctl");
        arguments = {QStringLiteral("reboot")};
    } else if (action == QStringLiteral("shutdown")) {
        program = QStringLiteral("systemctl");
        arguments = {QStringLiteral("poweroff")};
    } else if (action == QStringLiteral("logout")) {
        const QString session = qEnvironmentVariable("XDG_SESSION_ID");
        if (session.isEmpty())
            return;
        program = QStringLiteral("loginctl");
        arguments = {QStringLiteral("terminate-session"), session};
    } else {
        return;
    }
    close();
    QProcess::startDetached(program, arguments);
}

void StartMenuController::openSettings()
{
    if (m_settingsHook)
        m_settingsHook();
    close();
}

void StartMenuController::openFolder(const QString &folder)
{
    QStandardPaths::StandardLocation location = QStandardPaths::HomeLocation;
    if (folder == QStringLiteral("documents"))
        location = QStandardPaths::DocumentsLocation;
    else if (folder == QStringLiteral("downloads"))
        location = QStandardPaths::DownloadLocation;
    else if (folder == QStringLiteral("pictures"))
        location = QStandardPaths::PicturesLocation;
    else if (folder == QStringLiteral("music"))
        location = QStandardPaths::MusicLocation;
    else if (folder == QStringLiteral("videos"))
        location = QStandardPaths::MoviesLocation;
    const QString path = QStandardPaths::writableLocation(location);
    close();
    QProcess::startDetached(QStringLiteral("xdg-open"), {path});
}

QString StartMenuController::userName() const
{
    if (const passwd *entry = getpwuid(getuid())) {
        const QString gecos = QString::fromLocal8Bit(entry->pw_gecos).section(QLatin1Char(','), 0, 0);
        if (!gecos.trimmed().isEmpty())
            return gecos.trimmed();
        return QString::fromLocal8Bit(entry->pw_name);
    }
    return qEnvironmentVariable("USER");
}

QString StartMenuController::userAvatar() const
{
    for (const QString &candidate : {QDir::homePath() + QStringLiteral("/.face"),
                                     QDir::homePath() + QStringLiteral("/.face.icon"),
                                     QStringLiteral("/var/lib/AccountsService/icons/")
                                         + qEnvironmentVariable("USER")}) {
        if (QFileInfo(candidate).isReadable())
            return QUrl::fromLocalFile(candidate).toString();
    }
    return {};
}

void StartMenuController::loadState()
{
    if (m_stateLoaded)
        return;
    m_stateLoaded = true;
    m_pins.clear();
    m_recent.clear();
    const QStringList defaultShortcuts{QStringLiteral("documents"), QStringLiteral("home"),
                                       QStringLiteral("settings"), QStringLiteral("power")};
    const QStringList previousShortcuts = std::exchange(m_footerShortcuts, defaultShortcuts);
    const QStringList previousOrder = std::exchange(m_launchpadOrder, QStringList{});
    m_pinsSeeded = false;
    QFile file(m_statePath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) {
        if (previousShortcuts != m_footerShortcuts)
            emit footerShortcutsChanged();
        if (!previousOrder.isEmpty())
            emit launchpadAppsChanged();
        return;
    }
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    QStringList shortcuts;
    for (const QJsonValue &value : object.value(QStringLiteral("footerShortcuts")).toArray()) {
        const QString shortcut = value.toString();
        if (defaultShortcuts.contains(shortcut) && !shortcuts.contains(shortcut))
            shortcuts.append(shortcut);
    }
    for (const QString &shortcut : defaultShortcuts) {
        if (!shortcuts.contains(shortcut))
            shortcuts.append(shortcut);
    }
    m_footerShortcuts = shortcuts;
    if (previousShortcuts != m_footerShortcuts)
        emit footerShortcutsChanged();
    if (object.contains(QStringLiteral("pins"))) {
        m_pinsSeeded = true;
        for (const QJsonValue &value : object.value(QStringLiteral("pins")).toArray()) {
            const QString pin = value.toString();
            if (!pin.isEmpty() && !m_pins.contains(pin) && m_pins.size() < kMaximumPins)
                m_pins.append(pin);
        }
    }
    m_folders.clear();
    for (const QJsonValue &value : object.value(QStringLiteral("folders")).toArray()) {
        const QJsonObject entry = value.toObject();
        Folder folder{entry.value(QStringLiteral("id")).toString(),
                      entry.value(QStringLiteral("name")).toString(), {}};
        for (const QJsonValue &app : entry.value(QStringLiteral("apps")).toArray()) {
            if (!app.toString().isEmpty() && !folder.apps.contains(app.toString()))
                folder.apps.append(app.toString());
        }
        if (folder.id.startsWith(QStringLiteral("folder:")) && !folder.apps.isEmpty())
            m_folders.append(folder);
    }
    const QStringList previousHidden = std::exchange(m_hidden, QStringList{});
    for (const QJsonValue &value : object.value(QStringLiteral("hidden")).toArray()) {
        const QString id = value.toString();
        if (!id.isEmpty() && !m_hidden.contains(id))
            m_hidden.append(id);
    }
    if (m_hidden != previousHidden) {
        emit hiddenChanged();
        emit appsChanged();
    }
    for (const QJsonValue &value : object.value(QStringLiteral("launchpadOrder")).toArray()) {
        const QString id = value.toString();
        if (!id.isEmpty())
            m_launchpadOrder.append(id);
    }
    if (m_launchpadOrder != previousOrder)
        emit launchpadAppsChanged();
    for (const QJsonValue &value : object.value(QStringLiteral("recent")).toArray()) {
        const QJsonObject entry = value.toObject();
        const QString id = entry.value(QStringLiteral("id")).toString();
        const QDateTime at = QDateTime::fromString(entry.value(QStringLiteral("at")).toString(),
                                                   Qt::ISODate);
        if (!id.isEmpty() && at.isValid() && m_recent.size() < kMaximumRecent)
            m_recent.append({id, at});
    }
}

bool StartMenuController::saveState() const
{
    QJsonArray recent;
    for (const RecentEntry &entry : m_recent) {
        recent.append(QJsonObject{{QStringLiteral("id"), entry.desktopFileName},
                                  {QStringLiteral("at"), entry.launchedAt.toString(Qt::ISODate)}});
    }
    QJsonObject object{{QStringLiteral("pins"), QJsonArray::fromStringList(m_pins)},
                       {QStringLiteral("recent"), recent},
                       {QStringLiteral("footerShortcuts"), QJsonArray::fromStringList(m_footerShortcuts)}};
    if (!m_launchpadOrder.isEmpty())
        object.insert(QStringLiteral("launchpadOrder"), QJsonArray::fromStringList(m_launchpadOrder));
    if (!m_hidden.isEmpty())
        object.insert(QStringLiteral("hidden"), QJsonArray::fromStringList(m_hidden));
    if (!m_folders.isEmpty()) {
        QJsonArray folders;
        for (const Folder &entry : m_folders) {
            folders.append(QJsonObject{{QStringLiteral("id"), entry.id},
                                       {QStringLiteral("name"), entry.name},
                                       {QStringLiteral("apps"), QJsonArray::fromStringList(entry.apps)}});
        }
        object.insert(QStringLiteral("folders"), folders);
    }
    QDir().mkpath(QFileInfo(m_statePath).absolutePath());
    QSaveFile file(m_statePath);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Indented);
    return file.write(data) == data.size() && file.commit();
}
