#pragma once

#include "core/DockAppInfo.hpp"
#include "apps/ApplicationIdentity.hpp"
#include "apps/DesktopEntryCatalog.hpp"
#include "core/runtime/DockApplicationStateProjector.hpp"

#include <QAbstractListModel>
#include <QVector>
#include <memory>

class DockAppModel final : public QAbstractListModel {
    Q_OBJECT
    // Rows [0, pinnedRowCount) are pinned apps; every later row is a running
    // application that is not pinned. The model always keeps them in that order.
    Q_PROPERTY(int pinnedRowCount READ pinnedRowCount NOTIFY pinnedRowCountChanged)

public:
    enum Role {
        DesktopFileNameRole = Qt::UserRole + 1,
        TaskKeyRole,
        RuntimeAppIdRole,
        DesktopIdRole,
        DisplayNameRole,
        IconNameRole,
        IconPathRole,
        IconUrlRole,
        ResolvedRole,
        IdentityPendingRole,
        LaunchingRole,
        LaunchErrorRole,
        PinnedRole,
        RuntimeKnownRole,
        RunningRole,
        ActiveRole,
        WindowCountRole,
        UnreadCountRole,
        UnreadCountVisibleRole
    };
    Q_ENUM(Role)

    explicit DockAppModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int pinnedRowCount() const { return m_pinnedRowCount; }
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setPins(const QStringList &pins);
    bool moveUnpinned(const QString &taskKey, int targetIndex);
    void setCatalogSnapshot(std::shared_ptr<const DesktopEntrySnapshot> snapshot);

    QString desktopFileNameAt(int row) const;
    QString taskKeyAt(int row) const;
    int rowForDesktopFileName(const QString &desktopFileName) const;
    int rowForTaskKey(const QString &taskKey) const;
    QString runtimeTaskKeyForDesktopFileName(const QString &desktopFileName) const;
    const DockAppInfo *itemAt(int row) const;

    bool setLaunching(const QString &desktopFileName, bool launching);
    bool setLaunchError(const QString &desktopFileName, const QString &error);
    void applyRuntimeProjection(
        const Astrea::Dock::DockApplicationRuntimeProjection &projection,
        bool authoritative = true);
    void clearRuntimeProjection();
    bool applyIdentityEnrichment(const QString &taskKey, const AppIdentity &identity);
    void applyUnreadCount(const QString &desktopFileName, int count, bool visible);

signals:
    void pinnedRowCountChanged();

private:
    DockAppInfo makeItem(const QString &taskKey, const DockAppInfo *previous = nullptr) const;
    void updateItem(int row, const DockAppInfo &next);
    void reconcileRows();
    void updatePinnedRowCount();
    static QList<int> changedRoles(const DockAppInfo &before, const DockAppInfo &after);
    static QString desktopTaskKey(const QString &desktopFileName);
    static QString desktopFileNameForTaskKey(const QString &taskKey);
    bool isPinnedTaskKey(const QString &taskKey) const;

    QVector<DockAppInfo> m_items;
    QStringList m_pins;
    QHash<QString, Astrea::Dock::DockApplicationRuntimeState> m_runtimeStates;
    QHash<QString, QString> m_runtimeDesktopFileNames;
    QHash<QString, AppIdentity> m_identityEnrichments;
    QHash<QString, QPair<int, bool>> m_unreadCounts;
    QStringList m_dynamicOrder;
    QStringList m_runtimeEncounterOrder;
    bool m_runtimeAuthoritative = false;
    int m_pinnedRowCount = 0;
    std::shared_ptr<const DesktopEntrySnapshot> m_catalog;
};
