#include "statusnotifier/StatusNotifierService.hpp"
#include "astrea_system_backend/menu_model_factory.h"

#include "statusnotifier/StatusNotifierIconStore.hpp"
#include "statusnotifier/StatusNotifierItemModel.hpp"
#include "statusnotifier/StatusNotifierWatcherBridge.hpp"
#include "icons/AstreaIconTheme.hpp"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QVariant>

#include <algorithm>

namespace Astrea::StatusNotifier {

QObject *createRustMenuChildModel(QAbstractListModel *parent, int nodeId)
{
    auto *child = new RustDBusMenuModel(parent);
    if (auto *parentModel = qobject_cast<RustDBusMenuModel *>(parent)) {
        QObject::connect(child, &RustDBusMenuModel::activateRequested, parentModel,
                         [parentModel](int nodeId) { parentModel->activate(nodeId); });
        QObject::connect(child, &QObject::destroyed, parentModel,
                         [parentModel, nodeId](QObject *destroyed) {
            parentModel->forgetChildModel(nodeId, destroyed);
        });
    }
    return child;
}

void setRustMenuChildRows(QObject *child, const QJsonArray &rows)
{
    if (auto *model = qobject_cast<RustDBusMenuModel *>(child))
        model->setNodesFromJson(rows);
}

void deleteRustMenuChildModel(QObject *child)
{
    if (child)
        child->deleteLater();
}

QString updateRustMenuIcon(QObject *store, const QString &key,
                           const QByteArray &imageData, const QString &iconName)
{
    auto *iconStore = qobject_cast<RustStatusNotifierIconStore *>(store);
    if (!iconStore)
        return {};
    const QImage image = imageData.isEmpty() ? QImage{} : QImage::fromData(imageData);
    if (!image.isNull())
        iconStore->updateAuxiliaryImage(key, image);
    else
        iconStore->updateAuxiliaryNamedImage(key, iconName, QString());
    return iconStore->hasIcon(key) ? iconStore->imageSource(key) : QString();
}

void clearRustMenuIcon(QObject *store, const QString &key)
{
    if (auto *iconStore = qobject_cast<RustStatusNotifierIconStore *>(store))
        iconStore->updateAuxiliaryImage(key, QImage{});
}
namespace {

QString watcherModeName(WatcherMode mode)
{
    switch (mode) {
    case WatcherMode::Unavailable: return QStringLiteral("Unavailable");
    case WatcherMode::External: return QStringLiteral("External");
    case WatcherMode::Owned: return QStringLiteral("Owned");
    }
    return QStringLiteral("Unavailable");
}

bool pixmapListsEqual(const QList<PixmapData> &left, const QList<PixmapData> &right)
{
    if (left.size() != right.size())
        return false;
    for (qsizetype index = 0; index < left.size(); ++index) {
        const PixmapData &leftPixmap = left.at(index);
        const PixmapData &rightPixmap = right.at(index);
        if (leftPixmap.width != rightPixmap.width
            || leftPixmap.height != rightPixmap.height
            || leftPixmap.argb32Network != rightPixmap.argb32Network)
            return false;
    }
    return true;
}

ItemSnapshot snapshotFromRust(const QMap<QString, QVariant> &values)
{
    const auto stringValue = [&values](const QString &key) {
        return values.value(key).toString();
    };
    ItemSnapshot snapshot;
    snapshot.address = {stringValue(QStringLiteral("service")),
                       stringValue(QStringLiteral("objectPath")),
                       stringValue(QStringLiteral("uniqueOwner"))};
    snapshot.id = stringValue(QStringLiteral("id"));
    snapshot.title = stringValue(QStringLiteral("title"));
    snapshot.category = stringValue(QStringLiteral("category"));
    snapshot.status = itemStatusFromString(stringValue(QStringLiteral("status")));
    snapshot.iconName = stringValue(QStringLiteral("iconName"));
    snapshot.attentionIconName = stringValue(QStringLiteral("attentionIconName"));
    snapshot.overlayIconName = stringValue(QStringLiteral("overlayIconName"));
    snapshot.iconThemePath = stringValue(QStringLiteral("iconThemePath"));
    snapshot.tooltipTitle = stringValue(QStringLiteral("tooltipTitle"));
    snapshot.tooltipDescription = stringValue(QStringLiteral("tooltipDescription"));
    snapshot.menuPath = stringValue(QStringLiteral("menuPath"));
    snapshot.itemIsMenu = values.value(QStringLiteral("itemIsMenu")).toBool();
    snapshot.ready = values.value(QStringLiteral("ready")).toBool();
    snapshot.generation = values.value(QStringLiteral("generation")).toULongLong();

    const auto readPixmaps = [&values](const QString &prefix) {
        QList<PixmapData> pixmaps;
        const qsizetype count = values.value(prefix + QStringLiteral("Count")).toInt();
        pixmaps.reserve(count);
        for (qsizetype index = 0; index < count; ++index) {
            const QString suffix = QString::number(index);
            pixmaps.append({
                values.value(prefix + QStringLiteral("Width") + suffix).toInt(),
                values.value(prefix + QStringLiteral("Height") + suffix).toInt(),
                values.value(prefix + QStringLiteral("Bytes") + suffix).toByteArray(),
            });
        }
        return pixmaps;
    };
    snapshot.pixmaps = readPixmaps(QStringLiteral("iconPixmap"));
    snapshot.attentionPixmaps = readPixmaps(QStringLiteral("attentionIconPixmap"));
    snapshot.overlayPixmaps = readPixmaps(QStringLiteral("overlayIconPixmap"));
    return snapshot;
}

bool iconInputsEqual(const ItemSnapshot &left, const ItemSnapshot &right)
{
    return left.status == right.status
        && left.iconName == right.iconName
        && pixmapListsEqual(left.pixmaps, right.pixmaps)
        && left.attentionIconName == right.attentionIconName
        && pixmapListsEqual(left.attentionPixmaps, right.attentionPixmaps)
        && left.overlayIconName == right.overlayIconName
        && pixmapListsEqual(left.overlayPixmaps, right.overlayPixmaps)
        && left.iconThemePath == right.iconThemePath;
}

} // namespace

StatusNotifierService::ProjectionMutationGuard::ProjectionMutationGuard(
    StatusNotifierService *service)
    : m_service(service)
{
    ++m_service->m_projectionMutationDepth;
}

StatusNotifierService::ProjectionMutationGuard::~ProjectionMutationGuard()
{
    --m_service->m_projectionMutationDepth;
}

StatusNotifierService::StatusNotifierService(QObject *parent)
    : QObject(parent)
    , m_watcher(std::make_unique<StatusNotifierWatcherBridge>())
    , m_iconStore(std::make_unique<StatusNotifierIconStore>())
    , m_model(std::make_unique<StatusNotifierItemModel>())
{
    connect(m_watcher.get(), &StatusNotifierWatcherBridge::itemRegistered,
            this, [this](const QString &service, const QString &objectPath,
                         const QString &uniqueOwner) {
        onItemRegistered(ItemAddress{service, objectPath, uniqueOwner});
    });
    connect(m_watcher.get(), &StatusNotifierWatcherBridge::itemUnregistered,
            this, &StatusNotifierService::onItemUnregistered);
    connect(m_watcher.get(), &StatusNotifierWatcherBridge::itemOwnerVanished,
            this, &StatusNotifierService::onItemOwnerVanished);
    connect(m_watcher.get(), &StatusNotifierWatcherBridge::stateChanged,
            this, &StatusNotifierService::onWatcherStateChanged);
    connect(m_watcher.get(), &StatusNotifierWatcherBridge::healthWarning,
            this, [this](const QString &warning) {
        m_lastHealthWarning = warning;
        emit healthWarning(warning);
        emit stateChanged();
    });
    connect(m_model.get(), &StatusNotifierItemModel::itemRemoved, this,
            &StatusNotifierService::itemRemoved);
    connect(m_iconStore.get(), &StatusNotifierIconStore::itemIconChanged, this,
            [this](const QString &key, quint64) {
        if (m_stopping || m_projectionMutationDepth > 0 || !m_model->contains(key))
            return;
        const ItemSnapshot snapshot = m_model->item(key);
        m_model->upsert(snapshot, m_iconStore->hasIcon(key) ? m_iconStore->imageSource(key)
                                                            : QString());
        bumpPresentationRevision();
        emit itemChanged(key);
    });
    const QStringList iconThemePaths = AstreaIconTheme::searchPaths();
    if (!iconThemePaths.isEmpty())
        m_iconThemeWatcher.addPaths(iconThemePaths);
    const auto invalidateIconTheme = [this] {
        m_iconStore->invalidateThemeIcons();
    };
    connect(&m_iconThemeWatcher, &QFileSystemWatcher::directoryChanged,
            this, invalidateIconTheme);
    connect(&m_iconThemeWatcher, &QFileSystemWatcher::fileChanged,
            this, invalidateIconTheme);
}

StatusNotifierService::~StatusNotifierService()
{
    stop();
}

void StatusNotifierService::initialize()
{
    if (m_initialized)
        return;
    m_initialized = true;
}

void StatusNotifierService::start()
{
    if (m_started)
        return;
    initialize();
    m_started = true;
    m_watcher->start();
    emit stateChanged();
}

void StatusNotifierService::stop()
{
    if (!m_started && !m_initialized)
        return;
    m_stopping = true;
    m_started = false;
    {
        const ProjectionMutationGuard guard(this);
        for (auto *proxy : std::as_const(m_proxies)) {
            if (proxy) {
                proxy->stop();
                proxy->deleteLater();
            }
        }
        m_proxies.clear();
        for (auto *menu : std::as_const(m_menus)) {
            if (menu)
                menu->stop();
            if (menu)
                menu->deleteLater();
        }
        m_menus.clear();
        m_menuModels.clear();
        m_iconStore->clear();
        m_model->clear();
        m_watcher->stop();
    }
    m_stopping = false;
    bumpPresentationRevision();
    emit stateChanged();
}

QAbstractItemModel *StatusNotifierService::itemModel() const
{
    return m_model.get();
}

WatcherMode StatusNotifierService::watcherMode() const
{
    return static_cast<WatcherMode>(m_watcher->mode());
}

QString StatusNotifierService::watcherName() const
{
    return m_watcher->watcherName();
}

QString StatusNotifierService::watcherOwner() const
{
    return m_watcher->watcherOwner();
}

QString StatusNotifierService::hostServiceName() const
{
    return m_watcher->hostServiceName();
}

bool StatusNotifierService::hostRegistered() const
{
    return m_watcher->hostRegistered();
}

int StatusNotifierService::itemCount() const
{
    return m_model->rowCount();
}

QString StatusNotifierService::lastError() const
{
    return m_watcher->lastError();
}

int StatusNotifierService::menuClientCount() const
{
    return m_menus.size();
}

QJsonObject StatusNotifierService::healthJson() const
{
    return {
        {QStringLiteral("mode"), watcherModeName(watcherMode())},
        {QStringLiteral("watcherOwner"), watcherOwner()},
        {QStringLiteral("hostRegistered"), hostRegistered()},
        {QStringLiteral("itemCount"), itemCount()},
        {QStringLiteral("menuClientCount"), menuClientCount()},
        {QStringLiteral("lastError"), lastError()},
        {QStringLiteral("healthWarning"), m_lastHealthWarning},
    };
}

bool StatusNotifierService::hasMenuForItem(const QString &itemKey) const
{
    const ItemSnapshot snapshot = m_model->item(itemKey);
    return !snapshot.menuPath.isEmpty();
}

bool StatusNotifierService::hasUsableMenuForItem(const QString &itemKey) const
{
    const auto *menu = m_menus.value(itemKey);
    if (!menu)
        return false;
    return menu->state() != static_cast<int>(DBusMenuLifecycleState::Unavailable)
        && menu->state() != static_cast<int>(DBusMenuLifecycleState::Error)
        && menu->state() != static_cast<int>(DBusMenuLifecycleState::Stopped);
}

QObject *StatusNotifierService::menuModelForItem(const QString &itemKey) const
{
    return m_menuModels.value(itemKey);
}

int StatusNotifierService::menuStateForItem(const QString &itemKey) const
{
    const auto *menu = m_menus.value(itemKey);
    return menu ? menu->state()
                : static_cast<int>(DBusMenuLifecycleState::Unavailable);
}

QString StatusNotifierService::displayTitleForItem(const QString &itemKey) const
{
    const ItemSnapshot snapshot = m_model->item(itemKey);
    if (!snapshot.tooltipTitle.isEmpty())
        return snapshot.tooltipTitle;
    if (!snapshot.title.isEmpty())
        return snapshot.title;
    if (!snapshot.id.isEmpty())
        return snapshot.id;
    return QStringLiteral("Tray item");
}

QString StatusNotifierService::iconSourceForItem(const QString &itemKey) const
{
    return m_iconStore->hasIcon(itemKey) ? m_iconStore->imageSource(itemKey) : QString();
}

QString StatusNotifierService::tooltipTitleForItem(const QString &itemKey) const
{
    const ItemSnapshot snapshot = m_model->item(itemKey);
    return snapshot.tooltipTitle.isEmpty() ? snapshot.title : snapshot.tooltipTitle;
}

QString StatusNotifierService::tooltipDescriptionForItem(const QString &itemKey) const
{
    return m_model->item(itemKey).tooltipDescription;
}

void StatusNotifierService::activate(const QString &itemKey, int x, int y)
{
    if (auto *proxy = m_proxies.value(itemKey))
        proxy->activate(x, y);
}

void StatusNotifierService::secondaryActivate(const QString &itemKey, int x, int y)
{
    if (auto *proxy = m_proxies.value(itemKey))
        proxy->secondaryActivate(x, y);
}

void StatusNotifierService::contextMenu(const QString &itemKey, int x, int y)
{
    if (auto *proxy = m_proxies.value(itemKey))
        proxy->contextMenu(x, y);
}

void StatusNotifierService::scroll(const QString &itemKey, int delta, const QString &orientation)
{
    if (auto *proxy = m_proxies.value(itemKey))
        proxy->scroll(delta, orientation);
}

void StatusNotifierService::openMenu(const QString &itemKey)
{
    prepareMenuForPresentation(itemKey);
}

void StatusNotifierService::prepareMenuForPresentation(const QString &itemKey, int nodeId)
{
    if (auto *menu = m_menus.value(itemKey))
        menu->prepareForPresentation(nodeId);
}

void StatusNotifierService::aboutToShowMenu(const QString &itemKey, int nodeId)
{
    prepareMenuForPresentation(itemKey, nodeId);
}

void StatusNotifierService::applyUnreadCount(const QString &sender, const QString &entry,
                                             int count, bool visible)
{
    if (visible && count > 0) {
        m_unreadBySender[sender].insert(entry, count);
        resolveBusProcess(sender);
    } else if (const auto found = m_unreadBySender.find(sender); found != m_unreadBySender.end()) {
        found->remove(entry);
        if (found->isEmpty()) {
            m_unreadBySender.erase(found);
            releaseBusProcess(sender);
        }
    }
    refreshUnreadCounts();
}

void StatusNotifierService::resolveBusProcess(const QString &uniqueName)
{
    if (!uniqueName.startsWith(QLatin1Char(':')) || m_busProcesses.contains(uniqueName)
        || m_pendingBusProcesses.contains(uniqueName))
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    QDBusMessage request = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("GetConnectionUnixProcessID"));
    request << uniqueName;
    m_pendingBusProcesses.insert(uniqueName);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(request), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, uniqueName](QDBusPendingCallWatcher *finished) {
        const QDBusPendingReply<uint> reply = *finished;
        finished->deleteLater();
        m_pendingBusProcesses.remove(uniqueName);
        if (reply.isValid() && busNameInUse(uniqueName)) {
            m_busProcesses.insert(uniqueName, reply.value());
            refreshUnreadCounts();
        }
    });
}

