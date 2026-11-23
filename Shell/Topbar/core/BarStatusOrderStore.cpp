#include "core/BarStatusOrderStore.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>

BarStatusOrderStore::BarStatusOrderStore(QString configFilePath, QObject *parent, bool taskbar)
    : QObject(parent)
    , m_taskbar(taskbar)
    , m_configFilePath(configFilePath.isEmpty()
          ? QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
                .filePath(taskbar ? QStringLiteral("AstreaOS/ui/taskbar-order.json")
                                  : QStringLiteral("AstreaOS/ui/topbar-order.json"))
          : std::move(configFilePath))
    , m_order(layoutDefaultOrder())
    , m_center(layoutDefaultCenter())
{
    load();
    // The grid lists items in saved order, so any change that can reorder or
    // re-flag them refreshes it.
    connect(this, &BarStatusOrderStore::orderChanged, this,
            &BarStatusOrderStore::availableItemsChanged);
    connect(this, &BarStatusOrderStore::hiddenItemsChanged, this,
            &BarStatusOrderStore::availableItemsChanged);
    connect(this, &BarStatusOrderStore::variantsChanged, this,
            &BarStatusOrderStore::availableItemsChanged);
}

QStringList BarStatusOrderStore::layoutDefaultOrder() const
{
    if (!m_taskbar)
        return defaultOrder();
    return {QStringLiteral("builtin:workspaces"), QStringLiteral("builtin:astrea"),
            QStringLiteral("builtin:apps"), QStringLiteral("builtin:network"),
            QStringLiteral("builtin:bluetooth"), QStringLiteral("builtin:volume"),
            QStringLiteral("builtin:clock")};
}

QStringList BarStatusOrderStore::layoutDefaultCenter() const
{
    return m_taskbar ? QStringList{QStringLiteral("builtin:astrea"), QStringLiteral("builtin:apps")}
                     : QStringList{};
}

QString BarStatusOrderStore::sideOf(const QString &key) const
{
    return m_left.contains(key) ? QStringLiteral("left")
         : m_center.contains(key) ? QStringLiteral("center") : QStringLiteral("right");
}

QVariantList BarStatusOrderStore::variantOptions(const QString &key)
{
    const auto option = [](const char *id, const char *label) {
        return QVariant(QVariantMap{{QStringLiteral("id"), QString::fromLatin1(id)},
                                    {QStringLiteral("label"), QString::fromLatin1(label)}});
    };
    if (key == QStringLiteral("builtin:clock"))
        return {option("full", "Full"), option("time", "Time")};
    if (key == QStringLiteral("builtin:volume"))
        return {option("icon", "Icon"), option("value", "Level")};
    if (key == QStringLiteral("builtin:network"))
        return {option("icon", "Icon"), option("name", "Name")};
    return {};
}

QVariantMap BarStatusOrderStore::variants() const
{
    QVariantMap result;
    for (auto it = m_variants.constBegin(); it != m_variants.constEnd(); ++it)
        result.insert(it.key(), it.value());
    return result;
}

QString BarStatusOrderStore::variantOf(const QString &key) const
{
    const auto chosen = m_variants.constFind(key);
    if (chosen != m_variants.constEnd())
        return *chosen;
    const QVariantList options = variantOptions(key);
    return options.isEmpty() ? QString()
                             : options.first().toMap().value(QStringLiteral("id")).toString();
}

bool BarStatusOrderStore::setVariant(const QString &key, const QString &variant)
{
    const QVariantList options = variantOptions(key);
    bool known = false;
    for (const QVariant &option : options)
        known = known || option.toMap().value(QStringLiteral("id")).toString() == variant;
    if (!known)
        return false;
    if (variantOf(key) == variant)
        return true;
    const QHash<QString, QString> previous = m_variants;
    if (variant == options.first().toMap().value(QStringLiteral("id")).toString())
        m_variants.remove(key);
    else
        m_variants.insert(key, variant);
    if (!persist(m_order, m_hidden)) {
        m_variants = previous;
        emit persistenceFailed(m_lastError);
        return false;
    }
    setLastError({});
    emit variantsChanged();
    return true;
}

QStringList BarStatusOrderStore::defaultLeftItems()
{
    return {QStringLiteral("builtin:workspaces")};
}

