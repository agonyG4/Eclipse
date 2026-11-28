#include "statusnotifier/StatusNotifierTypes.hpp"

#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QBuffer>
#include <QImage>
#include <QSet>
#include <QTimer>

using namespace Astrea::StatusNotifier;

namespace Astrea::StatusNotifier {
struct StatusNotifierPixmap {
    int width = 0;
    int height = 0;
    QByteArray bytes;

    bool operator==(const StatusNotifierPixmap &other) const
    {
        return width == other.width && height == other.height && bytes == other.bytes;
    }
};

using StatusNotifierPixmapList = QList<StatusNotifierPixmap>;

struct StatusNotifierToolTip {
    QString iconName;
    StatusNotifierPixmapList iconPixmaps;
    QString title;
    QString description;
};

struct DBusMenuPropertyUpdate {
    int id = 0;
    QVariantMap properties;

    bool operator==(const DBusMenuPropertyUpdate &other) const
    {
        return id == other.id && properties == other.properties;
    }
};

struct DBusMenuRemovedProperties {
    int id = 0;
    QStringList properties;

    bool operator==(const DBusMenuRemovedProperties &other) const
    {
        return id == other.id && properties == other.properties;
    }
};

}

Q_DECLARE_METATYPE(Astrea::StatusNotifier::StatusNotifierPixmap)
Q_DECLARE_METATYPE(Astrea::StatusNotifier::StatusNotifierPixmapList)
Q_DECLARE_METATYPE(Astrea::StatusNotifier::StatusNotifierToolTip)
Q_DECLARE_METATYPE(Astrea::StatusNotifier::DBusMenuPropertyUpdate)
Q_DECLARE_METATYPE(QList<Astrea::StatusNotifier::DBusMenuPropertyUpdate>)
Q_DECLARE_METATYPE(Astrea::StatusNotifier::DBusMenuRemovedProperties)
Q_DECLARE_METATYPE(QList<Astrea::StatusNotifier::DBusMenuRemovedProperties>)

QDBusArgument &operator<<(QDBusArgument &argument,
                          const Astrea::StatusNotifier::StatusNotifierPixmap &pixmap)
{
    argument.beginStructure();
    argument << pixmap.width << pixmap.height << pixmap.bytes;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument,
                                Astrea::StatusNotifier::StatusNotifierPixmap &pixmap)
{
    argument.beginStructure();
    argument >> pixmap.width >> pixmap.height >> pixmap.bytes;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument,
                          const Astrea::StatusNotifier::StatusNotifierToolTip &tooltip)
{
    argument.beginStructure();
    argument << tooltip.iconName << tooltip.iconPixmaps << tooltip.title << tooltip.description;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument,
                                Astrea::StatusNotifier::StatusNotifierToolTip &tooltip)
{
    argument.beginStructure();
    argument >> tooltip.iconName >> tooltip.iconPixmaps >> tooltip.title >> tooltip.description;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument,
                          const Astrea::StatusNotifier::DBusMenuPropertyUpdate &update)
{
    argument.beginStructure();
    argument << update.id << update.properties;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument,
                                Astrea::StatusNotifier::DBusMenuPropertyUpdate &update)
{
    argument.beginStructure();
    argument >> update.id >> update.properties;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument,
                          const Astrea::StatusNotifier::DBusMenuRemovedProperties &removed)
{
    argument.beginStructure();
    argument << removed.id << removed.properties;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument,
                                Astrea::StatusNotifier::DBusMenuRemovedProperties &removed)
{
    argument.beginStructure();
    argument >> removed.id >> removed.properties;
    argument.endStructure();
    return argument;
}

namespace Astrea::StatusNotifier {
void registerStatusNotifierDBusMetaTypes()
{
    static const bool registered = [] {
        qDBusRegisterMetaType<StatusNotifierPixmap>();
        qDBusRegisterMetaType<StatusNotifierPixmapList>();
        qDBusRegisterMetaType<StatusNotifierToolTip>();
        qDBusRegisterMetaType<DBusMenuPropertyUpdate>();
        qDBusRegisterMetaType<QList<DBusMenuPropertyUpdate>>();
        qDBusRegisterMetaType<DBusMenuRemovedProperties>();
        qDBusRegisterMetaType<QList<DBusMenuRemovedProperties>>();
        return true;
    }();
    Q_UNUSED(registered)
}

}