void StatusNotifierService::releaseBusProcess(const QString &uniqueName)
{
    if (!busNameInUse(uniqueName))
        m_busProcesses.remove(uniqueName);
}

bool StatusNotifierService::busNameInUse(const QString &uniqueName) const
{
    if (m_unreadBySender.contains(uniqueName))
        return true;
    const QStringList keys = m_model->keys();
    return std::any_of(keys.cbegin(), keys.cend(), [&](const QString &key) {
        return m_model->item(key).address.uniqueOwner == uniqueName;
    });
}

void StatusNotifierService::refreshUnreadCounts()
{
    const QStringList keys = m_model->keys();
    for (const QString &key : keys) {
        const QString owner = m_model->item(key).address.uniqueOwner;
        const uint ownerProcess = m_busProcesses.value(owner);
        int count = 0;
        for (auto sender = m_unreadBySender.cbegin(); sender != m_unreadBySender.cend(); ++sender) {
            if (sender.key() != owner
                && (ownerProcess == 0 || m_busProcesses.value(sender.key()) != ownerProcess))
                continue;
            int senderCount = 0;
            for (const int entryCount : *sender)
                senderCount += entryCount;
            count = std::max(count, senderCount);
        }
        m_model->setUnreadCount(key, count);
    }
}

void StatusNotifierService::setBusProcessForTest(const QString &uniqueName, uint processId)
{
    m_busProcesses.insert(uniqueName, processId);
}