QStringList BarStatusOrderStore::defaultOrder()
{
    return {QStringLiteral("builtin:network"), QStringLiteral("builtin:bluetooth"),
            QStringLiteral("builtin:volume"), QStringLiteral("builtin:clock")};
}

void BarStatusOrderStore::load()
{
    QFile file(m_configFilePath);
    if (!file.exists())
        return;
    if (!file.open(QIODevice::ReadOnly)) {
        setLastError(file.errorString());
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()
        || document.object().value(QStringLiteral("version")).toInt() != 1
        || !document.object().value(QStringLiteral("items")).isArray()) {
        setLastError(parseError.error == QJsonParseError::NoError
                         ? QStringLiteral("Topbar order file has an unsupported format")
                         : parseError.errorString());
        return;
    }

    QStringList loaded;
    QSet<QString> seen;
    for (const QJsonValue &value : document.object().value(QStringLiteral("items")).toArray()) {
        if (!value.isString())
            continue;
        const QString key = value.toString();
        if (key.isEmpty() || seen.contains(key))
            continue;
        seen.insert(key);
        loaded.append(key);
    }
    for (const QString &key : layoutDefaultOrder()) {
        if (!seen.contains(key))
            loaded.append(key);
    }
    m_order = loaded;

    QSet<QString> hiddenSeen;
    const QJsonValue hiddenValue = document.object().value(QStringLiteral("hidden"));
    if (hiddenValue.isArray()) {
        for (const QJsonValue &value : hiddenValue.toArray()) {
            const QString key = value.toString();
            if (!value.isString() || key.isEmpty() || hiddenSeen.contains(key)
                || !isRemovable(key))
                continue;
            hiddenSeen.insert(key);
            m_hidden.append(key);
        }
    }

    const QJsonValue leftValue = document.object().value(QStringLiteral("left"));
    if (leftValue.isArray()) {
        m_left.clear();
        for (const QJsonValue &value : leftValue.toArray()) {
            const QString key = value.toString();
            // Taskbars allow tray items in every group as well.
            if (value.isString() && !key.isEmpty()
                && (m_taskbar || key.startsWith(QStringLiteral("builtin:")))
                && !m_left.contains(key))
                m_left.append(key);
        }
    }

    if (m_taskbar && document.object().value(QStringLiteral("center")).isArray()) {
        m_center.clear();
        for (const QJsonValue &value : document.object().value(QStringLiteral("center")).toArray()) {
            const QString key = value.toString();
            if (value.isString() && !key.isEmpty() && !m_left.contains(key) && !m_center.contains(key))
                m_center.append(key);
        }
    }

    const QJsonValue variantsValue = document.object().value(QStringLiteral("variants"));
    if (variantsValue.isObject()) {
        const QJsonObject variantsObject = variantsValue.toObject();
        for (auto it = variantsObject.constBegin(); it != variantsObject.constEnd(); ++it) {
            for (const QVariant &option : variantOptions(it.key())) {
                if (option.toMap().value(QStringLiteral("id")).toString() == it.value().toString()) {
                    m_variants.insert(it.key(), it.value().toString());
                    break;
                }
            }
        }
    }
}

bool BarStatusOrderStore::isRemovable(const QString &key)
{
    // Only the shell's own indicators can be hidden; app status icons always
    // show (they are rearranged, not chosen).
    return key.startsWith(QStringLiteral("builtin:")) && key != QStringLiteral("builtin:clock")
        && key != QStringLiteral("builtin:astrea") && key != QStringLiteral("builtin:apps");
}

QVariantList BarStatusOrderStore::hiddenItems() const
{
    QVariantList result;
    for (const QString &key : m_hidden) {
        const auto info = m_items.constFind(key);
        if (info == m_items.constEnd() || info->refs <= 0)
            continue;
        result.append(QVariantMap{{QStringLiteral("key"), key},
                                  {QStringLiteral("title"), info->title},
                                  {QStringLiteral("icon"), info->icon},
                                  {QStringLiteral("glyph"), info->glyph}});
    }
    return result;
}

QString BarStatusOrderStore::categoryOf(const QString &key)
{
    return key.startsWith(QStringLiteral("builtin:")) ? QStringLiteral("system")
                                                      : QStringLiteral("apps");
}

