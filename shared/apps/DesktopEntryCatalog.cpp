#include "apps/DesktopEntryCatalog.hpp"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QReadLocker>
#include <QSet>
#include <QWriteLocker>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>

extern "C" {
struct DesktopCatalogIndex;
DesktopCatalogIndex *astrea_desktop_catalog_index_new();
void astrea_desktop_catalog_index_free(DesktopCatalogIndex *index);
bool astrea_desktop_catalog_index_insert(DesktopCatalogIndex *index,
                                         const std::uint16_t *id, std::size_t idSize,
                                         const std::uint16_t *fileName, std::size_t fileNameSize,
                                         const std::uint16_t *startupWmClass,
                                         std::size_t startupWmClassSize,
                                         std::int32_t entryIndex);
std::int32_t astrea_desktop_catalog_index_find_id(const DesktopCatalogIndex *index,
                                                  const std::uint16_t *id,
                                                  std::size_t idSize);
std::int32_t astrea_desktop_catalog_index_find_file_name(const DesktopCatalogIndex *index,
                                                         const std::uint16_t *fileName,
                                                         std::size_t fileNameSize);
std::size_t astrea_desktop_catalog_index_startup_wm_class_values(
    const DesktopCatalogIndex *index, const std::uint16_t *wmClass, std::size_t wmClassSize,
    const std::int32_t **valuesOut);
}

namespace {

constexpr int kMaximumScanDepth = 5;
constexpr int kMaximumFilesPerRoot = 10000;

QStringList uniquePaths(const QStringList &paths)
{
    QStringList result;
    QSet<QString> seen;
    for (const QString &path : paths) {
        const QString clean = QDir::cleanPath(path);
        if (!clean.isEmpty() && !seen.contains(clean)) {
            seen.insert(clean);
            result.append(clean);
        }
    }
    return result;
}

QString nearestExistingDirectory(const QString &path)
{
    QString candidate = QFileInfo(path).absoluteFilePath();
    while (!QDir(candidate).exists()) {
        const QString parent = QFileInfo(candidate).absoluteDir().absolutePath();
        if (parent == candidate || candidate == QDir::rootPath())
            return {};
        candidate = parent;
    }
    return candidate;
}

struct CollectedRoot {
    QStringList files;
    QStringList directories;
};

CollectedRoot collectDesktopFiles(const QString &root)
{
    CollectedRoot result;
    const QString absoluteRoot = QFileInfo(root).absoluteFilePath();
    if (!QDir(absoluteRoot).exists())
        return result;

    QVector<QPair<QString, int>> pending;
    pending.append({absoluteRoot, 0});
    qsizetype nextDirectory = 0;
    bool fileLimitReached = false;
    while (nextDirectory < pending.size() && !fileLimitReached) {
        const auto [currentPath, depth] = pending.at(nextDirectory++);
        if (depth > kMaximumScanDepth)
            continue;

        result.directories.append(currentPath);
        QFileInfoList children = QDir(currentPath).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot, QDir::NoSort);
        std::sort(children.begin(), children.end(), [](const QFileInfo &left, const QFileInfo &right) {
            return left.absoluteFilePath() < right.absoluteFilePath();
        });

        for (const QFileInfo &child : children) {
            if (child.isDir()) {
                if (!child.isSymLink())
                    pending.append({child.absoluteFilePath(), depth + 1});
                continue;
            }
            if (child.isFile() && child.suffix() == QStringLiteral("desktop")) {
                result.files.append(child.absoluteFilePath());
                if (result.files.size() == kMaximumFilesPerRoot) {
                    fileLimitReached = true;
                    break;
                }
            }
        }
    }

    std::sort(result.files.begin(), result.files.end());
    return result;
}

} // namespace

DesktopEntrySnapshot::DesktopEntrySnapshot(const DesktopEntrySnapshot &other)
    : revision(other.revision), homeDir(other.homeDir), entries(other.entries),
      m_rustIndexes(other.m_rustIndexes.load(std::memory_order_acquire))
{
}

DesktopEntrySnapshot &DesktopEntrySnapshot::operator=(const DesktopEntrySnapshot &other)
{
    if (this == &other)
        return *this;
    const auto indexes = other.m_rustIndexes.load(std::memory_order_acquire);
    revision = other.revision;
    homeDir = other.homeDir;
    entries = other.entries;
    m_rustIndexes.store(indexes, std::memory_order_release);
    return *this;
}