void StatusNotifierService::upsertTestItem(const ItemSnapshot &snapshot)
{
    if (!snapshot.address.isValid())
        return;
    ItemSnapshot copy = snapshot;
    copy.ready = true;
    copy.generation = copy.generation == 0 ? m_nextGeneration++ : copy.generation;
    applySnapshotProjection(copy);
}

void StatusNotifierService::removeTestItem(const QString &key)
{
    removeItem(key);
}

void StatusNotifierService::onItemRegistered(const ItemAddress &address)
{
    ensureProxy(address);
}

void StatusNotifierService::onItemUnregistered(const QString &key)
{
    removeItem(key);
}

void StatusNotifierService::onItemOwnerVanished(const QString &key, const QString &)
{
    removeItem(key);
}

void StatusNotifierService::onWatcherStateChanged()
{
    emit stateChanged();
}

void StatusNotifierService::ensureProxy(const ItemAddress &address)
{
    if (!address.isValid())
        return;
    const QString key = address.key();
    removeItem(key);
    auto *proxy = new RustStatusNotifierItemProxy;
    proxy->setParent(this);
    proxy->configure(address.service, address.objectPath, address.uniqueOwner, m_nextGeneration++);
    m_proxies.insert(key, proxy);
    connect(proxy, &RustStatusNotifierItemProxy::snapshotChanged, this,
            [this](const QMap<QString, QVariant> &values) {
        applySnapshotProjection(snapshotFromRust(values));
    });
    connect(proxy, &RustStatusNotifierItemProxy::actionFailed, this,
            [this](const QString &, const QString &error) { emit healthWarning(error); });
    proxy->start();
}