QString BarStatusOrderStore::groupOf(const QString &key)
{
    if (key == QStringLiteral("builtin:network") || key == QStringLiteral("builtin:bluetooth"))
        return QStringLiteral("Connectivity");
    if (key == QStringLiteral("builtin:volume") || key == QStringLiteral("builtin:microphone"))
        return QStringLiteral("Sound");
    if (key == QStringLiteral("builtin:clock"))
        return QStringLiteral("Time");
    if (key == QStringLiteral("builtin:workspaces"))
        return QStringLiteral("Desktop");
    return QStringLiteral("Other");
}

bool BarStatusOrderStore::moveItem(const QString &key, int delta)
{
    if (delta == 0 || m_hidden.contains(key))
        return false;
    QStringList visible;
    for (const QString &candidate : std::as_const(m_order)) {
        const auto info = m_items.constFind(candidate);
        if (!m_hidden.contains(candidate) && info != m_items.constEnd() && info->refs > 0
            && sideOf(candidate) == sideOf(key))
            visible.append(candidate);
    }
    const qsizetype from = visible.indexOf(key);
    const qsizetype to = from + (delta < 0 ? -1 : 1);
    if (from < 0 || to < 0 || to >= visible.size())
        return false;
    QStringList order = m_order;
    order.swapItemsAt(order.indexOf(key), order.indexOf(visible.at(to)));
    if (!persist(order, m_hidden)) {
        emit persistenceFailed(m_lastError);
        return false;
    }
    m_order = order;
    setLastError({});
    emit orderChanged();
    return true;
}

QVariantList BarStatusOrderStore::availableItems() const
{
    QStringList barKeys;
    for (const QString &candidate : m_order) {
        const auto info = m_items.constFind(candidate);
        if (!m_hidden.contains(candidate) && info != m_items.constEnd() && info->refs > 0)
            barKeys.append(candidate);
    }
    QStringList keys;
    // The gallery offers the shell's own indicators only, never app icons.
    for (const QString &key : m_order) {
        const auto info = m_items.constFind(key);
        if (info != m_items.constEnd() && info->refs > 0 && categoryOf(key) == QStringLiteral("system"))
            keys.append(key);
    }
    QStringList extra;
    for (auto it = m_items.constBegin(); it != m_items.constEnd(); ++it) {
        if (it->refs > 0 && !keys.contains(it.key())
            && categoryOf(it.key()) == QStringLiteral("system"))
            extra.append(it.key());
    }
    extra.sort();
    keys.append(extra);

    QVariantList result;
    for (const QString &key : std::as_const(keys)) {
        const ItemInfo &info = m_items[key];
        const bool isHiddenItem = m_hidden.contains(key);
        result.append(QVariantMap{{QStringLiteral("key"), key},
                                  {QStringLiteral("title"), info.title},
                                  {QStringLiteral("icon"), info.icon},
                                  {QStringLiteral("glyph"), info.glyph},
                                  {QStringLiteral("category"), categoryOf(key)},
                                  {QStringLiteral("hidden"), isHiddenItem},
                                  {QStringLiteral("inBar"), !isHiddenItem},
                                  {QStringLiteral("removable"), isRemovable(key)},
                                  {QStringLiteral("side"), sideOf(key)},
                                  {QStringLiteral("group"), groupOf(key)},
                                  {QStringLiteral("canMoveBack"),
                                   !isHiddenItem && barKeys.indexOf(key) > 0},
                                  {QStringLiteral("canMoveForward"),
                                   !isHiddenItem && barKeys.indexOf(key) >= 0
                                       && barKeys.indexOf(key) < barKeys.size() - 1},
                                  {QStringLiteral("variant"), variantOf(key)},
                                  {QStringLiteral("variants"), variantOptions(key)}});
    }
    return result;
}

