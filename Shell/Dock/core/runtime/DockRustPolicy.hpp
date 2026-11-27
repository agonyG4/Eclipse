#pragma once
#include <QString>
#include <cstddef>
#include <cstdint>

namespace Astrea::Dock::RustPolicy {
struct Text { const char16_t *data; size_t size; };
inline Text view(const QString &s) { return {reinterpret_cast<const char16_t *>(s.utf16()), static_cast<size_t>(s.size())}; }
inline QString text(Text s) { return QString::fromUtf16(s.data, static_cast<qsizetype>(s.size)); }
struct Tracker;
struct IdentityWindow { Text id, foldedApp; };
struct ProjectionWindow {
    Text id, app, foldedApp, title, desktopFile, desktopId, name, iconName, iconPath, assignedKey;
    uint64_t focus;
    uint8_t active;
};
struct GroupView {
    Text key, app, desktopFile, desktopId, name, iconName, iconPath;
    uint8_t active;
    int32_t count;
};
extern "C" Tracker *astrea_dock_tracker_new();
extern "C" void astrea_dock_tracker_drop(Tracker *);
extern "C" void astrea_dock_tracker_reset(Tracker *);
extern "C" void astrea_dock_tracker_update(Tracker *, uint64_t, const IdentityWindow *, size_t,
    Text (*resolve)(void *, size_t), void (*emitAssignment)(void *, Text, Text), void *);
extern "C" void astrea_dock_project(const ProjectionWindow *, size_t,
    void (*emitGroup)(void *, GroupView), void (*emitWindow)(void *, Text, Text, uint64_t), void *);
}
