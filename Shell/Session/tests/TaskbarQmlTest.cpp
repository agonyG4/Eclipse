#include "Dock/core/DockController.hpp"
#include "Dock/services/DockConfigPersistence.hpp"
#include "startmenu/StartMenuController.hpp"
#include "Topbar/core/BarPopupController.hpp"
#include "Topbar/core/BarController.hpp"
#include "Topbar/core/BarStatusOrderStore.hpp"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QTest>

Q_IMPORT_QML_PLUGIN(Astrea_EffectsPlugin)

static QQuickItem *visualItem(QQuickItem *parent, const QString &name)
{
    if (parent->objectName() == name)
        return parent;
    for (auto *child : parent->childItems()) {
        if (auto *found = visualItem(child, name))
            return found;
    }
    return nullptr;
}

class TaskbarQmlTest final : public QObject {
    Q_OBJECT
private slots:
    void sdkLauncherItemsActivateAndRequestContext();
    void sdkReorderDragTracksPointerAndCancelsManualDrag();
    void startMenuStylesInstantiate();
    void astreaButtonAndOptionalWorkspaces();
    void draggingAppsPersistsPinOrderWithoutLaunching();
    void windowsStartMenuFollowsDockAndPersistsFooterOrder();
};

void TaskbarQmlTest::sdkReorderDragTracksPointerAndCancelsManualDrag()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import Astrea.Shared

        Window {
            width: 200
            height: 100
            Item {
                width: 80
                height: 80
                ShellReorderDrag {
                    objectName: "pointerDrag"
                }
            }
            ShellReorderDrag { objectName: "heldDrag"; pointerEnabled: false }
        }
    )qml", QUrl());
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QQuickWindow> window(qobject_cast<QQuickWindow *>(component.create()));
    QVERIFY2(window, qPrintable(component.errorString()));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));

    auto *pointer = window->findChild<QObject *>(QStringLiteral("pointerDrag"));
    auto *held = window->findChild<QObject *>(QStringLiteral("heldDrag"));
    QVERIFY(pointer && held);
    QSignalSpy started(pointer, SIGNAL(started(QPointF)));
    QSignalSpy dropped(pointer, SIGNAL(dropped(QPointF,QPointF)));
    QSignalSpy canceled(held, SIGNAL(canceled(QPointF)));
    QSignalSpy heldDrop(held, SIGNAL(dropped(QPointF,QPointF)));
    QVERIFY(started.isValid() && dropped.isValid() && canceled.isValid() && heldDrop.isValid());

    QTest::mousePress(window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(window.get(), QPoint(23, 20));
    QCOMPARE(started.count(), 0);
    QTest::mouseMove(window.get(), QPoint(42, 20));
    QTRY_COMPARE(started.count(), 1);
    QTest::mouseMove(window.get(), QPoint(125, 30));
    QTest::mouseRelease(window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(125, 30));
    QCOMPARE(dropped.count(), 1);
    QCOMPARE(dropped.first().at(0).toPointF(), QPointF(105, 10));
    QCOMPARE(dropped.first().at(1).toPointF(), QPointF(125, 30));
    QVERIFY(!pointer->property("active").toBool());

    QVERIFY(QMetaObject::invokeMethod(held, "begin", Q_ARG(QPointF, QPointF(3, 5))));
    QVERIFY(QMetaObject::invokeMethod(held, "update", Q_ARG(QPointF, QPointF(8, 9))));
    QVERIFY(QMetaObject::invokeMethod(held, "cancel"));
    QVERIFY(QMetaObject::invokeMethod(held, "finish", Q_ARG(QPointF, QPointF(10, 12))));
    QCOMPARE(canceled.count(), 1);
    QCOMPARE(canceled.first().at(0).toPointF(), QPointF(8, 9));
    QCOMPARE(heldDrop.count(), 0);
    QVERIFY(!held->property("active").toBool());
}