DesktopEntrySnapshot::DesktopEntrySnapshot(DesktopEntrySnapshot &&other)
    : revision(other.revision), homeDir(std::move(other.homeDir)),
      entries(std::move(other.entries)),
      m_rustIndexes(other.m_rustIndexes.exchange(std::shared_ptr<void>{},
                                                  std::memory_order_acq_rel))
{
}

DesktopEntrySnapshot &DesktopEntrySnapshot::operator=(DesktopEntrySnapshot &&other)
{
    if (this == &other)
        return *this;
    revision = other.revision;
    homeDir = std::move(other.homeDir);
    entries = std::move(other.entries);
    auto indexes = other.m_rustIndexes.exchange(std::shared_ptr<void>{},
                                                std::memory_order_acq_rel);
    m_rustIndexes.store(std::move(indexes), std::memory_order_release);
    return *this;
}

bool DesktopEntrySnapshot::rebuildIndexes()
{
    DesktopCatalogIndex *const rawIndex = astrea_desktop_catalog_index_new();
    if (!rawIndex)
        return false;

    std::shared_ptr<void> nextIndex(rawIndex, [](void *index) {
        astrea_desktop_catalog_index_free(static_cast<DesktopCatalogIndex *>(index));
    });
    for (qsizetype i = 0; i < entries.size(); ++i) {
        if (i > std::numeric_limits<std::int32_t>::max())
            return false;
        const DesktopEntryRecord &entry = entries.at(i);
        const auto utf16 = [](const QString &value) {
            return reinterpret_cast<const std::uint16_t *>(value.utf16());
        };
        if (!astrea_desktop_catalog_index_insert(
                rawIndex,
                utf16(entry.id), static_cast<std::size_t>(entry.id.size()),
                utf16(entry.desktopFileName), static_cast<std::size_t>(entry.desktopFileName.size()),
                utf16(entry.startupWmClass), static_cast<std::size_t>(entry.startupWmClass.size()),
                static_cast<std::int32_t>(i)))
            return false;
    }
    m_rustIndexes.store(std::move(nextIndex), std::memory_order_release);
    return true;
}

std::optional<int> DesktopEntrySnapshot::indexByDesktopId(const QString &id) const
{
    const auto indexes = m_rustIndexes.load(std::memory_order_acquire);
    if (!indexes)
        return std::nullopt;
    const auto *index = static_cast<const DesktopCatalogIndex *>(indexes.get());
    const auto *units = reinterpret_cast<const std::uint16_t *>(id.utf16());
    const std::int32_t found = astrea_desktop_catalog_index_find_id(
        index, units, static_cast<std::size_t>(id.size()));
    return found < 0 ? std::nullopt : std::optional<int>(found);
}

std::optional<int> DesktopEntrySnapshot::indexByDesktopFileName(const QString &fileName) const
{
    const auto indexes = m_rustIndexes.load(std::memory_order_acquire);
    if (!indexes)
        return std::nullopt;
    const auto *index = static_cast<const DesktopCatalogIndex *>(indexes.get());
    const auto *units = reinterpret_cast<const std::uint16_t *>(fileName.utf16());
    const std::int32_t found = astrea_desktop_catalog_index_find_file_name(
        index, units, static_cast<std::size_t>(fileName.size()));
    return found < 0 ? std::nullopt : std::optional<int>(found);
}

QVector<int> DesktopEntrySnapshot::indexesByStartupWmClass(const QString &wmClass) const
{
    QVector<int> result;
    const auto indexes = m_rustIndexes.load(std::memory_order_acquire);
    if (!indexes)
        return result;
    const auto *index = static_cast<const DesktopCatalogIndex *>(indexes.get());
    const auto *units = reinterpret_cast<const std::uint16_t *>(wmClass.utf16());
    const auto size = static_cast<std::size_t>(wmClass.size());
    const std::int32_t *values = nullptr;
    const std::size_t count = astrea_desktop_catalog_index_startup_wm_class_values(
        index, units, size, &values);
    if (count > static_cast<std::size_t>(std::numeric_limits<qsizetype>::max()))
        return result;
    if (count > 0 && !values)
        return result;
    result.reserve(static_cast<qsizetype>(count));
    for (std::size_t ordinal = 0; ordinal < count; ++ordinal)
        result.append(values[count - ordinal - 1]);
    return result;
}