void StatusNotifierService::removeItem(const QString &key)
{
    const bool hadState = m_proxies.contains(key) || m_menus.contains(key)
        || m_model->contains(key) || m_iconStore->hasIcon(key);
    if (!hadState)
        return;
    bool modelRemoved = false;
    const QString owner = m_model->item(key).address.uniqueOwner;
    {
        const ProjectionMutationGuard guard(this);
        if (auto *proxy = m_proxies.take(key)) {
            proxy->stop();
            proxy->deleteLater();
        }
        if (auto *menu = m_menus.take(key)) {
            menu->stop();
            menu->deleteLater();
        }
        m_menuModels.remove(key);
        m_iconStore->clearItem(key);
        modelRemoved = m_model->removeKey(key);
    }
    releaseBusProcess(owner);
    bumpPresentationRevision();
    if (modelRemoved)
        emit stateChanged();
}

void StatusNotifierService::applySnapshotProjection(const ItemSnapshot &snapshot)
{
    if (!snapshot.address.isValid() || !snapshot.ready)
        return;

    const QString key = snapshot.address.key();
    const bool hasCommittedSnapshot = m_model->contains(key);
    const ItemSnapshot previous = hasCommittedSnapshot ? m_model->item(key) : ItemSnapshot{};
    const bool iconChanged = !hasCommittedSnapshot || !iconInputsEqual(previous, snapshot);
    MenuIdentityChange menuChange = MenuIdentityChange::Unchanged;
    {
        const ProjectionMutationGuard guard(this);
        if (iconChanged)
            m_iconStore->updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
        const QString source = m_iconStore->hasIcon(key) ? m_iconStore->imageSource(key)
                                                          : QString();
        menuChange = reconcileMenu(snapshot);
        m_model->upsert(snapshot, source);
    }
    resolveBusProcess(snapshot.address.uniqueOwner);
    refreshUnreadCounts();

    // A presentation revision is the commit marker for a coherent StatusNotifier projection.
    bumpPresentationRevision();
    if (menuChange == MenuIdentityChange::Changed)
        emit menuClientChanged(key);
    emit itemChanged(key);
    emit stateChanged();
}

