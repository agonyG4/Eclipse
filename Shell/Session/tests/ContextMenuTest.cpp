#include "core/ContextMenuController.hpp"
#include "core/ContextMenuModel.hpp"
#include "core/ContextMenuPlacement.hpp"
#include "core/ContextMenuProviders.hpp"
#include "core/ContextMenuSurfacePolicy.hpp"
#include "core/ContextMenuSurfaceMapping.hpp"
#include "Dock/core/DockController.hpp"
#include "Dock/core/runtime/DockRuntimeBackend.hpp"
#include "apps/DesktopEntryCatalog.hpp"
#include "launch/ApplicationLauncher.hpp"
#include <astrea_system_backend/src/statusnotifier/menu_model.cxxqt.h>
#include "statusnotifier/StatusNotifierService.hpp"

#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QtTest/QtTest>

using Astrea::Shell::ContextMenuController;
using Astrea::Shell::ContextMenuModel;
using Astrea::Shell::ContextMenuPlacement;
using Astrea::Shell::ContextMenuTarget;

namespace Astrea::StatusNotifier {
struct DBusMenuNode {
    int id = 0;
    QString label;
    QString iconName;
    QString type;
    QString toggleType;
    QString childrenDisplay;
    int state = 0;
    bool enabled = true;
    bool visible = true;
    bool separator = false;
    QList<DBusMenuNode> children;
    QByteArray iconData;
    QString iconSource;
};
}

namespace {
using Astrea::StatusNotifier::DBusMenuNode;

QJsonObject statusNotifierMenuNodeJson(const DBusMenuNode &node)
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), node.id);
    object.insert(QStringLiteral("label"), node.label);
    object.insert(QStringLiteral("type"), node.separator ? QStringLiteral("separator") : node.type);
    object.insert(QStringLiteral("iconName"), node.iconName);
    object.insert(QStringLiteral("iconData"), QString::fromLatin1(node.iconData.toHex()));
    object.insert(QStringLiteral("iconSource"), node.iconSource);
    object.insert(QStringLiteral("toggleType"), node.toggleType);
    object.insert(QStringLiteral("state"), node.state);
    object.insert(QStringLiteral("enabled"), node.enabled);
    object.insert(QStringLiteral("visible"), node.visible);
    object.insert(QStringLiteral("childrenDisplay"), node.childrenDisplay);
    QJsonArray children;
    for (const DBusMenuNode &child : node.children)
        children.append(statusNotifierMenuNodeJson(child));
    object.insert(QStringLiteral("children"), children);
    return object;
}

void setStatusNotifierMenuNodes(RustDBusMenuModel *model, const QList<DBusMenuNode> &nodes)
{
    QJsonArray rows;
    for (const DBusMenuNode &node : nodes)
        rows.append(statusNotifierMenuNodeJson(node));
    model->setNodesFromJson(rows);
}

QJsonObject statusNotifierMenuNodeById(RustDBusMenuModel *model, int nodeId)
{
    return model->nodeByIdJson(nodeId);
}
} // namespace

class FakeDockRuntimeBackend final : public Astrea::Dock::DockRuntimeBackend {
public:
    using DockRuntimeBackend::DockRuntimeBackend;

    struct ActionRequest {
        QString windowId;
        Astrea::Dock::DockRuntimeAction action = Astrea::Dock::DockRuntimeAction::Activate;
    };

    bool runtimeReady() const override { return m_snapshot.authoritative; }
    bool actionReady() const override { return m_actionReady; }
    Astrea::Dock::DockRuntimeSnapshot snapshot() const override { return m_snapshot; }
    quint64 generation() const override { return m_snapshot.generation; }
    std::optional<quint64> handleTokenForWindowId(const QString &windowId) const override
    {
        for (const auto &window : m_snapshot.windows) {
            if (window.id == windowId)
                return static_cast<quint64>(qHash(windowId));
        }
        return std::nullopt;
    }
    std::optional<Astrea::Dock::DockRuntimeActionError> requestAction(
        const QString &windowId, Astrea::Dock::DockRuntimeAction action, quint64) override
    {
        if (!m_actionReady)
            return Astrea::Dock::DockRuntimeActionError::NotActionReady;
        actionRequests.append({windowId, action});
        return std::nullopt;
    }
    std::optional<Astrea::Dock::DockRuntimeActionError> setMinimizeAnchor(
        const QString &, const QRect &) override
    { return Astrea::Dock::DockRuntimeActionError::NotActionReady; }
    std::optional<Astrea::Dock::DockRuntimeActionError> clearMinimizeAnchor(
        const QString &) override
    { return Astrea::Dock::DockRuntimeActionError::NotActionReady; }
    QString diagnosticContext() const override { return QStringLiteral("test-backend"); }

    Astrea::Dock::DockRuntimeSnapshot m_snapshot;
    bool m_actionReady = false;
    QList<ActionRequest> actionRequests;
};

class ContextMenuTest final : public QObject {
    Q_OBJECT

private slots:
    void controllerStartsClosed();
    void controllerOwnsGenerationAndLifecycle();
    void controllerRejectsStaleAndInvalidActions();
    void controllerDispatchesDynamicTrayAction();
    void trayAdapterRejectsLazySubmenuActions();
    void controllerClosesWhenTargetValidatorRejects();
    void controllerSettlesWhenOutputIsRemoved();
    void dockMinimizedWindowMenuActsOnExactWindow();
    void dockTrashMenuOpensAndEmptiesOnlyAfterConfirmation();
    void overlayMappingIsOutputScoped();
    void controllerShutdownCleansUpActivePresentation();
    void dockRuntimeOnlyMenuIsCapabilityBased();
    void modelNormalizesSeparatorsAndExposesRoles();
    void modelPresentationMetricsAreExactAndContentAware();
    void modelMeasuresResolvedFontMetrics();
    void modelRejectsDepthAndNodeBounds();
    void placementFlipsAndClampsInOutputLocalCoordinates();
    void surfacePoliciesKeepInputAndLayerContracts();
};