bool BarStatusOrderStore::showItemAt(const QString &key, const QString &beforeKey,
                                     const QString &side)
{
    if (key.isEmpty() || key == beforeKey)
        return false;
    QStringList left = m_left;
    QStringList center = m_center;
    if (side == QStringLiteral("left") && (m_taskbar || key.startsWith(QStringLiteral("builtin:")))) {
        if (!left.contains(key))
            left.append(key);
        center.removeAll(key);
    } else if (m_taskbar && side == QStringLiteral("center")) {
        left.removeAll(key);
        if (!center.contains(key))
            center.append(key);
    } else if (side == QStringLiteral("right")) {
        left.removeAll(key);
        center.removeAll(key);
    }
    QStringList order = m_order;
    order.removeAll(key);
    const int position = beforeKey.isEmpty() ? -1 : order.indexOf(beforeKey);
    if (position < 0)
        order.append(key);
    else
        order.insert(position, key);
    QStringList hidden = m_hidden;
    hidden.removeAll(key);
    if (order == m_order && hidden == m_hidden && left == m_left && center == m_center)
        return true;
    if (!persist(order, hidden, &left, &center)) {
        emit persistenceFailed(m_lastError);
        return false;
    }
    const bool orderDiffers = order != m_order;
    const bool hiddenDiffers = hidden != m_hidden;
    const bool leftDiffers = left != m_left;
    const bool centerDiffers = center != m_center;
    m_order = order;
    m_hidden = hidden;
    m_left = left;
    m_center = center;
    setLastError({});
    if (centerDiffers) {
        emit centerItemsChanged();
        emit availableItemsChanged();
    }
    if (leftDiffers) {
        emit leftItemsChanged();
        emit availableItemsChanged();
    }
    if (orderDiffers)
        emit orderChanged();
    if (hiddenDiffers) {
        emit hiddenChanged();
        emit hiddenItemsChanged();
    }
    return true;
}

void BarStatusOrderStore::publishBarLayout(const QString &outputKey, const QStringList &keys,
                                           const QVariantList &lefts, const QVariantList &rights,
                                           qreal barLeft, qreal barRight, qreal barBottom,
                                           qreal barTop, const QString &side)
{
    const QString layoutKey = outputKey + QLatin1Char('|')
        + (side == QStringLiteral("left") || (m_taskbar && side == QStringLiteral("center"))
               ? side : QStringLiteral("right"));
    if (keys.isEmpty() && barRight <= barLeft) {
        m_layouts.remove(layoutKey);
        return;
    }
    BarLayout layout;
    layout.keys = keys;
    for (const QVariant &value : lefts)
        layout.lefts.append(value.toReal());
    for (const QVariant &value : rights)
        layout.rights.append(value.toReal());
    if (layout.lefts.size() != keys.size() || layout.rights.size() != keys.size())
        return;
    layout.barLeft = barLeft;
    layout.barRight = barRight;
    layout.barBottom = barBottom;
    layout.barTop = barTop;
    m_layouts.insert(layoutKey, layout);
}