namespace Astrea::StatusNotifier {
struct FixtureMenuLayoutNodeWire {
    int id = 0;
    QVariantMap properties;
    QList<FixtureMenuLayoutNodeWire> children;
};

struct FixtureMenuLayoutReply {
    quint32 revision = 0;
    FixtureMenuLayoutNodeWire root;
};
}

Q_DECLARE_METATYPE(Astrea::StatusNotifier::FixtureMenuLayoutNodeWire)
Q_DECLARE_METATYPE(Astrea::StatusNotifier::FixtureMenuLayoutReply)

QDBusArgument &operator<<(QDBusArgument &argument,
                          const Astrea::StatusNotifier::FixtureMenuLayoutNodeWire &node)
{
    argument.beginStructure();
    argument << node.id << node.properties;
    QVariantList children;
    for (const auto &child : node.children)
        children.append(QVariant::fromValue(child));
    argument << children;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument,
                                Astrea::StatusNotifier::FixtureMenuLayoutNodeWire &node)
{
    argument.beginStructure();
    QVariantList children;
    argument >> node.id >> node.properties >> children;
    argument.endStructure();
    node.children.clear();
    for (const QVariant &value : children) {
        if (value.canConvert<Astrea::StatusNotifier::FixtureMenuLayoutNodeWire>())
            node.children.append(value.value<Astrea::StatusNotifier::FixtureMenuLayoutNodeWire>());
    }
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument,
                          const Astrea::StatusNotifier::FixtureMenuLayoutReply &reply)
{
    argument.beginStructure();
    argument << reply.revision << reply.root;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument,
                                Astrea::StatusNotifier::FixtureMenuLayoutReply &reply)
{
    argument.beginStructure();
    argument >> reply.revision >> reply.root;
    argument.endStructure();
    return argument;
}

namespace {

class FixtureItem final : public QObject {
    Q_OBJECT

public:
    StatusNotifierPixmapList pixmaps{{1, 1, QByteArray::fromHex("ff3366cc")}};
    StatusNotifierPixmapList attentionPixmaps{{1, 1, QByteArray::fromHex("ff22dd44")}};
    int activateCalls = 0;
    int secondaryCalls = 0;
    int contextCalls = 0;
    int scrollCalls = 0;
    int lastX = 0;
    int lastY = 0;
    int lastDelta = 0;
    QString lastOrientation;
    bool itemIsMenuValue = false;
    QString titleValue = QStringLiteral("Integration tray item");
    QString statusValue = QStringLiteral("Active");
    QString menuPathValue = QStringLiteral("/org/test/MenuA");

signals:
    void refreshRequested();
    void iconRefreshRequested();
    void attentionRefreshRequested();
    void statusRefreshRequested(const QString &status);
};

class FixtureItemAdaptor final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category)
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QString IconName READ iconName)
    Q_PROPERTY(StatusNotifierPixmapList IconPixmap READ iconPixmap)
    Q_PROPERTY(QString AttentionIconName READ attentionIconName)
    Q_PROPERTY(StatusNotifierPixmapList AttentionIconPixmap READ attentionIconPixmap)
    Q_PROPERTY(QString OverlayIconName READ overlayIconName)
    Q_PROPERTY(StatusNotifierPixmapList OverlayIconPixmap READ overlayIconPixmap)
    Q_PROPERTY(StatusNotifierToolTip ToolTip READ toolTip)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
    Q_PROPERTY(QDBusObjectPath Menu READ menu)
    Q_PROPERTY(int ActivateCalls READ activateCalls)
    Q_PROPERTY(int SecondaryActivateCalls READ secondaryActivateCalls)
    Q_PROPERTY(int ContextMenuCalls READ contextMenuCalls)
    Q_PROPERTY(int ScrollCalls READ scrollCalls)
    Q_PROPERTY(int LastX READ lastX)
    Q_PROPERTY(int LastY READ lastY)
    Q_PROPERTY(int LastDelta READ lastDelta)
    Q_PROPERTY(QString LastOrientation READ lastOrientation)