void TaskbarQmlTest::sdkLauncherItemsActivateAndRequestContext()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import Astrea.Shared

        Window {
            width: 200
            height: 200
            ShellAppRow {
                objectName: "row"
                width: 190
                app: ({ name: "Example" })
            }
            ShellAppTile {
                objectName: "tile"
                y: 60
                width: 80
                height: 80
                app: ({ name: "Example" })
            }
        }
    )qml", QUrl());
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QQuickWindow> window(qobject_cast<QQuickWindow *>(component.create()));
    QVERIFY2(window, qPrintable(component.errorString()));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));

    for (const auto &name : {QStringLiteral("row"), QStringLiteral("tile")}) {
        auto *item = visualItem(window->contentItem(), name);
        QVERIFY(item);
        QSignalSpy activated(item, SIGNAL(activated()));
        QSignalSpy context(item, SIGNAL(contextRequested(qreal,qreal)));
        QVERIFY(activated.isValid() && context.isValid());

        const QPoint point = item->mapToScene(QPointF(12, 14)).toPoint();
        QTest::mouseClick(window.get(), Qt::RightButton, Qt::NoModifier, point);
        QCOMPARE(activated.count(), 0);
        QCOMPARE(context.count(), 1);
        QCOMPARE(context.first().at(0).toReal(), 12.0);
        QCOMPARE(context.first().at(1).toReal(), 14.0);

        QTest::mouseClick(window.get(), Qt::LeftButton, Qt::NoModifier, point);
        QCOMPARE(activated.count(), 1);
        item->forceActiveFocus();
        QTest::keyClick(window.get(), Qt::Key_Return);
        QCOMPARE(activated.count(), 2);
        QTest::keyClick(window.get(), Qt::Key_F10, Qt::ShiftModifier);
        QCOMPARE(context.count(), 2);
        QCOMPARE(context.last().at(0).toReal(), item->width() / 2);
        QCOMPARE(context.last().at(1).toReal(), item->height() / 2);
    }
}