QVariantMap BarStatusOrderStore::dropTarget(const QString &outputKey, qreal x, qreal y) const
{
    QVariantMap result{{QStringLiteral("inside"), false},
                       {QStringLiteral("before"), QString()},
                       {QStringLiteral("indicatorX"), 0.0},
                       {QStringLiteral("side"), QString()}};
    // The whole bar band counts, as on macOS: each side reaches towards the
    // middle of the bar, and a little slack below it keeps a drop that ends
    // just under the bar.
    constexpr qreal kReach = 240;
    constexpr qreal kBelowSlack = 10;
    const auto right = m_layouts.constFind(outputKey + QStringLiteral("|right"));
    const auto left = m_layouts.constFind(outputKey + QStringLiteral("|left"));
    const BarLayout *chosen = nullptr;
    QString side;
    const auto within = [&](const BarLayout &layout, qreal from, qreal to) {
        return y >= qMax<qreal>(0, layout.barTop - kBelowSlack)
            && y < layout.barBottom + kBelowSlack && x >= from && x <= to;
    };
    const bool inRight = right != m_layouts.constEnd()
        && within(*right, right->barLeft - kReach, right->barRight);
    const bool inLeft = left != m_layouts.constEnd()
        && within(*left, left->barLeft, left->barRight + kReach);
    if (m_taskbar) {
        for (const QString &zone : {QStringLiteral("left"), QStringLiteral("center"), QStringLiteral("right")}) {
            const auto candidate = m_layouts.constFind(outputKey + QLatin1Char('|') + zone);
            if (candidate != m_layouts.constEnd()
                && within(*candidate, candidate->barLeft, candidate->barRight)) {
                chosen = &*candidate;
                side = zone;
                break;
            }
        }
    } else if (inRight && inLeft) {
        // Both reach here: the nearer pill wins.
        const bool nearerLeft = x - left->barRight < right->barLeft - x;
        chosen = nearerLeft ? &*left : &*right;
        side = nearerLeft ? QStringLiteral("left") : QStringLiteral("right");
    } else if (inRight) {
        chosen = &*right;
        side = QStringLiteral("right");
    } else if (inLeft) {
        chosen = &*left;
        side = QStringLiteral("left");
    }
    if (!chosen)
        return result;
    const BarLayout &layout = *chosen;
    const auto midpoint = [&](qsizetype i) {
        return (layout.lefts.at(i) + layout.rights.at(i)) / 2;
    };
    qsizetype index = 0;
    while (index < layout.keys.size() && x > midpoint(index))
        ++index;
    // While a probe is open over this same side, crossing into another slot
    // takes a few pixels past the midpoint, so a pointer resting on one does
    // not flicker the gap between two slots.
    if (m_dropActive && m_dropOutput == outputKey && m_dropSide == side) {
        constexpr qreal kHysteresis = 6;
        const qsizetype held = m_dropBefore.isEmpty() ? layout.keys.size()
                                                      : layout.keys.indexOf(m_dropBefore);
        if (held >= 0 && held != index) {
            if (index > held && x <= midpoint(index - 1) + kHysteresis)
                index = held;
            else if (index < held && x > midpoint(index) - kHysteresis)
                index = held;
        }
    }
    result[QStringLiteral("inside")] = true;
    result[QStringLiteral("side")] = side;
    if (index < layout.keys.size()) {
        result[QStringLiteral("before")] = layout.keys.at(index);
        result[QStringLiteral("indicatorX")] = layout.lefts.at(index);
    } else {
        result[QStringLiteral("indicatorX")] =
            layout.keys.isEmpty() ? layout.barLeft : layout.rights.last();
    }
    return result;
}

void BarStatusOrderStore::probeDrop(const QString &outputKey, qreal x, qreal y, qreal gapWidth)
{
    const QVariantMap target = dropTarget(outputKey, x, y);
    const bool active = target.value(QStringLiteral("inside")).toBool();
    const qreal indicatorX = target.value(QStringLiteral("indicatorX")).toReal();
    const QString side = target.value(QStringLiteral("side")).toString();
    const QString before = target.value(QStringLiteral("before")).toString();
    const qreal gap = active ? qMax<qreal>(0, gapWidth) : 0;
    qreal centerY = m_dropBarCenterY;
    const auto layout = m_layouts.constFind(outputKey + QLatin1Char('|')
                                            + (side.isEmpty() ? QStringLiteral("right") : side));
    if (layout != m_layouts.constEnd())
        centerY = layout->barTop >= 0 ? (layout->barTop + layout->barBottom) / 2
                                      : layout->barBottom - 18;
    if (m_dropActive == active && m_dropOutput == outputKey && m_dropIndicatorX == indicatorX
        && m_dropBarCenterY == centerY && m_dropSide == side && m_dropBefore == before
        && m_dropGapWidth == gap)
        return;
    m_dropActive = active;
    m_dropOutput = outputKey;
    m_dropIndicatorX = indicatorX;
    m_dropBarCenterY = centerY;
    m_dropSide = side;
    m_dropBefore = before;
    m_dropGapWidth = gap;
    emit dropProbeChanged();
}

void BarStatusOrderStore::clearDropProbe()
{
    if (!m_dropActive)
        return;
    m_dropActive = false;
    m_dropGapWidth = 0;
    emit dropProbeChanged();
}

void BarStatusOrderStore::updateOutboundDrag(const QString &outputKey, const QString &key,
                                             qreal x, qreal y, bool removing)
{
    if (m_outboundKey == key && m_outboundOutput == outputKey && m_outboundX == x
        && m_outboundY == y && m_outboundRemoving == removing)
        return;
    m_outboundKey = key;
    m_outboundOutput = outputKey;
    m_outboundX = x;
    m_outboundY = y;
    m_outboundRemoving = !key.isEmpty() && removing;
    emit outboundChanged();
}