public:
    explicit FixtureItemAdaptor(FixtureItem *item)
        : QDBusAbstractAdaptor(item), m_item(item)
    {
        connect(m_item, &FixtureItem::refreshRequested, this, &FixtureItemAdaptor::NewTitle);
        connect(m_item, &FixtureItem::iconRefreshRequested, this, &FixtureItemAdaptor::NewIcon);
        connect(m_item, &FixtureItem::attentionRefreshRequested,
                this, &FixtureItemAdaptor::NewAttentionIcon);
        connect(m_item, &FixtureItem::statusRefreshRequested, this,
                &FixtureItemAdaptor::NewStatus);
    }

    QString category() const { return QStringLiteral("ApplicationStatus"); }
    QString id() const { return QStringLiteral("integration-item"); }
    QString title() const { return m_item->titleValue; }
    QString status() const { return m_item->statusValue; }
    QString iconName() const { return {}; }
    StatusNotifierPixmapList iconPixmap() const { return m_item->pixmaps; }
    QString attentionIconName() const { return {}; }
    StatusNotifierPixmapList attentionIconPixmap() const { return m_item->attentionPixmaps; }
    QString overlayIconName() const { return {}; }
    StatusNotifierPixmapList overlayIconPixmap() const { return {}; }
    StatusNotifierToolTip toolTip() const
    {
        return {QString(), {}, QStringLiteral("Exact tooltip title"),
                QStringLiteral("Exact tooltip body")};
    }
    bool itemIsMenu() const { return m_item->itemIsMenuValue; }
    QDBusObjectPath menu() const
    {
        return QDBusObjectPath(m_item->menuPathValue.isEmpty()
                                   ? QStringLiteral("/") : m_item->menuPathValue);
    }
    int activateCalls() const { return m_item->activateCalls; }
    int secondaryActivateCalls() const { return m_item->secondaryCalls; }
    int contextMenuCalls() const { return m_item->contextCalls; }
    int scrollCalls() const { return m_item->scrollCalls; }
    int lastX() const { return m_item->lastX; }
    int lastY() const { return m_item->lastY; }
    int lastDelta() const { return m_item->lastDelta; }
    QString lastOrientation() const { return m_item->lastOrientation; }

public slots:
    void Activate(int x, int y) { ++m_item->activateCalls; m_item->lastX = x; m_item->lastY = y; }
    void SecondaryActivate(int x, int y)
    { ++m_item->secondaryCalls; m_item->lastX = x; m_item->lastY = y; }
    void ContextMenu(int x, int y)
    { ++m_item->contextCalls; m_item->lastX = x; m_item->lastY = y; }
    void Scroll(int delta, const QString &orientation)
    {
        ++m_item->scrollCalls;
        m_item->lastDelta = delta;
        m_item->lastOrientation = orientation;
    }

signals:
    void NewTitle();
    void NewIcon();
    void NewAttentionIcon();
    void NewOverlayIcon();
    void NewToolTip();
    void NewStatus(const QString &status);

private:
    FixtureItem *m_item = nullptr;
};

class FixtureMenu final : public QObject, public QDBusContext {
    Q_OBJECT

public:
    quint32 revision = 4;
    bool submenuUpdated = false;
    bool emptyMenu = false;
    bool lazySubmenu = false;
    bool failAboutToShow = false;
    bool failEvent = false;
    bool nestedIconUpdated = false;
    bool nestedIconRemoved = false;
    int eventCount = 0;
    int aboutToShowCount = 0;
    int rootAboutToShowCount = 0;
    int lastAboutToShowNode = -1;