void ContextMenuTest::controllerStartsClosed()
{
    ContextMenuController controller;

    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closed);
    QCOMPARE(controller.presentationGeneration(), quint64(0));
    QVERIFY(!controller.hasActivePresentation());
}

void ContextMenuTest::controllerOwnsGenerationAndLifecycle()
{
    ContextMenuController controller;
    ContextMenuTarget target{ContextMenuTarget::Kind::Desktop, QStringLiteral("desktop"),
                             QStringLiteral("output-1")};
    QVector<ContextMenuModel::NodeSpec> nodes{{.token = QStringLiteral("settings"),
                                               .label = QStringLiteral("Settings")}};

    QVERIFY(controller.present(target, nodes, [](const QString &) { return true; }));
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Open);
    QCOMPARE(controller.presentationGeneration(), quint64(1));
    QVERIFY(controller.hasActivePresentation());

    controller.close();
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closing);
    controller.close();
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closing);

    controller.completeClose();
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closed);
    QVERIFY(!controller.hasActivePresentation());
}

void ContextMenuTest::controllerRejectsStaleAndInvalidActions()
{
    ContextMenuController controller;
    int activations = 0;
    ContextMenuTarget target{ContextMenuTarget::Kind::DockApplication,
                             QStringLiteral("org.example.App"), QStringLiteral("output-1")};
    QVector<ContextMenuModel::NodeSpec> nodes{
        {.token = QStringLiteral("enabled"), .label = QStringLiteral("Enabled")},
        {.token = QStringLiteral("disabled"), .label = QStringLiteral("Disabled"), .enabled = false},
        {.token = QStringLiteral("hidden"), .label = QStringLiteral("Hidden"), .visible = false},
    };

    QVERIFY(controller.present(target, nodes, [&](const QString &) {
        ++activations;
        return true;
    }));
    const quint64 firstGeneration = controller.presentationGeneration();
    QVERIFY(controller.activate(firstGeneration, QStringLiteral("enabled")));
    QVERIFY(!controller.activate(firstGeneration, QStringLiteral("disabled")));
    QVERIFY(!controller.activate(firstGeneration, QStringLiteral("hidden")));
    QVERIFY(!controller.activate(firstGeneration, QStringLiteral("missing")));
    QCOMPARE(activations, 1);

    QVERIFY(controller.present(target, nodes, [&](const QString &) {
        ++activations;
        return true;
    }));
    QVERIFY(controller.presentationGeneration() > firstGeneration);
    QVERIFY(!controller.activate(firstGeneration, QStringLiteral("enabled")));

    controller.invalidateTarget();
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closing);
    QVERIFY(!controller.activate(controller.presentationGeneration(), QStringLiteral("enabled")));
}

void ContextMenuTest::controllerDispatchesDynamicTrayAction()
{
    ContextMenuController controller;
    bool dispatched = false;
    RustDBusMenuModel menu;
    Astrea::StatusNotifier::DBusMenuNode node;
    node.id = 7;
    node.label = QStringLiteral("Open");
    setStatusNotifierMenuNodes(&menu, {node});
    QSignalSpy menuActivations(&menu, &RustDBusMenuModel::activateRequested);
    const ContextMenuTarget target{ContextMenuTarget::Kind::TrayItem,
                                   QStringLiteral("tray-item"), QStringLiteral("output-1")};

    QVERIFY(controller.present(target, {}, [&](const QString &token) {
        if (token != QStringLiteral("tray.node.7"))
            return false;
        menu.activate(7);
        dispatched = true;
        return true;
    }, [] { return true; }, [&](const QString &token) {
        if (token != QStringLiteral("tray.node.7"))
            return false;
        const auto current = statusNotifierMenuNodeById(&menu, 7);
        return current.value(QStringLiteral("id")).toInt() == 7
            && current.value(QStringLiteral("visible")).toBool()
            && current.value(QStringLiteral("enabled")).toBool()
            && current.value(QStringLiteral("type")).toString() != QStringLiteral("separator")
            && current.value(QStringLiteral("children")).toArray().isEmpty();
    }));

    QVERIFY(controller.activate(controller.presentationGeneration(),
                                QStringLiteral("tray.node.7")));
    QVERIFY(dispatched);
    QCOMPARE(menuActivations.size(), 1);
}