void BarStatusOrderStore::endOutboundDrag(bool removed)
{
    if (m_outboundKey.isEmpty())
        return;
    const QString output = m_outboundOutput;
    const QString key = m_outboundKey;
    const qreal x = m_outboundX;
    const qreal y = m_outboundY;
    m_outboundKey.clear();
    m_outboundRemoving = false;
    emit outboundChanged();
    emit outboundFinished(output, key, x, y, removed);
}

void BarStatusOrderStore::retainItem(const QString &key, const QString &title,
                                     const QString &icon, const QString &glyph)
{
    if (key.isEmpty())
        return;
    ItemInfo &info = m_items[key];
    ++info.refs;
    info.title = title;
    info.icon = icon;
    info.glyph = glyph;
    emit hiddenItemsChanged();
}

void BarStatusOrderStore::describeItem(const QString &key, const QString &title,
                                       const QString &icon, const QString &glyph)
{
    const auto it = m_items.find(key);
    if (it == m_items.end())
        return;
    if (it->title == title && it->icon == icon && it->glyph == glyph)
        return;
    it->title = title;
    it->icon = icon;
    it->glyph = glyph;
    emit hiddenItemsChanged();
}

void BarStatusOrderStore::releaseItem(const QString &key)
{
    const auto it = m_items.find(key);
    if (it == m_items.end())
        return;
    if (--it->refs <= 0)
        m_items.erase(it);
    emit hiddenItemsChanged();
}

bool BarStatusOrderStore::setHidden(const QString &key, bool hidden)
{
    if (hidden && !isRemovable(key))
        return false;
    if (m_hidden.contains(key) == hidden)
        return true;
    QStringList candidate = m_hidden;
    if (hidden)
        candidate.append(key);
    else
        candidate.removeAll(key);
    // An item hidden before it was ever ordered still needs a saved slot.
    QStringList order = m_order;
    if (!hidden && !order.contains(key))
        order.append(key);
    if (!persist(order, candidate)) {
        emit persistenceFailed(m_lastError);
        return false;
    }
    m_hidden = candidate;
    if (m_order != order) {
        m_order = order;
        emit orderChanged();
    }
    setLastError({});
    emit hiddenChanged();
    emit hiddenItemsChanged();
    return true;
}

bool BarStatusOrderStore::resetToDefault()
{
    const QStringList builtins = layoutDefaultOrder();
    QStringList order;
    for (const QString &key : std::as_const(m_order)) {
        if (!builtins.contains(key))
            order.append(key);
    }
    order.append(builtins);
    const QStringList left = defaultLeftItems();
    const QStringList center = layoutDefaultCenter();
    if (order == m_order && m_hidden.isEmpty() && m_variants.isEmpty() && m_left == left && m_center == center)
        return true;
    const QHash<QString, QString> previousVariants = m_variants;
    m_variants.clear();
    if (!persist(order, {}, &left, &center)) {
        m_variants = previousVariants;
        emit persistenceFailed(m_lastError);
        return false;
    }
    if (!previousVariants.isEmpty())
        emit variantsChanged();
    const bool orderDiffers = order != m_order;
    const bool hiddenDiffers = !m_hidden.isEmpty();
    if (m_left != left) {
        m_left = left;
        emit leftItemsChanged();
        emit availableItemsChanged();
    }
    if (m_center != center) {
        m_center = center;
        emit centerItemsChanged();
        emit availableItemsChanged();
    }
    m_order = order;
    m_hidden.clear();
    setLastError({});
    if (orderDiffers)
        emit orderChanged();
    if (hiddenDiffers) {
        emit hiddenChanged();
        emit hiddenItemsChanged();
    }
    return true;
}

void BarStatusOrderStore::registerItem(const QString &key)
{
    if (key.isEmpty() || m_order.contains(key))
        return;

    const QStringList builtins = layoutDefaultOrder();
    if (key.startsWith(QStringLiteral("tray:"))
        || key.startsWith(QStringLiteral("tray-fallback:"))) {
        int firstBuiltin = m_order.size();
        for (const QString &builtin : builtins) {
            const int position = m_order.indexOf(builtin);
            if (position >= 0)
                firstBuiltin = qMin(firstBuiltin, position);
        }
        m_order.insert(firstBuiltin, key);
    } else {
        m_order.append(key);
    }
    emit orderChanged();
}