    FixtureMenuLayoutNodeWire root() const
    {
        FixtureMenuLayoutNodeWire root;
        root.id = 0;
        if (emptyMenu)
            return root;
        FixtureMenuLayoutNodeWire tools;
        tools.id = 10;
        tools.properties = {{QStringLiteral("label"), submenuUpdated
                                  ? QStringLiteral("_Tools updated")
                                  : QStringLiteral("_Tools")},
                             {QStringLiteral("children-display"), QStringLiteral("submenu")}};
        FixtureMenuLayoutNodeWire open;
        open.id = 11;
        open.properties = {{QStringLiteral("label"), submenuUpdated
                                ? QStringLiteral("Open updated")
                                : QStringLiteral("Open")},
                           {QStringLiteral("enabled"), true},
                           {QStringLiteral("toggle-type"), QStringLiteral("checkmark")},
                           {QStringLiteral("toggle-state"), 1}};
        FixtureMenuLayoutNodeWire nested;
        nested.id = 20;
        nested.properties = {{QStringLiteral("label"), submenuUpdated
                                  ? QStringLiteral("More updated")
                                  : QStringLiteral("More")},
                             {QStringLiteral("children-display"), QStringLiteral("submenu")}};
        FixtureMenuLayoutNodeWire leaf;
        leaf.id = 30;
        QImage iconImage(1, 1, QImage::Format_ARGB32);
        iconImage.fill(nestedIconUpdated ? qRgba(0xe1, 0x42, 0x73, 0xff)
                                         : qRgba(0x31, 0x72, 0xb5, 0xff));
        QByteArray iconData;
        QBuffer iconBuffer(&iconData);
        iconBuffer.open(QIODevice::WriteOnly);
        iconImage.save(&iconBuffer, "PNG");
        leaf.properties = {{QStringLiteral("label"), QStringLiteral("Leaf")},
                           {QStringLiteral("enabled"), true},
                           {QStringLiteral("icon-data"), iconData}};
        if (nestedIconRemoved)
            leaf.properties.remove(QStringLiteral("icon-data"));
        nested.children = {leaf};
        tools.children = lazySubmenu ? QList<FixtureMenuLayoutNodeWire>{}
                                     : QList<FixtureMenuLayoutNodeWire>{open, nested};
        FixtureMenuLayoutNodeWire separator;
        separator.id = 12;
        separator.properties = {{QStringLiteral("type"), QStringLiteral("separator")}};
        root.children = {tools, separator};
        return root;
    }

signals:
    void layoutUpdated(quint32 revision, int parentId);
    void itemsPropertiesUpdated(const QList<DBusMenuPropertyUpdate> &updated,
                                const QList<DBusMenuRemovedProperties> &removed);
};

class FixtureMenuAdaptor final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(int EventCount READ eventCount)
    Q_PROPERTY(int AboutToShowCount READ aboutToShowCount)
    Q_PROPERTY(int RootAboutToShowCount READ rootAboutToShowCount)
    Q_PROPERTY(int LastAboutToShowNode READ lastAboutToShowNode)

public:
    explicit FixtureMenuAdaptor(FixtureMenu *menu)
        : QDBusAbstractAdaptor(menu), m_menu(menu)
    {
        connect(m_menu, &FixtureMenu::layoutUpdated, this, &FixtureMenuAdaptor::LayoutUpdated);
        connect(m_menu, &FixtureMenu::itemsPropertiesUpdated, this,
                &FixtureMenuAdaptor::ItemsPropertiesUpdated);
    }

    int eventCount() const { return m_menu->eventCount; }
    int aboutToShowCount() const { return m_menu->aboutToShowCount; }
    int rootAboutToShowCount() const { return m_menu->rootAboutToShowCount; }
    int lastAboutToShowNode() const { return m_menu->lastAboutToShowNode; }

