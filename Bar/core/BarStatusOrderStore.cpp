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

BarStatusOrderStore::BarStatusOrderStore(QString configFilePath, QObject *parent)
    : QObject(parent)
    , m_configFilePath(configFilePath.isEmpty()
          ? QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
                .filePath(QStringLiteral("AstreaOS/ui/topbar-order.json"))
          : std::move(configFilePath))
    , m_order(defaultOrder())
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
    for (const QString &key : defaultOrder()) {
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
    return key.startsWith(QStringLiteral("builtin:")) && key != QStringLiteral("builtin:clock");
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
    if (key == QStringLiteral("builtin:volume"))
        return QStringLiteral("Sound");
    if (key == QStringLiteral("builtin:clock"))
        return QStringLiteral("Time");
    return QStringLiteral("Other");
}

bool BarStatusOrderStore::moveItem(const QString &key, int delta)
{
    if (delta == 0 || m_hidden.contains(key))
        return false;
    QStringList visible;
    for (const QString &candidate : std::as_const(m_order)) {
        const auto info = m_items.constFind(candidate);
        if (!m_hidden.contains(candidate) && info != m_items.constEnd() && info->refs > 0)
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

bool BarStatusOrderStore::showItemAt(const QString &key, const QString &beforeKey)
{
    if (key.isEmpty() || key == beforeKey)
        return false;
    QStringList order = m_order;
    order.removeAll(key);
    const int position = beforeKey.isEmpty() ? -1 : order.indexOf(beforeKey);
    if (position < 0)
        order.append(key);
    else
        order.insert(position, key);
    QStringList hidden = m_hidden;
    hidden.removeAll(key);
    if (order == m_order && hidden == m_hidden)
        return true;
    if (!persist(order, hidden)) {
        emit persistenceFailed(m_lastError);
        return false;
    }
    const bool orderDiffers = order != m_order;
    const bool hiddenDiffers = hidden != m_hidden;
    m_order = order;
    m_hidden = hidden;
    setLastError({});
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
                                           qreal barTop)
{
    if (keys.isEmpty() && barRight <= barLeft) {
        m_layouts.remove(outputKey);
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
    m_layouts.insert(outputKey, layout);
}

QVariantMap BarStatusOrderStore::dropTarget(const QString &outputKey, qreal x, qreal y) const
{
    QVariantMap result{{QStringLiteral("inside"), false},
                       {QStringLiteral("before"), QString()},
                       {QStringLiteral("indicatorX"), 0.0}};
    const auto found = m_layouts.constFind(outputKey);
    if (found == m_layouts.constEnd())
        return result;
    const BarLayout &layout = *found;
    // The whole bar band counts, as on macOS: left of the status pill
    // lands in front of its first item. A little slack below the bar keeps a
    // drop that ends just under it.
    constexpr qreal kLeadingReach = 240;
    constexpr qreal kBelowSlack = 10;
    if (y < 0 || y >= layout.barBottom + kBelowSlack || x < layout.barLeft - kLeadingReach
        || x > layout.barRight)
        return result;
    qsizetype index = 0;
    while (index < layout.keys.size()
           && x > (layout.lefts.at(index) + layout.rights.at(index)) / 2)
        ++index;
    result[QStringLiteral("inside")] = true;
    if (index < layout.keys.size()) {
        result[QStringLiteral("before")] = layout.keys.at(index);
        result[QStringLiteral("indicatorX")] = layout.lefts.at(index);
    } else {
        result[QStringLiteral("indicatorX")] =
            layout.keys.isEmpty() ? layout.barLeft : layout.rights.last();
    }
    return result;
}

void BarStatusOrderStore::probeDrop(const QString &outputKey, qreal x, qreal y)
{
    const QVariantMap target = dropTarget(outputKey, x, y);
    const bool active = target.value(QStringLiteral("inside")).toBool();
    const qreal indicatorX = target.value(QStringLiteral("indicatorX")).toReal();
    qreal centerY = m_dropBarCenterY;
    const auto layout = m_layouts.constFind(outputKey);
    if (layout != m_layouts.constEnd())
        centerY = layout->barTop >= 0 ? (layout->barTop + layout->barBottom) / 2
                                      : layout->barBottom - 18;
    if (m_dropActive == active && m_dropOutput == outputKey && m_dropIndicatorX == indicatorX
        && m_dropBarCenterY == centerY)
        return;
    m_dropActive = active;
    m_dropOutput = outputKey;
    m_dropIndicatorX = indicatorX;
    m_dropBarCenterY = centerY;
    emit dropProbeChanged();
}

void BarStatusOrderStore::clearDropProbe()
{
    if (!m_dropActive)
        return;
    m_dropActive = false;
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
    const QStringList builtins = defaultOrder();
    QStringList order;
    for (const QString &key : std::as_const(m_order)) {
        if (!builtins.contains(key))
            order.append(key);
    }
    order.append(builtins);
    if (order == m_order && m_hidden.isEmpty() && m_variants.isEmpty())
        return true;
    const QHash<QString, QString> previousVariants = m_variants;
    m_variants.clear();
    if (!persist(order, {})) {
        m_variants = previousVariants;
        emit persistenceFailed(m_lastError);
        return false;
    }
    if (!previousVariants.isEmpty())
        emit variantsChanged();
    const bool orderDiffers = order != m_order;
    const bool hiddenDiffers = !m_hidden.isEmpty();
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

    const QStringList builtins = defaultOrder();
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
    const QStringList builtins = defaultOrder();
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

bool BarStatusOrderStore::persist(const QStringList &order, const QStringList &hidden)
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
    const QJsonObject root{{QStringLiteral("version"), 1}, {QStringLiteral("items"), items},
                           {QStringLiteral("hidden"), hiddenItems},
                           {QStringLiteral("variants"), variantsObject}};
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