void TaskbarQmlTest::startMenuStylesInstantiate()
{
    DockController dock;
    StartMenuController menu(nullptr, nullptr);
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("DockController", &dock);
    engine.rootContext()->setContextProperty("StartMenuController", &menu);

    for (const QString &style : {QStringLiteral("LauncherMenu"), QStringLiteral("LaunchpadMenu"),
                                 QStringLiteral("Windows10Menu"), QStringLiteral("Windows11Menu")}) {
        QQmlComponent component(&engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/StartMenu/qml/styles/%1.qml").arg(style)));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> item(component.create());
        QVERIFY2(item, qPrintable(component.errorString()));
    }
}

void TaskbarQmlTest::astreaButtonAndOptionalWorkspaces()
{
    QStandardPaths::setTestModeEnabled(true);
    DockController dock;
    auto config = DockConfig::defaults();
    config.style = QStringLiteral("taskbar");
    config.taskbarShowStatus = false;
    dock.applyConfig(config);
    BarPopupController popup;
    BarController bar(nullptr, nullptr);
    QVERIFY(bar.taskbarOrderStore()->resetToDefault());
    QSignalSpy launches(&dock, &DockController::launcherRequested);

    QStandardItemModel workspaces;
    workspaces.setItemRoleNames({{Qt::UserRole, "id"}, {Qt::UserRole + 1, "protocolId"},
        {Qt::UserRole + 2, "active"}, {Qt::UserRole + 3, "occupied"},
        {Qt::UserRole + 4, "urgent"}});
    for (int i = 0; i < 2; ++i) {
        auto *item = new QStandardItem;
        item->setData(QString::number(i), Qt::UserRole);
        item->setData(QString::number(i), Qt::UserRole + 1);
        item->setData(i == 0, Qt::UserRole + 2);
        item->setData(false, Qt::UserRole + 3);
        item->setData(false, Qt::UserRole + 4);
        workspaces.appendRow(item);
    }
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("DockController", &dock);
    engine.rootContext()->setContextProperty("WorkspaceModel", &workspaces);
    engine.rootContext()->setContextProperty("BarController", &bar);
    QQmlComponent component(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Dock/qml/components/TaskbarPanel.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QQuickItem> panel(qobject_cast<QQuickItem *>(
        component.createWithInitialProperties({{"outputWidth", 800}, {"outputHeight", 600},
            {"outputKey", QStringLiteral("test-output")},
            {"barPopupController", QVariant::fromValue(&popup)}})));
    QVERIFY2(panel, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(800, dock.taskbarHeight());
    panel->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *button = panel->findChild<QQuickItem *>("taskbarStartButton");
    auto *logo = panel->findChild<QQuickItem *>("taskbarAstreaLogo");
    auto *loader = panel->findChild<QQuickItem *>("taskbarWorkspaceLoader");
    QVERIFY(button && logo && loader);
    QTRY_COMPARE(logo->property("status").toInt(), 1);
    QObject *strip = loader->property("item").value<QObject *>();
    QVERIFY(strip);
    QTRY_COMPARE(strip->property("workspaceCount").toInt(), 2);
    QVERIFY(loader->width() > 0);
    QVERIFY(loader->mapToItem(panel.get(), 0, 0).x() < panel->width() / 3);
    QCOMPARE(bar.taskbarOrderStore()->sideOf("builtin:workspaces"), QStringLiteral("left"));
    const QPoint center = button->mapToItem(window.contentItem(),
        button->width() / 2, button->height() / 2).toPoint();
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(launches.count(), 1);
    QVERIFY(!popup.isOpen());
    QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier, center);
    QCOMPARE(launches.count(), 1);
    QVERIFY(popup.isOpen());
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::AstreaMenu);
    QCOMPARE(popup.bottomInset(), dock.taskbarHeight());
    QCOMPARE(popup.anchorX(), center.x());

    config.taskbarShowWorkspaces = false;
    dock.applyConfig(config);
    QTRY_VERIFY(!loader->property("item").value<QObject *>());
    QTRY_COMPARE(loader->width(), 0);
    config.taskbarShowWorkspaces = true;
    dock.applyConfig(config);
    QTRY_VERIFY(loader->property("item").value<QObject *>());

    popup.clearForOutput();
    QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier, QPoint(4, window.height() / 2));
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::BarContextMenu);
    QCOMPARE(popup.bottomInset(), dock.taskbarHeight());

    QQmlComponent overlayComponent(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    QVERIFY2(overlayComponent.isReady(), qPrintable(overlayComponent.errorString()));
    std::unique_ptr<QQuickWindow> overlay(qobject_cast<QQuickWindow *>(
        overlayComponent.createWithInitialProperties({{"outputWidth", 800}, {"outputHeight", 480},
            {"barController", QVariant::fromValue(&bar)},
            {"popupController", QVariant::fromValue(&popup)}})));
    QVERIFY2(overlay, qPrintable(overlayComponent.errorString()));
    overlay->show();
    QVERIFY(QTest::qWaitForWindowExposed(overlay.get()));
    auto *action = overlay->findChild<QQuickItem *>("editMenuBarAction");
    QVERIFY(action);
    QTRY_COMPARE(overlay->property("presentation").toReal(), 1.0);
    const QPoint editCenter = action->mapToItem(overlay->contentItem(),
        action->width() / 2, action->height() / 2).toPoint();
    QTest::mouseClick(overlay.get(), Qt::LeftButton, Qt::NoModifier, editCenter);
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::EditMenuBar);
    QVERIFY(bar.menuBarEditing());
    auto *gallery = overlay->findChild<QQuickItem *>("editMenuBarGallery");
    QVERIFY(gallery && gallery->isVisible());
    QCOMPARE(gallery->property("store").value<QObject *>(), bar.taskbarOrderStore());
    QTRY_COMPARE(overlay->property("presentation").toReal(), 1.0);
    QCOMPARE(gallery->property("maxHeight").toInt(), 480 - dock.taskbarHeight() - 16);
    QCOMPARE(qRound(gallery->y() + gallery->height()), 480 - dock.taskbarHeight() - 8);
    QVERIFY(gallery->y() >= 8);
    QTest::keyClick(overlay.get(), Qt::Key_Escape);
    QTRY_VERIFY(!popup.surfaceRequired());
    QVERIFY(!bar.menuBarEditing());
    overlay->hide();
    config.taskbarShowStatus = true;
    dock.applyConfig(config);
    auto *statusArea = visualItem(panel.get(), "taskbarZone-right");
    QVERIFY(statusArea);
    auto *network = statusArea->findChild<QQuickItem *>("networkIndicator");
    auto *statusLayout = statusArea->findChild<QQuickItem *>("taskbarStatusLayout-right");
    QVERIFY(network && statusLayout);
    QTRY_VERIFY(network->isVisible());
    QTest::qWait(300);
    const QPoint networkCenter = network->mapToItem(window.contentItem(),
        network->width() / 2, network->height() / 2).toPoint();
    QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier, networkCenter);
    QCOMPARE(popup.kind(), BarPopupController::PopupKind::BarContextMenu);
    QCOMPARE(popup.bottomInset(), dock.taskbarHeight());
    QCOMPARE(popup.anchorX(), qRound(network->mapToItem(window.contentItem(),
        network->width() / 2, network->height() / 2).x()));
    QTRY_VERIFY(bar.taskbarOrderStore()->dropTarget(QStringLiteral("test-output"),
        networkCenter.x(), 580).value("inside").toBool());
    QVERIFY(!bar.taskbarOrderStore()->dropTarget(QStringLiteral("test-output"),
        networkCenter.x(), 200).value("inside").toBool());
    bar.setMenuBarEditing(true);
    QVERIFY(statusLayout->property("editing").toBool());
    QCOMPARE(statusLayout->property("pullDirection").toInt(), -1);
    config.taskbarHeight = 32;
    dock.applyConfig(config);
    QTRY_COMPARE(statusLayout->scale(), 32.0 / 48.0);
    config.taskbarHeight = 72;
    dock.applyConfig(config);
    QTRY_COMPARE(statusLayout->scale(), 72.0 / 48.0);
    config.taskbarHeight = 48;
    dock.applyConfig(config);
    QTest::qWait(300);
    const auto dragTo = [&](QQuickItem *item, int x) {
        const QPoint from = item->mapToItem(window.contentItem(), item->width() / 2, item->height() / 2).toPoint();
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(&window, from + QPoint(x < from.x() ? -12 : 12, 0), 30);
        QTest::mouseMove(&window, QPoint(x, from.y()), 30);
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(x, from.y()));
    };
    auto *astreaSlot = visualItem(panel.get(), "taskbarAstreaSlot");
    QVERIFY(astreaSlot);
    dragTo(astreaSlot, 90);
    QTRY_COMPARE(bar.taskbarOrderStore()->sideOf("builtin:astrea"), QStringLiteral("left"));
    QTest::qWait(300);
    dragTo(astreaSlot, 700);
    QTRY_COMPARE(bar.taskbarOrderStore()->sideOf("builtin:astrea"), QStringLiteral("right"));
    QTest::qWait(300);
    dragTo(astreaSlot, 400);
    QTRY_COMPARE(bar.taskbarOrderStore()->sideOf("builtin:astrea"), QStringLiteral("center"));
    QCOMPARE(launches.count(), 1);
    auto *workspacesSlot = visualItem(panel.get(), "taskbarWorkspacesSlot");
    QVERIFY(workspacesSlot);
    for (const auto &destination : {QPair<int, QString>{400, "center"}, {700, "right"}, {70, "left"}}) {
        QTest::qWait(300);
        dragTo(workspacesSlot, destination.first);
        QTRY_COMPARE(bar.taskbarOrderStore()->sideOf("builtin:workspaces"), destination.second);
    }
    QTest::qWait(300);
    dragTo(network, 120);
    QTRY_COMPARE(bar.taskbarOrderStore()->sideOf("builtin:network"), QStringLiteral("left"));
    QVERIFY(bar.taskbarOrderStore()->resetToDefault());
    panel->setParentItem(nullptr);
}