public slots:
    FixtureMenuLayoutReply GetLayout(int parentId, int, const QStringList &)
    {
        const FixtureMenuLayoutNodeWire fullRoot = m_menu->root();
        if (parentId == 0)
            return {m_menu->revision, fullRoot};
        if (parentId == 10) {
            for (const auto &node : fullRoot.children) {
                if (node.id == parentId)
                    return {m_menu->revision, node};
            }
        }
        if (parentId == 20) {
            for (const auto &node : fullRoot.children) {
                for (const auto &child : node.children) {
                    if (child.id == parentId)
                        return {m_menu->revision, child};
                }
            }
        }
        FixtureMenuLayoutNodeWire unknown;
        unknown.id = parentId;
        return {m_menu->revision, unknown};
    }
    FixtureMenuLayoutNodeWire GetLayoutRoot(int parentId, int, const QStringList &)
    {
        const FixtureMenuLayoutNodeWire fullRoot = m_menu->root();
        if (parentId == 0)
            return fullRoot;
        for (const auto &node : fullRoot.children) {
            if (node.id == parentId)
                return node;
            for (const auto &child : node.children) {
                if (child.id == parentId)
                    return child;
            }
        }
        FixtureMenuLayoutNodeWire unknown;
        unknown.id = parentId;
        return unknown;
    }
    bool AboutToShow(int nodeId)
    {
        ++m_menu->aboutToShowCount;
        m_menu->lastAboutToShowNode = nodeId;
        if (m_menu->failAboutToShow && nodeId != 0) {
            m_menu->sendErrorReply(QDBusError::Failed, QStringLiteral("fixture AboutToShow failure"));
            return false;
        }
        if (nodeId == 0)
            ++m_menu->rootAboutToShowCount;
        if (nodeId == 10) {
            m_menu->lazySubmenu = false;
            m_menu->submenuUpdated = true;
            ++m_menu->revision;
        }
        if (nodeId == 20) {
            m_menu->submenuUpdated = true;
            ++m_menu->revision;
        }
        return nodeId == 10 || nodeId == 20;
    }
    void Event(int, const QString &, const QDBusVariant &, quint32)
    {
        if (m_menu->failEvent) {
            m_menu->sendErrorReply(QDBusError::Failed, QStringLiteral("fixture Event failure"));
            return;
        }
        ++m_menu->eventCount;
    }
    void SetSubmenuUpdated(bool updated)
    {
        m_menu->submenuUpdated = updated;
        ++m_menu->revision;
        emit m_menu->layoutUpdated(m_menu->revision, 0);
    }
    void SetEmptyMenu(bool empty)
    {
        m_menu->emptyMenu = empty;
        ++m_menu->revision;
        emit m_menu->layoutUpdated(m_menu->revision, 0);
    }
    void EmitPropertyUpdate(const QString &label)
    {
        DBusMenuPropertyUpdate update;
        update.id = 11;
        update.properties = {{QStringLiteral("label"), label}};
        emit m_menu->itemsPropertiesUpdated({update}, {});
    }

    void EmitRemovedProperty()
    {
        DBusMenuRemovedProperties removed;
        removed.id = 11;
        removed.properties = {QStringLiteral("label")};
        emit m_menu->itemsPropertiesUpdated({}, {removed});
    }

    void EmitRemovedNestedIcon()
    {
        m_menu->nestedIconRemoved = true;
        DBusMenuRemovedProperties removed;
        removed.id = 30;
        removed.properties = {QStringLiteral("icon-data")};
        emit m_menu->itemsPropertiesUpdated({}, {removed});
    }

    void EmitUpdatedNestedIcon()
    {
        m_menu->nestedIconUpdated = true;
        m_menu->nestedIconRemoved = false;
        QImage image(1, 1, QImage::Format_ARGB32);
        image.fill(qRgba(0xe1, 0x42, 0x73, 0xff));
        QByteArray iconData;
        QBuffer buffer(&iconData);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        DBusMenuPropertyUpdate update;
        update.id = 30;
        update.properties = {{QStringLiteral("icon-data"), iconData}};
        emit m_menu->itemsPropertiesUpdated({update}, {});
    }

    void EmitUnknownPropertyUpdate()
    {
        DBusMenuPropertyUpdate update;
        update.id = 999;
        update.properties = {{QStringLiteral("label"), QStringLiteral("Unknown node")}};
        emit m_menu->itemsPropertiesUpdated({update}, {});
    }

    void SetAboutToShowError(bool fail)
    {
        m_menu->failAboutToShow = fail;
    }

    void SetEventError(bool fail)
    {
        m_menu->failEvent = fail;
    }

