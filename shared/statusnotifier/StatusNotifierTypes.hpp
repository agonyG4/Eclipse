#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <astrea_system_backend/src/statusnotifier_types.cxx.h>

#include <cstdint>

namespace Astrea::StatusNotifier {

inline constexpr QLatin1StringView kDefaultStatusNotifierItemObjectPath(
    "/StatusNotifierItem");

enum class WatcherMode {
    Unavailable,
    External,
    Owned,
};

enum class ItemStatus {
    Passive,
    Active,
    NeedsAttention,
    Unknown,
};

struct ItemAddress {
    QString service;
    QString objectPath;
    QString uniqueOwner;

    bool isValid() const { return rustStatusAddressValid(service, objectPath); }
    QString key() const { return service + QLatin1Char('|') + objectPath; }
    bool operator==(const ItemAddress &other) const
    { return service == other.service && objectPath == other.objectPath && uniqueOwner == other.uniqueOwner; }
};

struct PixmapData {
    int width = 0;
    int height = 0;
    QByteArray argb32Network;
};

struct ItemSnapshot {
    ItemAddress address;
    QString id;
    QString title;
    QString category;
    ItemStatus status = ItemStatus::Unknown;
    QString iconName;
    QString attentionIconName;
    QString overlayIconName;
    QString iconThemePath;
    QList<PixmapData> pixmaps;
    QList<PixmapData> attentionPixmaps;
    QList<PixmapData> overlayPixmaps;
    QString tooltipTitle;
    QString tooltipDescription;
    QString menuPath;
    bool itemIsMenu = false;
    bool ready = false;
    quint64 generation = 0;
};

struct DBusMenuLimits {
    int maxDepth = 8;
    int maxNodes = 2048;
    int maxChildren = 256;
    int maxLabelLength = 512;
    int maxIconDataBytes = 1024 * 1024;
    int maxIconDimension = 4096;
    qint64 maxIconPixels = 16 * 1024 * 1024;
};

enum class DBusMenuLifecycleState {
    Unavailable,
    Unloaded,
    Loading,
    Ready,
    Empty,
    Error,
    Stopped,
};

inline QString itemStatusName(ItemStatus status)
{ return rustStatusName(static_cast<int>(status)); }

inline ItemStatus itemStatusFromString(const QString &status)
{ return static_cast<ItemStatus>(rustStatusFromString(status)); }

} // namespace Astrea::StatusNotifier

Q_DECLARE_METATYPE(Astrea::StatusNotifier::ItemAddress)
Q_DECLARE_METATYPE(Astrea::StatusNotifier::PixmapData)
Q_DECLARE_METATYPE(Astrea::StatusNotifier::ItemSnapshot)