void ContextMenuTest::trayAdapterRejectsLazySubmenuActions()
{
    Astrea::StatusNotifier::StatusNotifierService service;
    Astrea::StatusNotifier::ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Tray"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.42")};
    snapshot.id = QStringLiteral("tray");
    snapshot.menuPath = QStringLiteral("/Menu");
    snapshot.generation = 1;
    service.upsertTestItem(snapshot);

    const QString key = snapshot.address.key();
    auto *menu = qobject_cast<RustDBusMenuModel *>(
        service.menuModelForItem(key));
    QVERIFY(menu);
    Astrea::StatusNotifier::DBusMenuNode lazySubmenu;
    lazySubmenu.id = 7;
    lazySubmenu.label = QStringLiteral("Lazy submenu");
    lazySubmenu.childrenDisplay = QStringLiteral("submenu");
    setStatusNotifierMenuNodes(menu, {lazySubmenu});

    Astrea::Shell::ContextMenuController controller;
    Astrea::Shell::TrayContextMenuAdapter adapter(&service);
    Astrea::Shell::ContextMenuAnchor anchor;
    anchor.kind = Astrea::Shell::ContextMenuAnchor::Kind::Rectangle;
    anchor.rectangle = QRect(100, 20, 28, 28);
    anchor.preferredTop = 54;
    QVERIFY(adapter.present(&controller, key, anchor, QStringLiteral("output-1")));
    const quint64 generation = controller.presentationGeneration();
    QCOMPARE(controller.menuPosition(400, 300, 120, 80), QPoint(54, 54));
    QSignalSpy activationSpy(menu, &RustDBusMenuModel::activateRequested);

    QVERIFY(!controller.activate(generation, QStringLiteral("tray.node.7")));
    QCOMPARE(activationSpy.count(), 0);
    QCOMPARE(controller.lifecycle(), Astrea::Shell::ContextMenuController::Lifecycle::Open);

    Astrea::StatusNotifier::DBusMenuNode child;
    child.id = 8;
    child.label = QStringLiteral("Child action");
    lazySubmenu.children = {child};
    setStatusNotifierMenuNodes(menu, {lazySubmenu});
    QVERIFY(!controller.activate(generation, QStringLiteral("tray.node.7")));
    QCOMPARE(activationSpy.count(), 0);

    Astrea::StatusNotifier::DBusMenuNode disabledLeaf;
    disabledLeaf.id = 9;
    disabledLeaf.label = QStringLiteral("Disabled action");
    disabledLeaf.enabled = false;
    setStatusNotifierMenuNodes(menu, {disabledLeaf});
    QVERIFY(!controller.activate(generation, QStringLiteral("tray.node.9")));
    QCOMPARE(activationSpy.count(), 0);

    Astrea::StatusNotifier::DBusMenuNode leaf;
    leaf.id = 10;
    leaf.label = QStringLiteral("Leaf action");
    setStatusNotifierMenuNodes(menu, {leaf});
    QVERIFY(!controller.activate(generation, QStringLiteral("tray.node.7")));
    QCOMPARE(activationSpy.count(), 0);

    QVERIFY(adapter.present(&controller, key, anchor, QStringLiteral("output-1")));
    const quint64 currentGeneration = controller.presentationGeneration();
    QVERIFY(currentGeneration > generation);
    QVERIFY(!controller.activate(generation, QStringLiteral("tray.node.10")));
    QVERIFY(controller.activate(currentGeneration, QStringLiteral("tray.node.10")));
    QCOMPARE(activationSpy.count(), 1);
    QCOMPARE(activationSpy.at(0).at(0).toInt(), 10);
    anchor.preferAbove = true;
    anchor.rectangle = QRect(100, 252, 28, 28);
    QVERIFY(adapter.present(&controller, key, anchor, QStringLiteral("output-1")));
    const QPoint bottomMenu = controller.menuPosition(400, 300, 120, 80);
    QCOMPARE(bottomMenu.y(), 172);
    QVERIFY(bottomMenu.x() >= 0 && bottomMenu.x() + 120 <= 400);
}

void ContextMenuTest::controllerClosesWhenTargetValidatorRejects()
{
    ContextMenuController controller;
    bool targetLive = true;
    const ContextMenuTarget target{ContextMenuTarget::Kind::DockApplication,
                                   QStringLiteral("app.desktop"), QStringLiteral("output-1")};
    const QVector<ContextMenuModel::NodeSpec> nodes{
        {.token = QStringLiteral("action"), .label = QStringLiteral("Action")}};

    QVERIFY(controller.present(target, nodes, [](const QString &) { return true; },
                               [&targetLive] { return targetLive; }));
    targetLive = false;
    QVERIFY(!controller.activate(controller.presentationGeneration(), QStringLiteral("action")));
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closing);
}

void ContextMenuTest::controllerSettlesWhenOutputIsRemoved()
{
    ContextMenuController controller;
    QVERIFY(controller.present(
        ContextMenuTarget{ContextMenuTarget::Kind::Desktop, QStringLiteral("desktop"),
                          QStringLiteral("output-A")},
        {ContextMenuModel::NodeSpec{.token = QStringLiteral("settings"),
                                    .label = QStringLiteral("Settings")}},
        [](const QString &) { return true; }));

    controller.invalidateOutput(QStringLiteral("output-A"));
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closed);
    QVERIFY(controller.targetIdentity().isEmpty());
    QVERIFY(controller.model()->rowCount() == 0);
}

void ContextMenuTest::overlayMappingIsOutputScoped()
{
    struct FakeBundle {
        QString outputKey;
        bool mapped = true;
        bool overlayMapped = false;

        void sync(const ContextMenuController &controller)
        {
            overlayMapped = Astrea::Shell::ContextMenuSurfaceMapping::overlayShouldMap(
                outputKey, mapped, controller.hasActivePresentation(), controller.outputKey());
        }
    } outputA{QStringLiteral("output-A")}, outputB{QStringLiteral("output-B")};

    ContextMenuController controller;
    const auto nodes = QVector<ContextMenuModel::NodeSpec>{
        {.token = QStringLiteral("action"), .label = QStringLiteral("Action")}};
    QVERIFY(controller.present(
        ContextMenuTarget{ContextMenuTarget::Kind::Desktop, QStringLiteral("desktop"),
                          QStringLiteral("output-A")}, nodes,
        [](const QString &) { return true; }));
    outputA.sync(controller);
    outputB.sync(controller);
    QVERIFY(outputA.overlayMapped);
    QVERIFY(!outputB.overlayMapped);

    QVERIFY(controller.present(
        ContextMenuTarget{ContextMenuTarget::Kind::Desktop, QStringLiteral("desktop"),
                          QStringLiteral("output-B")}, nodes,
        [](const QString &) { return true; }));
    outputA.sync(controller);
    outputB.sync(controller);
    QVERIFY(!outputA.overlayMapped);
    QVERIFY(outputB.overlayMapped);

    controller.close();
    controller.completeClose();
    outputA.sync(controller);
    outputB.sync(controller);
    QVERIFY(!outputA.overlayMapped);
    QVERIFY(!outputB.overlayMapped);

    QVERIFY(controller.present(
        ContextMenuTarget{ContextMenuTarget::Kind::Desktop, QStringLiteral("desktop"),
                          QStringLiteral("output-A")}, nodes,
        [](const QString &) { return true; }));
    controller.invalidateOutput(QStringLiteral("output-B"));
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Open);
    controller.invalidateOutput(QStringLiteral("output-A"));
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closed);
}