QString BarStatusOrderStore::trayKey(const QString &id, const QString &addressKey) const
{
    const QString normalizedId = id.trimmed();
    if (normalizedId.isEmpty())
        return QStringLiteral("tray-fallback:") + addressKey;

    const qsizetype separator = addressKey.indexOf(QLatin1Char('|'));
    const QString objectPath = separator < 0 ? addressKey : addressKey.mid(separator + 1);
    return QStringLiteral("tray:")
        + QString::fromLatin1(QUrl::toPercentEncoding(normalizedId))
        + QLatin1Char(':') + objectPath;
}

bool BarStatusOrderStore::commitVisibleOrder(const QStringList &visibleOrder)
{
    QSet<QString> visibleSet;
    for (const QString &key : visibleOrder) {
        if (key.isEmpty() || visibleSet.contains(key)) {
            setLastError(QStringLiteral("Topbar order contains an empty or duplicate key"));
            emit persistenceFailed(m_lastError);
            return false;
        }
        visibleSet.insert(key);
    }

    QStringList candidate = m_order;
    const QStringList builtins = layoutDefaultOrder();
    for (const QString &key : visibleOrder) {
        if (candidate.contains(key))
            continue;
        if (key.startsWith(QStringLiteral("tray:"))
            || key.startsWith(QStringLiteral("tray-fallback:"))) {
            int firstBuiltin = candidate.size();
            for (const QString &builtin : builtins) {
                const int position = candidate.indexOf(builtin);
                if (position >= 0)
                    firstBuiltin = qMin(firstBuiltin, position);
            }
            candidate.insert(firstBuiltin, key);
        } else {
            candidate.append(key);
        }
    }
    QList<int> visiblePositions;
    for (int i = 0; i < candidate.size(); ++i) {
        if (visibleSet.contains(candidate.at(i)))
            visiblePositions.append(i);
    }
    if (visiblePositions.size() != visibleOrder.size()) {
        setLastError(QStringLiteral("Topbar order could not match all visible items"));
        emit persistenceFailed(m_lastError);
        return false;
    }
    for (qsizetype i = 0; i < visiblePositions.size(); ++i)
        candidate[visiblePositions.at(i)] = visibleOrder.at(i);

    if (!persist(candidate, m_hidden)) {
        emit persistenceFailed(m_lastError);
        return false;
    }
    if (m_order != candidate) {
        m_order = candidate;
        emit orderChanged();
    }
    setLastError({});
    return true;
}

bool BarStatusOrderStore::persist(const QStringList &order, const QStringList &hidden,
                                  const QStringList *left, const QStringList *center)
{
    const QFileInfo info(m_configFilePath);
    if (!QDir().mkpath(info.absolutePath())) {
        setLastError(QStringLiteral("Could not create the topbar configuration directory"));
        return false;
    }

    QJsonArray items;
    for (const QString &key : order)
        items.append(key);
    QJsonArray hiddenItems;
    for (const QString &key : hidden)
        hiddenItems.append(key);
    QJsonObject variantsObject;
    for (auto it = m_variants.constBegin(); it != m_variants.constEnd(); ++it)
        variantsObject.insert(it.key(), it.value());
    QJsonArray leftItems;
    for (const QString &key : left ? *left : m_left)
        leftItems.append(key);
    QJsonObject root{{QStringLiteral("version"), 1}, {QStringLiteral("items"), items},
                           {QStringLiteral("hidden"), hiddenItems},
                           {QStringLiteral("left"), leftItems},
                           {QStringLiteral("variants"), variantsObject}};
    if (m_taskbar)
        root.insert(QStringLiteral("center"), QJsonArray::fromStringList(center ? *center : m_center));
    QSaveFile file(m_configFilePath);
    if (!file.open(QIODevice::WriteOnly)) {
        setLastError(file.errorString());
        return false;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        setLastError(file.errorString());
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        setLastError(file.errorString());
        return false;
    }
    return true;
}

void BarStatusOrderStore::setLastError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}