void TaskbarQmlTest::draggingAppsPersistsPinOrderWithoutLaunching()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath("dock.json");
    DockConfigPersistence persistence(path);
    DockController dock(nullptr, nullptr, &persistence);
    auto catalog = std::make_shared<DesktopEntrySnapshot>();
    for (const QString &name : {QStringLiteral("one"), QStringLiteral("two"), QStringLiteral("three")}) {
        DesktopEntryRecord entry;
        entry.desktopFileName = name + ".desktop";
        entry.id = name;
        entry.name = name;
        entry.exec = name;
        catalog->entries.append(entry);
    }
    QVERIFY(catalog->rebuildIndexes());
    dock.setCatalogSnapshot(catalog);
    auto config = DockConfig::defaults();
    config.style = "taskbar";
    config.taskbarShowStatus = false;
    config.taskbarShowWorkspaces = false;
    config.pins = {"one.desktop", "two.desktop", "three.desktop"};
    dock.applyConfig(config);
    BarController bar(nullptr, nullptr);
    QVERIFY(bar.taskbarOrderStore()->resetToDefault());
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("BarController", &bar);
    engine.rootContext()->setContextProperty("DockController", &dock);
    QQmlComponent component(&engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Dock/qml/components/TaskbarPanel.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QQuickItem> panel(qobject_cast<QQuickItem *>(
        component.createWithInitialProperties({{"outputWidth", 800}, {"outputHeight", 600},
            {"outputKey", QStringLiteral("test-apps")}})));
    QVERIFY2(panel, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(800, dock.taskbarHeight());
    panel->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const auto center = [&](const QString &file) {
        auto *item = visualItem(panel.get(), "taskbarApp-desktop:" + file);
        return item ? item->mapToItem(window.contentItem(), item->width() / 2, item->height() / 2).toPoint()
                    : QPoint();
    };
    const QPoint from = center("one.desktop");
    const QPoint to = center("three.desktop");
    QVERIFY(!from.isNull() && !to.isNull());
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, from);
    // A quick drag may cross the threshold and reach the target in one event.
    QTest::mouseMove(&window, to, 30);
    QTRY_VERIFY(qAbs(center("one.desktop").x() - to.x()) <= 2);
    QCOMPARE(dock.appModel()->desktopFileNameAt(0), QStringLiteral("one.desktop"));
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, to);
    QTRY_COMPARE(dock.appModel()->desktopFileNameAt(2), QStringLiteral("one.desktop"));
    QCOMPARE(DockConfigCodec::readJsonObject(path).object.value("pins").toArray(),
        QJsonArray({"two.desktop", "three.desktop", "one.desktop"}));
    QVERIFY(dock.lastError().isEmpty());
    bar.setMenuBarEditing(true);
    QTest::qWait(300);
    auto *appsSlot = visualItem(panel.get(), "taskbarAppsSlot");
    QVERIFY(appsSlot && appsSlot->isVisible());
    for (const auto &destination : {QPair<int, QString>{100, "left"}, {700, "right"}, {400, "center"}}) {
        const QPoint start = appsSlot->mapToItem(window.contentItem(), appsSlot->width() / 2, appsSlot->height() / 2).toPoint();
        const QPoint end(destination.first, start.y());
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&window, start + QPoint(end.x() < start.x() ? -12 : 12, 0), 30);
        QTest::mouseMove(&window, end, 30);
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, end);
        QTRY_COMPARE(bar.taskbarOrderStore()->sideOf("builtin:apps"), destination.second);
        QTest::qWait(300);
    }
    QVERIFY(dock.lastError().isEmpty());
    QCOMPARE(dock.appModel()->desktopFileNameAt(2), QStringLiteral("one.desktop"));
    bar.setMenuBarEditing(false);
    config.taskbarAlignment = "left";
    config.pins = {"two.desktop", "three.desktop", "one.desktop"};
    dock.applyConfig(config);
    QTRY_COMPARE(bar.taskbarOrderStore()->sideOf("builtin:apps"), QStringLiteral("left"));
    QCOMPARE(bar.taskbarOrderStore()->sideOf("builtin:astrea"), QStringLiteral("left"));
    QTRY_VERIFY(center("one.desktop").x() < window.width() / 2);
    // Slots join the left group after the config reload; sample once settled.
    QTest::qWait(300);
    const QPoint leftFrom = center("one.desktop");
    const QPoint leftTo = center("two.desktop");
    QVERIFY(leftFrom.x() > leftTo.x());
    const QPoint halfway((leftFrom.x() + leftTo.x()) / 2, leftFrom.y());
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, leftFrom);
    QTest::mouseMove(&window, halfway, 30);
    QTRY_VERIFY(qAbs(center("one.desktop").x() - halfway.x()) <= 2);

    auto updatedCatalog = std::make_shared<DesktopEntrySnapshot>(*catalog);
    updatedCatalog->entries[0].name = QStringLiteral("Updated label");
    dock.setCatalogSnapshot(updatedCatalog);
    QCOMPARE(panel->property("draggedTaskKey").toString(), QStringLiteral("desktop:one.desktop"));
    QTest::mouseMove(&window, leftTo, 30);
    // The scaled delegate can be a few pixels from the pointer; the
    // subsequent drop verifies the exact destination.
    QTRY_VERIFY(qAbs(center("one.desktop").x() - leftTo.x()) <= 8);
    QCOMPARE(dock.appModel()->desktopFileNameAt(2), QStringLiteral("one.desktop"));
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, leftTo);
    QTRY_COMPARE(dock.appModel()->desktopFileNameAt(0), QStringLiteral("one.desktop"));
    QVERIFY(dock.lastError().isEmpty());
    QVERIFY(bar.taskbarOrderStore()->resetToDefault());
    panel->setParentItem(nullptr);
}