void ContextMenuTest::controllerShutdownCleansUpActivePresentation()
{
    ContextMenuController controller;
    QVERIFY(controller.present(
        ContextMenuTarget{ContextMenuTarget::Kind::Desktop, QStringLiteral("desktop"),
                          QStringLiteral("output-1")},
        {ContextMenuModel::NodeSpec{.token = QStringLiteral("settings"),
                                    .label = QStringLiteral("Settings")}},
        [](const QString &) { return true; }));
    controller.shutdown();
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closed);
    QVERIFY(!controller.hasActivePresentation());
    QVERIFY(controller.targetIdentity().isEmpty());
    controller.close();
    controller.completeClose();
    QCOMPARE(controller.lifecycle(), ContextMenuController::Lifecycle::Closed);
}

void ContextMenuTest::dockRuntimeOnlyMenuIsCapabilityBased()
{
    FakeDockRuntimeBackend backend;
    DockController dock;
    Astrea::Dock::DockRuntimeSnapshot snapshot;
    snapshot.authoritative = true;
    snapshot.generation = 1;
    snapshot.revision = 1;
    Astrea::Dock::DockRuntimeWindow window;
    window.id = QStringLiteral("9");
    window.appId = QStringLiteral("steam_app_1091500");
    window.title = QStringLiteral("Cyberpunk 2077");
    window.focusSerial = 1;
    snapshot.windows.append(window);
    snapshot.total = snapshot.windows.size();
    backend.m_snapshot = snapshot;
    dock.attachRuntimeBackend(&backend);

    DesktopEntryCatalog catalog;
    ApplicationLauncher launcher(QStringLiteral("/nonexistent/astrea-launch"));
    Astrea::Shell::DockContextMenuProvider provider(&dock, &catalog, &launcher);
    ContextMenuController menu;
    const QString taskKey = QStringLiteral("app:steam_app_1091500");
    QVERIFY(provider.present(&menu, taskKey, QRect(10, 20, 48, 48),
                            QStringLiteral("output-1")));

    QStringList tokens;
    int openWindowsRow = -1;
    for (int row = 0; row < menu.model()->rowCount(); ++row) {
        const QModelIndex index = menu.model()->index(row, 0);
        tokens.append(index.data(ContextMenuModel::TokenRole).toString());
        if (index.data(ContextMenuModel::LabelRole).toString() == QStringLiteral("Open Windows"))
            openWindowsRow = row;
    }
    QVERIFY(openWindowsRow >= 0);
    const QModelIndex openWindows = menu.model()->index(openWindowsRow, 0);
    QCOMPARE(menu.model()->rowCount(openWindows), 1);
    QCOMPARE(menu.model()->index(0, 0, openWindows)
                 .data(ContextMenuModel::TokenRole).toString(),
             QStringLiteral("dock.window.9"));
    QVERIFY(tokens.contains(QStringLiteral("dock.close")));
    QVERIFY(!tokens.contains(QStringLiteral("dock.new-window")));
    QVERIFY(!tokens.contains(QStringLiteral("dock.pin")));
    QVERIFY(!tokens.contains(QStringLiteral("dock.unpin")));
    QCOMPARE(menu.targetIdentity(), taskKey);
}

void ContextMenuTest::dockMinimizedWindowMenuActsOnExactWindow()
{
    FakeDockRuntimeBackend backend;
    backend.m_actionReady = true;
    Astrea::Dock::DockRuntimeSnapshot snapshot;
    snapshot.authoritative = true;
    snapshot.generation = 2;
    snapshot.revision = 2;
    Astrea::Dock::DockRuntimeWindow minimized;
    minimized.id = QStringLiteral("9");
    minimized.appId = QStringLiteral("steam_app_1091500");
    minimized.title = QStringLiteral("Cyberpunk 2077");
    minimized.focusSerial = 1;
    minimized.minimized = true;
    Astrea::Dock::DockRuntimeWindow sibling = minimized;
    sibling.id = QStringLiteral("10");
    sibling.minimized = false;
    snapshot.windows = {minimized, sibling};
    snapshot.total = snapshot.windows.size();
    backend.m_snapshot = snapshot;

    DockController dock;
    dock.attachRuntimeBackend(&backend);
    DesktopEntryCatalog catalog;
    ApplicationLauncher launcher(QStringLiteral("/nonexistent/astrea-launch"));
    Astrea::Shell::DockContextMenuProvider provider(&dock, &catalog, &launcher);
    provider.setTranslator([](const QString &key, const QString &fallback) {
        return key == QStringLiteral("shell.dock.minimized_menu.restore")
            ? QStringLiteral("Restaurar") : fallback;
    });
    ContextMenuController menu;
    menu.setDockProvider(&provider);
    const QString taskKey = QStringLiteral("app:steam_app_1091500");

    QVERIFY(menu.presentDockWindow(taskKey, QStringLiteral("9"), 10, 20, 48, 48,
                                   QStringLiteral("output-1")));
    QCOMPARE(menu.targetKind(), static_cast<int>(ContextMenuTarget::Kind::DockWindow));
    QCOMPARE(menu.targetIdentity(), QStringLiteral("9"));
    QCOMPARE(menu.outputKey(), QStringLiteral("output-1"));
    QCOMPARE(menu.model()->rowCount(), 2);
    const QModelIndex restore = menu.model()->index(0, 0);
    QCOMPARE(restore.data(ContextMenuModel::TokenRole).toString(),
             QStringLiteral("dock.minimized.restore"));
    QCOMPARE(restore.data(ContextMenuModel::LabelRole).toString(), QStringLiteral("Restaurar"));
    const QModelIndex close = menu.model()->index(1, 0);
    QCOMPARE(close.data(ContextMenuModel::TokenRole).toString(),
             QStringLiteral("dock.minimized.close"));
    QCOMPARE(close.data(ContextMenuModel::LabelRole).toString(),
             QStringLiteral("Close Window"));
    QVERIFY(close.data(ContextMenuModel::DestructiveRole).toBool());
    menu.close();
    menu.completeClose();

    // Restore activates exactly the tile's window through the Dock.
    QVERIFY(menu.presentDockWindow(taskKey, QStringLiteral("9"), 10, 20, 48, 48,
                                   QStringLiteral("output-1")));
    QVERIFY(menu.activate(menu.presentationGeneration(), QStringLiteral("dock.minimized.restore")));
    QCOMPARE(backend.actionRequests.size(), 1);
    QCOMPARE(backend.actionRequests.constFirst().windowId, QStringLiteral("9"));
    QCOMPARE(backend.actionRequests.constFirst().action,
             Astrea::Dock::DockRuntimeAction::Activate);
    menu.completeClose();

    QVERIFY(menu.presentDockWindow(taskKey, QStringLiteral("9"), 10, 20, 48, 48,
                                   QStringLiteral("output-1")));
    QVERIFY(menu.activate(menu.presentationGeneration(), QStringLiteral("dock.minimized.close")));
    QCOMPARE(backend.actionRequests.size(), 2);
    QCOMPARE(backend.actionRequests.constLast().windowId, QStringLiteral("9"));
    QCOMPARE(backend.actionRequests.constLast().action,
             Astrea::Dock::DockRuntimeAction::Close);
    menu.completeClose();

    // Only minimized tiles get a window menu, and only for their own app.
    QVERIFY(!menu.presentDockWindow(taskKey, QStringLiteral("10"), 10, 20, 48, 48,
                                    QStringLiteral("output-1")));
    QVERIFY(!menu.presentDockWindow(QStringLiteral("app:other"), QStringLiteral("9"), 10, 20,
                                    48, 48, QStringLiteral("output-1")));
    QVERIFY(!menu.hasActivePresentation());
}