DesktopEntryCatalog::DesktopEntryCatalog(QObject *parent)
    : DesktopEntryCatalog(QVector<DesktopEntryRecord>{}, parent)
{
}

DesktopEntryCatalog::DesktopEntryCatalog(QVector<DesktopEntryRecord> builtIns, QObject *parent)
    : QObject(parent), m_snapshot(std::make_shared<const DesktopEntrySnapshot>()),
      m_builtIns(std::move(builtIns))
{
    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(250);
    connect(&m_debounceTimer, &QTimer::timeout, this, &DesktopEntryCatalog::rebuildIndex);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
            this, &DesktopEntryCatalog::onDirectoryChanged);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged,
            this, &DesktopEntryCatalog::onFileChanged);
}

void DesktopEntryCatalog::initialize(const QString &customHome)
{
    m_homeDir = customHome.isEmpty() ? QDir::homePath() : QDir::cleanPath(customHome);
    rebuildIndex();
}

std::shared_ptr<const DesktopEntrySnapshot> DesktopEntryCatalog::snapshot() const
{
    QReadLocker lock(&m_snapshotLock);
    return m_snapshot;
}

std::optional<DesktopEntryRecord> DesktopEntryCatalog::findByDesktopFileName(const QString &fileName) const
{
    const auto current = snapshot();
    const auto index = current->indexByDesktopFileName(fileName);
    if (!index || *index < 0 || *index >= current->entries.size())
        return std::nullopt;
    return current->entries.at(*index);
}

std::optional<DesktopEntryRecord> DesktopEntryCatalog::findByDesktopId(const QString &id) const
{
    const auto current = snapshot();
    const auto index = current->indexByDesktopId(id);
    if (!index || *index < 0 || *index >= current->entries.size())
        return std::nullopt;
    return current->entries.at(*index);
}

int DesktopEntryCatalog::revision() const
{
    return static_cast<int>(snapshot()->revision);
}

QJsonArray DesktopEntryCatalog::snapshotJson() const
{
    QJsonArray result;
    const auto current = snapshot();
    const auto listToJson = [](const QStringList &values) {
        QJsonArray array;
        for (const QString &value : values)
            array.append(value);
        return array;
    };
    const auto hashToJson = [](const QHash<QString, QString> &values) {
        QJsonObject object;
        for (auto it = values.constBegin(); it != values.constEnd(); ++it)
            object.insert(it.key(), it.value());
        return object;
    };
    const auto hashListToJson = [](const QHash<QString, QStringList> &values) {
        QJsonObject object;
        for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
            QJsonArray array;
            for (const QString &value : it.value())
                array.append(value);
            object.insert(it.key(), array);
        }
        return object;
    };
    const auto actionsToJson = [](const QVector<DesktopEntryAction> &actions) {
        QJsonArray array;
        for (const DesktopEntryAction &action : actions) {
            QJsonObject localized;
            for (auto it = action.localizedNames.constBegin(); it != action.localizedNames.constEnd(); ++it)
                localized.insert(it.key(), it.value());
            array.append(QJsonObject{
                {QStringLiteral("id"), action.id},
                {QStringLiteral("name"), action.name},
                {QStringLiteral("localized_names"), localized},
                {QStringLiteral("icon"), action.icon},
                {QStringLiteral("exec"), action.exec}
            });
        }
        return array;
    };

    for (const DesktopEntryRecord &entry : current->entries) {
        result.append(QJsonObject{
            {QStringLiteral("id"), entry.id},
            {QStringLiteral("name"), entry.name},
            {QStringLiteral("generic_name"), entry.genericName},
            {QStringLiteral("comment"), entry.comment},
            {QStringLiteral("localized_names"), hashToJson(entry.localizedNames)},
            {QStringLiteral("localized_generic_names"), hashToJson(entry.localizedGenericNames)},
            {QStringLiteral("localized_comments"), hashToJson(entry.localizedComments)},
            {QStringLiteral("localized_keywords"), hashListToJson(entry.localizedKeywords)},
            {QStringLiteral("icon"), entry.icon},
            {QStringLiteral("exec"), entry.exec},
            {QStringLiteral("try_exec"), entry.tryExec},
            {QStringLiteral("keywords"), listToJson(entry.keywords)},
            {QStringLiteral("categories"), listToJson(entry.categories)},
            {QStringLiteral("path"), entry.sourceFilePath},
            {QStringLiteral("startup_wm_class"), entry.startupWmClass},
            {QStringLiteral("desktop_file_name"), entry.desktopFileName},
            {QStringLiteral("terminal"), entry.terminal},
            {QStringLiteral("hidden"), entry.hidden},
            {QStringLiteral("no_display"), entry.noDisplay},
            {QStringLiteral("only_show_in"), listToJson(entry.onlyShowIn)},
            {QStringLiteral("not_show_in"), listToJson(entry.notShowIn)},
            {QStringLiteral("actions"), actionsToJson(entry.actions)}
        });
    }
    return result;
}