signals:
    void LayoutUpdated(quint32 revision, int parentId);
    void ItemsPropertiesUpdated(const QList<DBusMenuPropertyUpdate> &updated,
                                const QList<DBusMenuRemovedProperties> &removed);

private:
    FixtureMenu *m_menu = nullptr;
};

class FixtureWatcher final : public QObject {
    Q_OBJECT

public:
    explicit FixtureWatcher(const QDBusConnection &bus, QObject *parent = nullptr)
        : QObject(parent), m_bus(bus)
    {
    }

    QStringList registeredItems() const { return {}; }
    bool hostRegistered() const { return m_hostRegistered; }

    bool claim(const QString &name)
    {
        return m_bus.registerService(name) == QDBusConnectionInterface::ServiceRegistered;
    }

    bool release(const QString &name)
    {
        return m_bus.unregisterService(name);
    }

    bool releaseItemServiceName()
    {
        return m_bus.unregisterService(QStringLiteral("org.astrea.tests.StatusNotifierFixtureItem"));
    }

    bool reacquireItemServiceName()
    {
        return m_bus.registerService(QStringLiteral("org.astrea.tests.StatusNotifierFixtureItem"))
            == QDBusConnectionInterface::ServiceRegistered;
    }

public slots:
    void RegisterStatusNotifierHost(const QString &)
    {
        if (m_hostRegistered)
            return;
        m_hostRegistered = true;
        emit hostRegisteredChanged();
        emit StatusNotifierHostRegistered();
    }
    void RegisterStatusNotifierItem(const QString &) { }
    void UnregisterStatusNotifierItem(const QString &) { }

signals:
    void hostRegisteredChanged();
    void StatusNotifierHostRegistered();

private:
    QDBusConnection m_bus;
    bool m_hostRegistered = false;
};

class FixtureFreedesktopWatcherAdaptor final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ registeredItems)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)

public:
    explicit FixtureFreedesktopWatcherAdaptor(FixtureWatcher *watcher)
        : QDBusAbstractAdaptor(watcher), m_watcher(watcher)
    {
        connect(m_watcher, &FixtureWatcher::StatusNotifierHostRegistered, this,
                &FixtureFreedesktopWatcherAdaptor::StatusNotifierHostRegistered);
    }

    QStringList registeredItems() const { return m_watcher->registeredItems(); }
    bool hostRegistered() const { return m_watcher->hostRegistered(); }
    int protocolVersion() const { return 0; }

public slots:
    void RegisterStatusNotifierHost(const QString &host)
    { m_watcher->RegisterStatusNotifierHost(host); }
    void RegisterStatusNotifierItem(const QString &item)
    { m_watcher->RegisterStatusNotifierItem(item); }
    void UnregisterStatusNotifierItem(const QString &item)
    { m_watcher->UnregisterStatusNotifierItem(item); }

signals:
    void StatusNotifierItemRegistered(const QString &service);
    void StatusNotifierItemUnregistered(const QString &service);
    void StatusNotifierHostRegistered();

private:
    FixtureWatcher *m_watcher = nullptr;
};

class FixtureKdeWatcherAdaptor final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ registeredItems)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)

public:
    explicit FixtureKdeWatcherAdaptor(FixtureWatcher *watcher)
        : QDBusAbstractAdaptor(watcher), m_watcher(watcher)
    {
        connect(m_watcher, &FixtureWatcher::StatusNotifierHostRegistered, this,
                &FixtureKdeWatcherAdaptor::StatusNotifierHostRegistered);
    }

    QStringList registeredItems() const { return m_watcher->registeredItems(); }
    bool hostRegistered() const { return m_watcher->hostRegistered(); }
    int protocolVersion() const { return 0; }

public slots:
    void RegisterStatusNotifierHost(const QString &host)
    { m_watcher->RegisterStatusNotifierHost(host); }
    void RegisterStatusNotifierItem(const QString &item)
    { m_watcher->RegisterStatusNotifierItem(item); }
    void UnregisterStatusNotifierItem(const QString &item)
    { m_watcher->UnregisterStatusNotifierItem(item); }