void ContextMenuTest::dockTrashMenuOpensAndEmptiesOnlyAfterConfirmation()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString files = directory.filePath(QStringLiteral("files"));
    QVERIFY(QDir().mkpath(files));

    DockController dock;
    QList<QStringList> commands;
    dock.trash()->setCommandRunner([&commands](const QString &program, const QStringList &arguments) {
        commands.append(QStringList{program} + arguments);
        return true;
    });
    dock.trash()->setFilesDirectory(files);
    DesktopEntryCatalog catalog;
    ApplicationLauncher launcher(QStringLiteral("/nonexistent/astrea-launch"));
    Astrea::Shell::DockContextMenuProvider provider(&dock, &catalog, &launcher);
    provider.setTranslator([](const QString &key, const QString &fallback) {
        return key == QStringLiteral("shell.dock.trash_menu.open")
            ? QStringLiteral("Abrir") : fallback;
    });
    ContextMenuController menu;
    menu.setDockProvider(&provider);

    // Empty trash: Open works, Empty Trash is there but disabled.
    QVERIFY(menu.presentDockTrash(10, 20, 48, 48, QStringLiteral("output-1")));
    QCOMPARE(menu.targetKind(), static_cast<int>(ContextMenuTarget::Kind::DockTrash));
    QCOMPARE(menu.outputKey(), QStringLiteral("output-1"));
    QCOMPARE(menu.model()->rowCount(), 3);
    const QModelIndex open = menu.model()->index(0, 0);
    QCOMPARE(open.data(ContextMenuModel::TokenRole).toString(), QStringLiteral("dock.trash.open"));
    QCOMPARE(open.data(ContextMenuModel::LabelRole).toString(), QStringLiteral("Abrir"));
    const QModelIndex disabledEmpty = menu.model()->index(2, 0);
    QCOMPARE(disabledEmpty.data(ContextMenuModel::LabelRole).toString(),
             QStringLiteral("Empty Trash"));
    QVERIFY(!disabledEmpty.data(ContextMenuModel::EnabledRole).toBool());
    QVERIFY(menu.activate(menu.presentationGeneration(), QStringLiteral("dock.trash.open")));
    QCOMPARE(commands.size(), 1);
    QCOMPARE(commands.constFirst(), QStringList({QStringLiteral("gio"), QStringLiteral("open"),
                                                 QStringLiteral("trash:///")}));
    menu.completeClose();

    // A trash with items offers emptying only through a confirmation submenu,
    // and the top-level entry itself never empties anything.
    QFile item(files + QStringLiteral("/note.txt"));
    QVERIFY(item.open(QIODevice::WriteOnly));
    item.close();
    dock.trash()->refresh();
    QVERIFY(!dock.trashEmpty());
    QVERIFY(menu.presentDockTrash(10, 20, 48, 48, QStringLiteral("output-1")));
    const QModelIndex emptyEntry = menu.model()->index(2, 0);
    QVERIFY(emptyEntry.data(ContextMenuModel::HasChildrenRole).toBool());
    QCOMPARE(menu.model()->rowCount(emptyEntry), 2);
    const QModelIndex note = menu.model()->index(0, 0, emptyEntry);
    QVERIFY(!note.data(ContextMenuModel::EnabledRole).toBool());
    const QModelIndex confirm = menu.model()->index(1, 0, emptyEntry);
    QCOMPARE(confirm.data(ContextMenuModel::TokenRole).toString(),
             QStringLiteral("dock.trash.empty"));
    QVERIFY(confirm.data(ContextMenuModel::DestructiveRole).toBool());
    QCOMPARE(commands.size(), 1);
    QVERIFY(menu.activate(menu.presentationGeneration(), QStringLiteral("dock.trash.empty")));
    QCOMPARE(commands.size(), 2);
    QCOMPARE(commands.constLast(), QStringList({QStringLiteral("gio"), QStringLiteral("trash"),
                                                QStringLiteral("--empty")}));
    menu.completeClose();

    // With the tile hidden there is no menu.
    DockConfig hidden = DockConfig::defaults();
    hidden.showTrash = false;
    dock.applyConfig(hidden);
    QVERIFY(!menu.presentDockTrash(10, 20, 48, 48, QStringLiteral("output-1")));
}

