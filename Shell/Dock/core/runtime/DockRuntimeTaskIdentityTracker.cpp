#include "core/runtime/DockRuntimeTaskIdentityTracker.hpp"
#include "core/runtime/DockAppMatcher.hpp"

using namespace Astrea::Dock;
using namespace Astrea::Dock::RustPolicy;

DockRuntimeTaskIdentityTracker::DockRuntimeTaskIdentityTracker()
    : m_tracker(astrea_dock_tracker_new()) {}
DockRuntimeTaskIdentityTracker::~DockRuntimeTaskIdentityTracker() { astrea_dock_tracker_drop(m_tracker); }

QHash<QString, QString> DockRuntimeTaskIdentityTracker::update(
    const DockRuntimeSnapshot &snapshot,
    const std::shared_ptr<const DesktopEntrySnapshot> &desktopEntries)
{
    QVector<QString> folded;
    folded.reserve(snapshot.windows.size());
    for (const auto &window : snapshot.windows)
        folded.append(window.appId.trimmed().toCaseFolded());
    QVector<IdentityWindow> input;
    input.reserve(snapshot.windows.size());
    for (qsizetype i = 0; i < snapshot.windows.size(); ++i)
        input.append({view(snapshot.windows.at(i).id), view(folded.at(i))});
    struct Context {
        const DockRuntimeSnapshot &snapshot;
        DockAppMatcher matcher;
        QString resolved;
        QHash<QString, QString> assignments;
    };
    Context context{snapshot, DockAppMatcher(desktopEntries), {}, {}};
    context.assignments.reserve(snapshot.windows.size());
    astrea_dock_tracker_update(m_tracker, snapshot.generation, input.constData(),
        static_cast<size_t>(input.size()),
        [](void *opaque, size_t index) -> Text {
            auto &ctx = *static_cast<Context *>(opaque);
            ctx.resolved = ctx.matcher.match(ctx.snapshot.windows.at(static_cast<qsizetype>(index))).desktopFileName;
            return view(ctx.resolved);
        },
        [](void *opaque, Text id, Text key) {
            static_cast<Context *>(opaque)->assignments.insert(text(id), text(key));
        }, &context);
    return context.assignments;
}

void DockRuntimeTaskIdentityTracker::reset() { astrea_dock_tracker_reset(m_tracker); }
