#include "core/runtime/DockAppMatcher.hpp"

#include "core/runtime/DockRustPolicy.hpp"

using namespace Astrea::Dock;

namespace {

DockAppMatch makeMatch(const DesktopEntryRecord &entry, DockAppMatchConfidence confidence)
{
    DockAppMatch result;
    result.desktopFileName = entry.desktopFileName;
    result.desktopId = entry.id;
    result.displayName = entry.name;
    result.confidence = confidence;
    if (entry.icon.startsWith(QLatin1Char('/')) || entry.icon.startsWith(QStringLiteral("file://")))
        result.iconPath = entry.icon;
    else
        result.iconName = entry.icon;
    return result;
}

struct Matcher;
struct Row { RustPolicy::Text file, foldedId, lowerId, wmClass, foldedWm, exec; uint8_t visible; };
struct Match { int32_t index; uint8_t confidence; };
extern "C" Matcher *astrea_dock_matcher_new(const Row *, size_t);
extern "C" void astrea_dock_matcher_drop(Matcher *);
extern "C" Match astrea_dock_matcher_find(const Matcher *, RustPolicy::Text, RustPolicy::Text,
    RustPolicy::Text, RustPolicy::Text);

} // namespace

struct DockAppMatcher::FallbackIndex {
    explicit FallbackIndex(const DesktopEntrySnapshot &snapshot)
    {
        struct Storage { QString foldedId, lowerId, foldedWm; };
        QVector<Storage> storage;
        storage.reserve(snapshot.entries.size());
        for (const auto &entry : snapshot.entries)
            storage.append({entry.id.toCaseFolded(), entry.id.trimmed().toLower(),
                            entry.startupWmClass.toCaseFolded()});
        QVector<Row> rows;
        rows.reserve(snapshot.entries.size());
        for (qsizetype i = 0; i < snapshot.entries.size(); ++i) {
            const auto &e = snapshot.entries.at(i);
            const auto &v = storage.at(i);
            rows.append({RustPolicy::view(e.desktopFileName), RustPolicy::view(v.foldedId),
                RustPolicy::view(v.lowerId), RustPolicy::view(e.startupWmClass),
                RustPolicy::view(v.foldedWm), RustPolicy::view(e.exec),
                static_cast<uint8_t>(!e.hidden && !e.noDisplay)});
        }
        index = astrea_dock_matcher_new(rows.constData(), static_cast<size_t>(rows.size()));
    }
    ~FallbackIndex() { astrea_dock_matcher_drop(index); }
    Matcher *index;
};

DockAppMatcher::DockAppMatcher(std::shared_ptr<const DesktopEntrySnapshot> snapshot)
    : m_snapshot(std::move(snapshot))
{
    if (!m_snapshot)
        m_snapshot = std::make_shared<const DesktopEntrySnapshot>();
}

void DockAppMatcher::setSnapshot(std::shared_ptr<const DesktopEntrySnapshot> snapshot)
{
    m_snapshot = std::move(snapshot);
    m_fallback.reset();
    if (!m_snapshot)
        m_snapshot = std::make_shared<const DesktopEntrySnapshot>();
}

DockAppMatch DockAppMatcher::match(const DockRuntimeWindow &window) const
{
    if (!m_snapshot || window.appId.trimmed().isEmpty())
        return {};

    const QString appId = window.appId.trimmed();
    if (appId.endsWith(QStringLiteral(".desktop"), Qt::CaseSensitive)) {
        const auto fileIndex = m_snapshot->indexByDesktopFileName(appId);
        if (fileIndex && *fileIndex >= 0 && *fileIndex < m_snapshot->entries.size())
            return makeMatch(m_snapshot->entries.at(*fileIndex),
                             DockAppMatchConfidence::ExactDesktopFileName);
    }

    QString desktopId = appId;
    if (desktopId.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive))
        desktopId.chop(QStringLiteral(".desktop").size());

    const auto exactIndex = m_snapshot->indexByDesktopId(desktopId);
    if (exactIndex && *exactIndex >= 0 && *exactIndex < m_snapshot->entries.size())
        return makeMatch(m_snapshot->entries.at(*exactIndex),
                         DockAppMatchConfidence::ExactDesktopId);

    if (!m_fallback)
        m_fallback = std::make_shared<const FallbackIndex>(*m_snapshot);
    const auto match = astrea_dock_matcher_find(m_fallback->index, RustPolicy::view(appId),
        RustPolicy::view(appId.toCaseFolded()), RustPolicy::view(desktopId.toCaseFolded()),
        RustPolicy::view(desktopId.trimmed().toLower()));
    if (match.index >= 0 && match.index < m_snapshot->entries.size())
        return makeMatch(m_snapshot->entries.at(match.index),
                         static_cast<DockAppMatchConfidence>(match.confidence));
    return {};
}
