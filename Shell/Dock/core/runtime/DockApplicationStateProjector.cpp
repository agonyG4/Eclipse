#include "core/runtime/DockApplicationStateProjector.hpp"
#include "core/runtime/DockAppMatcher.hpp"
#include "core/runtime/DockRustPolicy.hpp"

using namespace Astrea::Dock;
using namespace Astrea::Dock::RustPolicy;

DockApplicationRuntimeProjection DockApplicationStateProjector::project(
    const DockRuntimeSnapshot &snapshot,
    const std::shared_ptr<const DesktopEntrySnapshot> &desktopEntries,
    const QHash<QString, QString> &taskKeysByWindowId) const
{
    struct Storage {
        QString app, folded, title, assigned;
        DockAppMatch match;
    };
    QVector<Storage> storage;
    storage.reserve(snapshot.windows.size());
    DockAppMatcher matcher(desktopEntries);
    for (const auto &window : snapshot.windows) {
        const auto app = window.appId.trimmed();
        storage.append({app, app.toCaseFolded(), window.title.trimmed(),
                        taskKeysByWindowId.value(window.id), matcher.match(window)});
    }
    QVector<ProjectionWindow> input;
    input.reserve(snapshot.windows.size());
    for (qsizetype i = 0; i < snapshot.windows.size(); ++i) {
        const auto &w = snapshot.windows.at(i);
        const auto &s = storage.at(i);
        const auto &m = s.match;
        input.append({view(w.id), view(s.app), view(s.folded), view(s.title),
            view(m.desktopFileName), view(m.desktopId), view(m.displayName), view(m.iconName),
            view(m.iconPath), view(s.assigned), w.focusSerial, static_cast<uint8_t>(w.active)});
    }
    DockApplicationRuntimeProjection result;
    astrea_dock_project(input.constData(), static_cast<size_t>(input.size()),
        [](void *opaque, GroupView group) {
            auto &result = *static_cast<DockApplicationRuntimeProjection *>(opaque);
            const auto key = text(group.key);
            result.encounterOrder.append(key);
            auto &state = result.states[key];
            state.taskKey = key;
            state.appId = text(group.app);
            state.desktopFileName = text(group.desktopFile);
            state.desktopId = text(group.desktopId);
            state.displayName = text(group.name);
            state.iconName = text(group.iconName);
            state.iconPath = text(group.iconPath);
            state.running = true;
            state.active = group.active != 0;
            state.windowCount = group.count;
            state.windowIds.reserve(group.count);
            state.focusSerials.reserve(group.count);
        },
        [](void *opaque, Text key, Text id, uint64_t focus) {
            auto &result = *static_cast<DockApplicationRuntimeProjection *>(opaque);
            auto &state = result.states[text(key)];
            state.windowIds.append(text(id));
            state.focusSerials.append(focus);
        }, &result);
    return result;
}