signals:
    void StatusNotifierItemRegistered(const QString &service);
    void StatusNotifierItemUnregistered(const QString &service);
    void StatusNotifierHostRegistered();

private:
    FixtureWatcher *m_watcher = nullptr;
};

class FixtureControl final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.astrea.tests.StatusNotifierFixture")
    Q_PROPERTY(bool Ready READ ready CONSTANT)
    Q_PROPERTY(QString LastError READ lastError NOTIFY lastErrorChanged)

public:
    FixtureControl(FixtureItem *item, FixtureMenu *menu, FixtureWatcher *watcher,
                   QObject *parent = nullptr)
        : QObject(parent), m_item(item), m_menu(menu), m_watcher(watcher)
    {
    }

    bool ready() const { return true; }
    QString lastError() const { return m_lastError; }

public slots:
    bool RegisterServiceOnly() { return sendRegistration(QStringLiteral("org.astrea.tests.StatusNotifierFixtureItem")); }
    bool RegisterPathOnly() { return sendRegistration(QStringLiteral("/org/test/Tray")); }
    bool UnregisterServiceOnly() { return sendUnregistration(QStringLiteral("org.astrea.tests.StatusNotifierFixtureItem")); }
    bool UnregisterPathOnly() { return sendUnregistration(QStringLiteral("/org/test/Tray")); }
    bool ReleaseItemServiceName() { return m_watcher->releaseItemServiceName(); }
    bool ReacquireItemServiceName() { return m_watcher->reacquireItemServiceName(); }
    void SetItemIsMenu(bool value) { m_item->itemIsMenuValue = value; }
    void SetTitle(const QString &title)
    {
        m_item->titleValue = title;
        emit m_item->refreshRequested();
    }
    void SetMenuPath(const QString &path)
    {
        m_item->menuPathValue = path;
        emit m_item->refreshRequested();
    }
    void SetIconColor(int red, int green, int blue)
    {
        QByteArray bytes;
        bytes.append(char(0xff));
        bytes.append(char(red));
        bytes.append(char(green));
        bytes.append(char(blue));
        m_item->pixmaps = {{1, 1, bytes}};
        emit m_item->iconRefreshRequested();
    }
    void SetAttentionColor(int red, int green, int blue)
    {
        QByteArray bytes;
        bytes.append(char(0xff));
        bytes.append(char(red));
        bytes.append(char(green));
        bytes.append(char(blue));
        m_item->attentionPixmaps = {{1, 1, bytes}};
        emit m_item->attentionRefreshRequested();
    }
    void SetStatus(const QString &status)
    {
        m_item->statusValue = status;
        emit m_item->statusRefreshRequested(status);
    }
    void EmitStatusOnly(const QString &status) { emit m_item->statusRefreshRequested(status); }
    bool ClaimWatcherAlias(const QString &name) { return m_watcher->claim(name); }
    bool ReleaseWatcherAlias(const QString &name) { return m_watcher->release(name); }
    void SetEmptyMenu(bool value)
    {
        m_menu->emptyMenu = value;
        ++m_menu->revision;
        emit m_menu->layoutUpdated(m_menu->revision, 0);
    }
    void SetLazySubmenu(bool value)
    {
        m_menu->lazySubmenu = value;
        ++m_menu->revision;
        emit m_menu->layoutUpdated(m_menu->revision, 0);
    }
    void ResetCounters()
    {
        m_item->activateCalls = 0;
        m_item->secondaryCalls = 0;
        m_item->contextCalls = 0;
        m_item->scrollCalls = 0;
        m_menu->eventCount = 0;
        m_menu->aboutToShowCount = 0;
        m_menu->rootAboutToShowCount = 0;
    }
    void Exit() { QTimer::singleShot(0, qApp, &QCoreApplication::quit); }
    QString Status() const
    { return QStringLiteral("calls=%1 replyType=%2 operation=%3 error=%4")
          .arg(m_callCount).arg(m_lastReplyType).arg(m_lastOperation).arg(m_lastError); }

signals:
    void lastErrorChanged();