void ContextMenuTest::modelNormalizesSeparatorsAndExposesRoles()
{
    ContextMenuModel model;
    QVector<ContextMenuModel::NodeSpec> nodes{
        {.kind = ContextMenuModel::NodeKind::Separator},
        {.token = QStringLiteral("one"), .label = QStringLiteral("One"),
         .icon = QStringLiteral("one-symbolic"), .shortcut = QStringLiteral("Ctrl+O"),
         .destructive = true},
        {.kind = ContextMenuModel::NodeKind::Separator},
        {.kind = ContextMenuModel::NodeKind::Separator},
        {.kind = ContextMenuModel::NodeKind::Submenu, .label = QStringLiteral("More"),
         .children = {{.token = QStringLiteral("two"), .label = QStringLiteral("Two"),
                       .checkState = Qt::Checked,
                       .checkType = ContextMenuModel::CheckType::Radio}}},
        {.kind = ContextMenuModel::NodeKind::Separator},
    };

    QVERIFY(model.setRootNodes(nodes));
    QCOMPARE(model.rowCount(), 3);
    const QModelIndex action = model.index(0, 0);
    QCOMPARE(action.data(ContextMenuModel::TokenRole).toString(), QStringLiteral("one"));
    QCOMPARE(action.data(ContextMenuModel::LabelRole).toString(), QStringLiteral("One"));
    QCOMPARE(action.data(ContextMenuModel::IconRole).toString(), QStringLiteral("one-symbolic"));
    QCOMPARE(action.data(ContextMenuModel::ShortcutRole).toString(), QStringLiteral("Ctrl+O"));
    QVERIFY(action.data(ContextMenuModel::DestructiveRole).toBool());

    const QModelIndex submenu = model.index(2, 0);
    QVERIFY(submenu.data(ContextMenuModel::HasChildrenRole).toBool());
    QCOMPARE(model.rowCount(submenu), 1);
    const QModelIndex child = model.index(0, 0, submenu);
    QCOMPARE(child.data(ContextMenuModel::CheckTypeRole).toInt(),
             int(ContextMenuModel::CheckType::Radio));
    QCOMPARE(child.data(ContextMenuModel::CheckStateRole).toInt(), int(Qt::Checked));
    QCOMPARE(model.firstNavigable(), 0);
    QCOMPARE(model.nextNavigable(0, 1), 2);
    QCOMPARE(model.nextNavigable(-1, -1), 2);

    ContextMenuModel hiddenSeparatorModel;
    QVERIFY(hiddenSeparatorModel.setRootNodes({
        {.kind = ContextMenuModel::NodeKind::Separator},
        {.token = QStringLiteral("hidden"), .label = QStringLiteral("Hidden"),
         .visible = false},
        {.kind = ContextMenuModel::NodeKind::Separator},
        {.token = QStringLiteral("visible"), .label = QStringLiteral("Visible")},
        {.kind = ContextMenuModel::NodeKind::Separator},
    }));
    QCOMPARE(hiddenSeparatorModel.rowCount(), 2);
    QCOMPARE(hiddenSeparatorModel.index(0, 0).data(ContextMenuModel::KindRole).toInt(),
             int(ContextMenuModel::NodeKind::Action));
    QCOMPARE(hiddenSeparatorModel.index(1, 0).data(ContextMenuModel::KindRole).toInt(),
             int(ContextMenuModel::NodeKind::Action));
}

void ContextMenuTest::modelMeasuresResolvedFontMetrics()
{
    ContextMenuModel model;
    QVERIFY(model.setRootNodes({ContextMenuModel::NodeSpec{.token=QStringLiteral("one"),.label=QStringLiteral("A complete themed menu label")}}));
    QFont body("monospace");
    body.setPixelSize(14);
    body.setWeight(QFont::Normal);
    QFont shortcut=body;
    int normal=0, tracked=0;
    const auto measure=[&](int &result) {
        return QMetaObject::invokeMethod(&model,"presentationNaturalWidthForFonts",
            Q_RETURN_ARG(int,result),Q_ARG(QFont,body),Q_ARG(QFont,shortcut),
            Q_ARG(int,8),Q_ARG(int,18),Q_ARG(int,8),Q_ARG(int,5),Q_ARG(int,1));
    };
    QVERIFY(measure(normal));
    body.setLetterSpacing(QFont::AbsoluteSpacing,3.0);
    QVERIFY(measure(tracked));
    QVERIFY(tracked > normal + 50);
    body.setPixelSize(28);
    int enlarged=0;
    QVERIFY(measure(enlarged));
    QVERIFY(enlarged > tracked);
}

