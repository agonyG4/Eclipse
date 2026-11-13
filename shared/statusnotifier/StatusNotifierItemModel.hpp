#pragma once

#include "statusnotifier/StatusNotifierTypes.hpp"

#include <astrea_system_backend/src/statusnotifier.cxxqt.h>

#include <QAbstractListModel>
#include <QMap>
#include <QVariantMap>

namespace Astrea::StatusNotifier {

class StatusNotifierItemModel final : public RustStatusNotifierItemModel {
    Q_OBJECT

public:
    enum Role {
        KeyRole = Qt::UserRole + 1,
        IdRole,
        TitleRole,
        CategoryRole,
        StatusRole,
        IconSourceRole,
        TooltipTitleRole,
        TooltipDescriptionRole,
        HasMenuRole,
        OnlyMenuRole,
        ReadyRole,
        UnreadCountRole,
    };
    Q_ENUM(Role)

    explicit StatusNotifierItemModel(QObject *parent = nullptr)
        : RustStatusNotifierItemModel()
    {
        setParent(parent);
    }

    int rowCount(const QModelIndex &parent = {}) const noexcept
    {
        return RustStatusNotifierItemModel::rowCount(parent);
    }

    void upsert(const ItemSnapshot &snapshot, const QString &iconSource)
    {
        QVariantMap values;
        values.insert(QStringLiteral("service"), snapshot.address.service);
        values.insert(QStringLiteral("objectPath"), snapshot.address.objectPath);
        values.insert(QStringLiteral("uniqueOwner"), snapshot.address.uniqueOwner);
        values.insert(QStringLiteral("snapshot"), QVariant::fromValue(snapshot));
        values.insert(QStringLiteral("id"), snapshot.id);
        values.insert(QStringLiteral("title"), snapshot.title);
        values.insert(QStringLiteral("category"), snapshot.category);
        values.insert(QStringLiteral("status"), itemStatusName(snapshot.status));
        values.insert(QStringLiteral("iconSource"), iconSource);
        values.insert(QStringLiteral("tooltipTitle"), snapshot.tooltipTitle);
        values.insert(QStringLiteral("tooltipDescription"), snapshot.tooltipDescription);
        values.insert(QStringLiteral("menuPath"), snapshot.menuPath);
        values.insert(QStringLiteral("hasMenu"), !snapshot.menuPath.isEmpty());
        values.insert(QStringLiteral("onlyMenu"), snapshot.itemIsMenu);
        values.insert(QStringLiteral("ready"), snapshot.ready);
        RustStatusNotifierItemModel::upsert(snapshot.address.key(), values);
    }

    void setUnreadCount(const QString &key, int count)
    {
        RustStatusNotifierItemModel::setUnreadCount(key, count);
    }

    bool removeKey(const QString &key)
    {
        return RustStatusNotifierItemModel::removeKey(key);
    }

    ItemSnapshot item(const QString &key) const
    {
        const QVariantMap values = RustStatusNotifierItemModel::item(key);
        return values.value(QStringLiteral("snapshot")).value<ItemSnapshot>();
    }

    bool contains(const QString &key) const
    {
        return RustStatusNotifierItemModel::contains(key);
    }

    QStringList keys() const
    {
        return RustStatusNotifierItemModel::keys();
    }
};

} // namespace Astrea::StatusNotifier