StatusNotifierService::MenuIdentityChange
StatusNotifierService::reconcileMenu(const ItemSnapshot &snapshot)
{
    const QString key = snapshot.address.key();
    if (!snapshot.address.isValid())
        return MenuIdentityChange::Unchanged;
    if (auto *existing = m_menus.value(key)) {
        if (existing->menuPath() == snapshot.menuPath
            && existing->itemGeneration() == snapshot.generation)
            return MenuIdentityChange::Unchanged;
    }
    if (snapshot.menuPath.isEmpty()) {
        if (auto *menu = m_menus.take(key)) {
            menu->stop();
            menu->deleteLater();
            m_menuModels.remove(key);
            return MenuIdentityChange::Changed;
        }
        return MenuIdentityChange::Unchanged;
    }
    if (auto *old = m_menus.take(key)) {
        old->stop();
        old->deleteLater();
        m_menuModels.remove(key);
    }
    auto *menu = new RustDBusMenuController(this);
    const QString destination = snapshot.address.service;
    menu->configure(destination, snapshot.menuPath, snapshot.generation);
    auto *model = new RustDBusMenuModel(menu);
    model->configureIconStore(m_iconStore.get(), key);
    m_menus.insert(key, menu);
    m_menuModels.insert(key, model);
    connect(model, &RustDBusMenuModel::activateRequested, menu,
            [menu](int nodeId) { menu->activate(nodeId); });
    connect(menu, &RustDBusMenuController::layoutReady, this,
            [this, key, menu, model](quint32 revision, int parentId, const QVariant &root) {
        if (m_menus.value(key) != menu || m_menuModels.value(key) != model)
            return;
        Q_UNUSED(revision)
        const QJsonDocument document = QJsonDocument::fromJson(root.toString().toUtf8());
        if (!document.isObject()) {
            emit healthWarning(QStringLiteral("Rust DBusMenu controller returned an invalid layout"));
            return;
        }
        if (model->replaceSubtreeFromJson(parentId, document.object()) != 0)
            emit healthWarning(QStringLiteral("Rust DBusMenu model rejected a layout subtree"));
    });
    connect(menu, &RustDBusMenuController::propertiesReady, this,
            [this, key, menu, model](const QVariant &payload) {
        if (m_menus.value(key) != menu || m_menuModels.value(key) != model)
            return;
        const QJsonDocument document = QJsonDocument::fromJson(payload.toString().toUtf8());
        if (!document.isObject()) {
            emit healthWarning(QStringLiteral("Rust DBusMenu controller returned invalid property updates"));
            return;
        }
        const QJsonObject updatesDocument = document.object();
        if (!model->updatePropertiesFromJson(updatesDocument)) {
            menu->requestLayout(0);
            return;
        }

    });
    connect(menu, &RustDBusMenuController::menuContentChanged, this,
            [this, key, menu] {
                if (m_stopping || m_projectionMutationDepth > 0 || m_menus.value(key) != menu)
                    return;
                bumpPresentationRevision();
                emit menuContentChanged(key);
            });
    connect(menu, &RustDBusMenuController::changed, this,
            [this, key, menu] {
        if (!m_stopping && m_menus.value(key) == menu)
            emit stateChanged();
    });
    connect(menu, &RustDBusMenuController::failed, this,
            [this](const QString &error) { emit healthWarning(error); });
    return MenuIdentityChange::Changed;
}

void StatusNotifierService::bumpPresentationRevision()
{
    ++m_presentationRevision;
    emit presentationRevisionChanged();
}

} // namespace Astrea::StatusNotifier
