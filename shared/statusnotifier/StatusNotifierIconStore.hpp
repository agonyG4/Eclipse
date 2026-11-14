#pragma once

#include "statusnotifier/StatusNotifierTypes.hpp"

#include <astrea_system_backend/src/statusnotifier_icon_store.cxxqt.h>

#include <QMap>
#include <QVariant>

namespace Astrea::StatusNotifier {

using StatusNotifierIconStore = ::RustStatusNotifierIconStore;

QMap<QString, QVariant> statusNotifierIconStoreValues(const ItemSnapshot &snapshot);

} // namespace Astrea::StatusNotifier