void TaskbarQmlTest::windowsStartMenuFollowsDockAndPersistsFooterOrder()
{
    DockController dock;
    auto config = DockConfig::defaults();
    config.startMenuExitToScreenEdge = true;
    config.startMenuShowRecommended = false;
    dock.applyConfig(config);

    QTemporaryDir state;
    QVERIFY(state.isValid());
    const QString statePath = state.filePath(QStringLiteral("start.json"));
    StartMenuController menu(nullptr, nullptr);
    menu.setStatePath(statePath);

    QQmlEngine engine;
    engine.rootContext()->setContextProperty("DockController", &dock);
    engine.rootContext()->setContextProperty("StartMenuController", &menu);
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import QtQuick.Window
        import "qrc:/qt/qml/Astrea/Shell/StartMenu/qml/styles" as Start

        Window {
            width: 1100
            height: 900
            property rect startButtonRect: Qt.rect(725, 845, 50, 50)
            property rect startBarRect: Qt.rect(650, 835, 440, 60)
            Start.Windows11Menu { anchors.fill: parent }
        }
    )qml", QUrl());
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QQuickWindow> window(qobject_cast<QQuickWindow *>(component.create()));
    QVERIFY2(window, qPrintable(component.errorString()));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));

    auto *panel = visualItem(window->contentItem(), QStringLiteral("windowsStartPanel"));
    auto *recommended = visualItem(window->contentItem(), QStringLiteral("recommendedTitle"));
    QVERIFY(panel && recommended);
    menu.show();
    QTRY_COMPARE(panel->x(), 225.0);
    QTRY_COMPARE(panel->y() + panel->height(), 823.0);
    QVERIFY(!recommended->isVisible());

    auto *documents = visualItem(panel, QStringLiteral("footerShortcut-documents"));
    auto *power = visualItem(panel, QStringLiteral("footerShortcut-power"));
    QVERIFY(documents && power);
    const QPoint from = documents->mapToScene(QPointF(20, 20)).toPoint();
    const QPoint to = power->mapToScene(QPointF(20, 20)).toPoint();
    QTest::mousePress(window.get(), Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window.get(), from + QPoint(35, 0));
    QTest::mouseMove(window.get(), to);
    QTest::mouseRelease(window.get(), Qt::LeftButton, Qt::NoModifier, to);
    QTRY_COMPARE(menu.footerShortcuts().last(), QStringLiteral("documents"));
    StartMenuController reopened(nullptr, nullptr);
    reopened.setStatePath(statePath);
    QCOMPARE(reopened.footerShortcuts(), menu.footerShortcuts());

    menu.close();
    QTRY_VERIFY(panel->y() >= window->height());
}

QTEST_MAIN(TaskbarQmlTest)
#include "TaskbarQmlTest.moc"