QStringList DesktopEntryCatalog::watchedDirectories() const
{
    return m_watcher.directories();
}

QStringList DesktopEntryCatalog::searchDirectories() const
{
    const auto env = QProcessEnvironment::systemEnvironment();
    const QString dataHome = m_homeDir == QDir::homePath()
        ? env.value(QStringLiteral("XDG_DATA_HOME"), m_homeDir + QStringLiteral("/.local/share"))
        : m_homeDir + QStringLiteral("/.local/share");
    QStringList result{dataHome,
                       m_homeDir + QStringLiteral("/.local/share/flatpak/exports/share")};

    const QStringList dataDirs = env.value(QStringLiteral("XDG_DATA_DIRS"),
                                           QStringLiteral("/usr/local/share:/usr/share"))
                                     .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString &dataDir : dataDirs)
        result.append(dataDir);
    result.append(QStringLiteral("/var/lib/flatpak/exports/share"));

    QStringList applications;
    for (const QString &base : uniquePaths(result))
        applications.append(QDir(base).filePath(QStringLiteral("applications")));
    return uniquePaths(applications);
}

void DesktopEntryCatalog::watchDirectories(const QStringList &directories)
{
    const QStringList watched = m_watcher.directories();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);

    QSet<QString> paths;
    for (const QString &directory : directories) {
        const QString watchPath = nearestExistingDirectory(directory);
        if (!watchPath.isEmpty() && !paths.contains(watchPath)) {
            paths.insert(watchPath);
            m_watcher.addPath(watchPath);
        }
    }
}

void DesktopEntryCatalog::watchFiles(const QStringList &files)
{
    const QStringList watched = m_watcher.files();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);

    const QStringList unique = uniquePaths(files);
    if (!unique.isEmpty())
        m_watcher.addPaths(unique);
}

void DesktopEntryCatalog::rebuildIndex()
{
    const QStringList roots = searchDirectories();
    auto next = std::make_shared<DesktopEntrySnapshot>();
    next->homeDir = m_homeDir;
    next->revision = snapshot()->revision + 1;

    QStringList watchPaths;
    QStringList filePaths;
    QSet<QString> consumedIds;
    const auto addEntry = [&](const DesktopEntryRecord &record) {
        if (consumedIds.contains(record.id))
            return;
        consumedIds.insert(record.id);
        if (record.hidden)
            return;

        next->entries.append(record);
    };
    for (const auto &entry : m_builtIns)
        addEntry(entry);
    for (const QString &root : roots) {
        watchPaths.append(root);
        const CollectedRoot collected = collectDesktopFiles(root);
        watchPaths.append(collected.directories);
        filePaths.append(collected.files);
        for (const QString &sourcePath : collected.files) {
            const auto parsed = DesktopEntryParser::parse(sourcePath, root);
            if (parsed)
                addEntry(*parsed);
        }
    }

    if (!next->rebuildIndexes())
        return;

    watchDirectories(watchPaths);
    watchFiles(filePaths);
    {
        QWriteLocker lock(&m_snapshotLock);
        m_snapshot = std::move(next);
    }
    emit indexUpdated();
}

void DesktopEntryCatalog::onDirectoryChanged(const QString &path)
{
    Q_UNUSED(path);
    m_debounceTimer.start();
}

void DesktopEntryCatalog::onFileChanged(const QString &path)
{
    Q_UNUSED(path);
    m_debounceTimer.start();
}