void ContextMenuTest::modelPresentationMetricsAreExactAndContentAware()
{
    const auto action = [](const QString &token, const QString &label) {
        return ContextMenuModel::NodeSpec{.token = token, .label = label};
    };

    ContextMenuModel one;
    QVERIFY(one.setRootNodes({action(QStringLiteral("one"), QStringLiteral("One"))}));
    QCOMPARE(one.presentationContentHeight(36, 10), 36);

    ContextMenuModel three;
    QVERIFY(three.setRootNodes({
        action(QStringLiteral("one"), QStringLiteral("One")),
        action(QStringLiteral("two"), QStringLiteral("Two")),
        action(QStringLiteral("three"), QStringLiteral("Three")),
    }));
    QCOMPARE(three.presentationContentHeight(36, 10), 108);

    ContextMenuModel mixed;
    QVERIFY(mixed.setRootNodes({
        action(QStringLiteral("one"), QStringLiteral("One")),
        action(QStringLiteral("two"), QStringLiteral("Two")),
        ContextMenuModel::NodeSpec{.kind = ContextMenuModel::NodeKind::Separator},
        action(QStringLiteral("three"), QStringLiteral("Three")),
    }));
    QCOMPARE(mixed.presentationContentHeight(36, 10), 118);

    ContextMenuModel hidden;
    QVERIFY(hidden.setRootNodes({
        action(QStringLiteral("visible"), QStringLiteral("Visible")),
        {.token = QStringLiteral("hidden"), .label = QStringLiteral("Hidden"), .visible = false},
    }));
    QCOMPARE(hidden.presentationContentHeight(36, 10), 36);

    ContextMenuModel submenu;
    QVERIFY(submenu.setRootNodes({ContextMenuModel::NodeSpec{
        .kind = ContextMenuModel::NodeKind::Submenu,
        .label = QStringLiteral("More"),
        .children = {action(QStringLiteral("child"), QStringLiteral("Child"))},
    }}));
    QCOMPARE(submenu.presentationContentHeight(36, 10), 36);

    const auto naturalWidth = [](ContextMenuModel &model) {
        return model.presentationNaturalWidth(QStringLiteral("Inter Variable"), 12, 12,
                                              8, 18, 8, 5, 1);
    };
    QFont bodyFont;
    bodyFont.setFamily(QStringLiteral("Inter Variable"));
    bodyFont.setPixelSize(12);
    bodyFont.setWeight(QFont::Medium);
    QFont shortcutFont;
    shortcutFont.setFamily(QStringLiteral("Inter Variable"));
    shortcutFont.setPixelSize(12);
    const QFontMetrics bodyMetrics(bodyFont);
    const QFontMetrics shortcutMetrics(shortcutFont);
    const auto expectedWidth = [&](const QString &label, const QString &shortcut,
                                   bool hasChildren) {
        const int slotCount = 2 + (!shortcut.isEmpty() ? 1 : 0) + (hasChildren ? 1 : 0);
        return 8 * 2 + 18 + bodyMetrics.horizontalAdvance(label)
            + shortcutMetrics.horizontalAdvance(shortcut)
            + (hasChildren ? bodyMetrics.horizontalAdvance(QStringLiteral("›")) : 0)
            + (slotCount - 1) * 8 + 5 * 2 + 1 * 2;
    };
    ContextMenuModel shortLabel;
    QVERIFY(shortLabel.setRootNodes({action(QStringLiteral("short"), QStringLiteral("Short"))}));
    const int shortWidth = naturalWidth(shortLabel);
    QCOMPARE(shortWidth, expectedWidth(QStringLiteral("Short"), {}, false));

    ContextMenuModel shortcut;
    auto shortcutNode = action(QStringLiteral("shortcut"), QStringLiteral("Short"));
    shortcutNode.shortcut = QStringLiteral("Ctrl+Shift+P");
    QVERIFY(shortcut.setRootNodes({shortcutNode}));
    QVERIFY(naturalWidth(shortcut) > shortWidth);
    QCOMPARE(naturalWidth(shortcut),
             expectedWidth(QStringLiteral("Short"), QStringLiteral("Ctrl+Shift+P"), false));

    ContextMenuModel submenuWidth;
    QVERIFY(submenuWidth.setRootNodes({ContextMenuModel::NodeSpec{
        .kind = ContextMenuModel::NodeKind::Submenu,
        .label = QStringLiteral("Short"),
        .children = {action(QStringLiteral("child"), QStringLiteral("Child"))},
    }}));
    QVERIFY(naturalWidth(submenuWidth) > shortWidth);
    QCOMPARE(naturalWidth(submenuWidth), expectedWidth(QStringLiteral("Short"), {}, true));

    ContextMenuModel longLabel;
    QVERIFY(longLabel.setRootNodes({action(
        QStringLiteral("long"),
        QStringLiteral("A deliberately long context menu label that needs to be bounded"))}));
    QVERIFY(naturalWidth(longLabel) > naturalWidth(shortLabel));

    ContextMenuModel hiddenWidth;
    QVERIFY(hiddenWidth.setRootNodes({
        action(QStringLiteral("short"), QStringLiteral("Short")),
        {.token = QStringLiteral("hidden"),
         .label = QStringLiteral("A hidden label that must not affect width"),
         .visible = false},
        {.kind = ContextMenuModel::NodeKind::Separator},
    }));
    QCOMPARE(naturalWidth(hiddenWidth), shortWidth);
}

void ContextMenuTest::modelRejectsDepthAndNodeBounds()
{
    ContextMenuModel model;
    QVector<ContextMenuModel::NodeSpec> tooMany;
    for (int i = 0; i < 257; ++i) {
        tooMany.push_back({.token = QStringLiteral("action-%1").arg(i),
                           .label = QStringLiteral("Action %1").arg(i)});
    }
    QVERIFY(!model.setRootNodes(tooMany));
    QVERIFY(model.lastError().contains(QStringLiteral("nodes"), Qt::CaseInsensitive));

    ContextMenuModel::NodeSpec deep{.token = QStringLiteral("deep"),
                                    .label = QStringLiteral("Deep")};
    for (int i = 0; i < 9; ++i) {
        deep = {.kind = ContextMenuModel::NodeKind::Submenu,
                .label = QStringLiteral("Submenu %1").arg(i), .children = {deep}};
    }
    QVERIFY(!model.setRootNodes({deep}));
    QVERIFY(model.lastError().contains(QStringLiteral("depth"), Qt::CaseInsensitive));
}