private:
    bool sendRegistration(const QString &registration)
    {
        return sendWatcherCall(QStringLiteral("RegisterStatusNotifierItem"), registration);
    }

    bool sendUnregistration(const QString &registration)
    {
        return sendWatcherCall(QStringLiteral("UnregisterStatusNotifierItem"), registration);
    }

    bool sendWatcherCall(const QString &method, const QString &registration)
    {
        ++m_callCount;
        QTimer::singleShot(0, this, [this, method, registration] {
            m_lastOperation = QStringLiteral("sending %1 registration=%2 owner=%3")
                .arg(method, registration, QDBusConnection::sessionBus().baseService());
            const QDBusMessage call = QDBusMessage::createMethodCall(
                QStringLiteral("org.freedesktop.StatusNotifierWatcher"),
                QStringLiteral("/StatusNotifierWatcher"),
                QStringLiteral("org.freedesktop.StatusNotifierWatcher"), method);
            QDBusMessage withArguments = call;
            withArguments << registration;
            auto *watcher = new QDBusPendingCallWatcher(
                QDBusConnection::sessionBus().asyncCall(withArguments), this);
            connect(watcher, &QDBusPendingCallWatcher::finished, this,
                    [this, watcher] {
                const QDBusMessage reply = watcher->reply();
                m_lastReplyType = static_cast<int>(reply.type());
                m_lastError = reply.errorMessage();
            if (reply.type() == QDBusMessage::ErrorMessage)
                emit lastErrorChanged();
                watcher->deleteLater();
            });
        });
        return true;
    }

    FixtureItem *m_item = nullptr;
    FixtureMenu *m_menu = nullptr;
    FixtureWatcher *m_watcher = nullptr;
    QString m_lastError;
    int m_callCount = 0;
    int m_lastReplyType = -1;
    QString m_lastOperation;
};

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    registerStatusNotifierDBusMetaTypes();
    qDBusRegisterMetaType<FixtureMenuLayoutNodeWire>();
    qDBusRegisterMetaType<FixtureMenuLayoutReply>();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.registerService(QStringLiteral("org.astrea.tests.StatusNotifierFixture"))
            != QDBusConnectionInterface::ServiceRegistered
        || bus.registerService(QStringLiteral("org.astrea.tests.StatusNotifierFixtureItem"))
            != QDBusConnectionInterface::ServiceRegistered) {
        return 2;
    }
    FixtureItem item;
    FixtureItemAdaptor itemAdaptor(&item);
    FixtureMenu menu;
    FixtureMenuAdaptor menuAdaptor(&menu);
    FixtureWatcher watcher(bus);
    FixtureFreedesktopWatcherAdaptor freedesktopWatcherAdaptor(&watcher);
    FixtureKdeWatcherAdaptor kdeWatcherAdaptor(&watcher);
    FixtureControl control(&item, &menu, &watcher);
    if (!bus.registerObject(QStringLiteral("/StatusNotifierItem"), &item,
                            QDBusConnection::ExportAdaptors)
        || !bus.registerObject(QStringLiteral("/org/test/Tray"), &item,
                            QDBusConnection::ExportAdaptors)
        || !bus.registerObject(QStringLiteral("/org/test/Menu"), &menu,
                               QDBusConnection::ExportAdaptors)
        || !bus.registerObject(QStringLiteral("/org/test/MenuA"), &menu,
                               QDBusConnection::ExportAdaptors)
        || !bus.registerObject(QStringLiteral("/org/test/MenuB"), &menu,
                               QDBusConnection::ExportAdaptors)
        || !bus.registerObject(QStringLiteral("/org/test/Menu2"), &menu,
                               QDBusConnection::ExportAdaptors)
        || !bus.registerObject(QStringLiteral("/StatusNotifierWatcher"), &watcher,
                               QDBusConnection::ExportAdaptors)
        || !bus.registerObject(QStringLiteral("/org/astrea/tests/StatusNotifierFixture"),
                               &control, QDBusConnection::ExportAllSlots
                                   | QDBusConnection::ExportAllProperties)) {
        return 2;
    }
    return app.exec();
}

#include "StatusNotifierDBusFixture.moc"
