#pragma once

#include "apps/DesktopEntryCatalog.hpp"
#include "core/runtime/DockRuntimeTypes.hpp"

#include <QHash>

#include <memory>
#include "core/runtime/DockRustPolicy.hpp"

namespace Astrea::Dock {

class DockRuntimeTaskIdentityTracker final {
public:
    DockRuntimeTaskIdentityTracker();
    ~DockRuntimeTaskIdentityTracker();
    DockRuntimeTaskIdentityTracker(const DockRuntimeTaskIdentityTracker &) = delete;
    DockRuntimeTaskIdentityTracker &operator=(const DockRuntimeTaskIdentityTracker &) = delete;
    QHash<QString, QString> update(
        const DockRuntimeSnapshot &snapshot,
        const std::shared_ptr<const DesktopEntrySnapshot> &desktopEntries);
    void reset();

private:
    RustPolicy::Tracker *m_tracker;
};

} // namespace Astrea::Dock