void ContextMenuTest::placementFlipsAndClampsInOutputLocalCoordinates()
{
    ContextMenuPlacement::Request request;
    request.output = QRect(0, 0, 100, 80);
    request.menuSize = QSize(40, 30);
    request.anchor = QPoint(95, 75);
    request.kind = ContextMenuPlacement::Kind::Point;

    const auto desktop = ContextMenuPlacement::place(request);
    QCOMPARE(desktop.position, QPoint(55, 45));
    QVERIFY(desktop.flippedX);
    QVERIFY(desktop.flippedY);

    request.anchor = QPoint(5, 5);
    const auto topLeft = ContextMenuPlacement::place(request);
    QCOMPARE(topLeft.position, QPoint(5, 5));
    QVERIFY(!topLeft.flippedX);
    QVERIFY(!topLeft.flippedY);

    request.anchor = QPoint(95, 5);
    const auto topRight = ContextMenuPlacement::place(request);
    QCOMPARE(topRight.position, QPoint(55, 5));
    QVERIFY(topRight.flippedX);
    QVERIFY(!topRight.flippedY);

    request.anchor = QPoint(5, 75);
    const auto bottomLeft = ContextMenuPlacement::place(request);
    QCOMPARE(bottomLeft.position, QPoint(5, 45));
    QVERIFY(!bottomLeft.flippedX);
    QVERIFY(bottomLeft.flippedY);

    request.kind = ContextMenuPlacement::Kind::Dock;
    request.sourceRect = QRect(35, 65, 30, 15);
    request.anchor = {};
    const auto dock = ContextMenuPlacement::place(request);
    QCOMPARE(dock.position, QPoint(29, 35));
    QVERIFY(!dock.flippedY);

    request.kind = ContextMenuPlacement::Kind::Submenu;
    request.parentRect = QRect(70, 20, 25, 25);
    request.menuSize = QSize(50, 30);
    request.sourceRect = {};
    const auto submenu = ContextMenuPlacement::place(request);
    QCOMPARE(submenu.position, QPoint(20, 20));
    QVERIFY(submenu.flippedX);

    request.direction = Qt::RightToLeft;
    request.parentRect = QRect(5, 20, 10, 25);
    const auto rtlFallback = ContextMenuPlacement::place(request);
    QCOMPARE(rtlFallback.position, QPoint(15, 20));
    QVERIFY(rtlFallback.flippedX);

    request.direction = Qt::LeftToRight;
    request.parentRect = QRect(20, 70, 10, 5);
    const auto verticallyClamped = ContextMenuPlacement::place(request);
    QCOMPARE(verticallyClamped.position, QPoint(30, 50));

    request.output = QRect(0, 0, 20, 20);
    request.menuSize = QSize(40, 30);
    request.parentRect = {};
    request.anchor = QPoint(10, 10);
    request.kind = ContextMenuPlacement::Kind::Point;
    const auto oversized = ContextMenuPlacement::place(request);
    QCOMPARE(oversized.position, QPoint(0, 0));

    request.output = QRect(0, 0, 400, 300);
    request.menuSize = QSize(120, 80);
    request.kind = ContextMenuPlacement::Kind::CenteredRectangle;
    request.sourceRect = QRect(0, 8, 28, 28);
    request.preferredTop = 54;
    QCOMPARE(ContextMenuPlacement::place(request).position, QPoint(0, 54));

    request.sourceRect = QRect(186, 8, 28, 28);
    QCOMPARE(ContextMenuPlacement::place(request).position, QPoint(140, 54));

    request.sourceRect = QRect(372, 8, 28, 28);
    QCOMPARE(ContextMenuPlacement::place(request).position, QPoint(280, 54));

    request.output = QRect(0, 0, 96, 160);
    request.menuSize = QSize(140, 70);
    request.sourceRect = QRect(74, 8, 22, 22);
    request.preferredTop = 48;
    QCOMPARE(ContextMenuPlacement::place(request).position, QPoint(0, 48));

    request.output = QRect(0, 0, 1920, 1080);
    request.menuSize = QSize(160, 90);
    request.sourceRect = QRect(1750, 8, 28, 28);
    request.preferredTop = 54;
    QCOMPARE(ContextMenuPlacement::place(request).position, QPoint(1750 - 66, 54));

    request.output = QRect(0, 0, 100, 80);
    request.menuSize = QSize(40, 30);
    request.anchor = QPoint(8, 8);
    request.sourceRect = {};
    request.kind = ContextMenuPlacement::Kind::Point;
    request.edgeMargin = 8;
    const auto edgeTopLeft = ContextMenuPlacement::place(request);
    QCOMPARE(edgeTopLeft.position, QPoint(8, 8));
    QVERIFY(!edgeTopLeft.flippedX);
    QVERIFY(!edgeTopLeft.flippedY);

    request.anchor = QPoint(95, 75);
    const auto edgeBottomRight = ContextMenuPlacement::place(request);
    QCOMPARE(edgeBottomRight.position, QPoint(52, 42));
    QVERIFY(edgeBottomRight.flippedX);
    QVERIFY(edgeBottomRight.flippedY);

    request.output = QRect(0, 0, 400, 300);
    request.menuSize = QSize(120, 80);
    request.sourceRect = QRect(180, 270, 40, 20);
    request.anchor = {};
    request.kind = ContextMenuPlacement::Kind::Dock;
    const auto dockWithEdgeMargin = ContextMenuPlacement::place(request);
    QCOMPARE(dockWithEdgeMargin.position, QPoint(139, 190));
    QVERIFY(dockWithEdgeMargin.position.x() >= request.output.left() + request.edgeMargin);
    QVERIFY(dockWithEdgeMargin.position.y() >= request.output.top() + request.edgeMargin);
    QVERIFY(dockWithEdgeMargin.position.x() + request.menuSize.width()
            <= request.output.right() + 1 - request.edgeMargin);
    QVERIFY(dockWithEdgeMargin.position.y() + request.menuSize.height()
            <= request.output.bottom() + 1 - request.edgeMargin);
}

void ContextMenuTest::surfacePoliciesKeepInputAndLayerContracts()
{
    const auto desktop = Astrea::Shell::ContextMenuSurfacePolicy::desktopInteraction();
    QCOMPARE(desktop.layer, AstreaLayerShellConfig::Layer::Bottom);
    QCOMPARE(desktop.keyboardInteractivity, AstreaLayerShellConfig::KeyboardInteractivity::None);
    QCOMPARE(desktop.exclusiveZone, -1);
    QVERIFY(desktop.anchorTop && desktop.anchorBottom && desktop.anchorLeft && desktop.anchorRight);

    const auto overlay = Astrea::Shell::ContextMenuSurfacePolicy::overlay();
    QCOMPARE(overlay.layer, AstreaLayerShellConfig::Layer::Overlay);
    QCOMPARE(overlay.keyboardInteractivity,
             AstreaLayerShellConfig::KeyboardInteractivity::Exclusive);
    QCOMPARE(overlay.exclusiveZone, -1);
}

QTEST_MAIN(ContextMenuTest)
#include "ContextMenuTest.moc"
