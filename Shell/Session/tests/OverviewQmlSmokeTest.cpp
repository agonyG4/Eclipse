#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include <cmath>

#include "Dock/core/DockSurfaceGeometry.hpp"
#include "overview/OverviewController.hpp"
#include "core/ContextMenuController.hpp"

#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Astrea_EffectsPlugin)

class OverviewQmlSmokeTest final : public QObject {
    Q_OBJECT

private slots:
    void controllerJoinsTyphonGeometryWithToplevels();
    void chromeAndBackdropLoadAndFollowTheState();
    void desktopMenuOpensOnACardAndEditsItsName();
    void trackSampleMatchesTyphonSpring();
    void motionStyleFollowsTheSpringTracks();
};

namespace {

TyphonOverviewState openState()
{
    TyphonOverviewState state;
    state.mode = TyphonOverviewState::Mode::Workspaces;
    state.phase = TyphonOverviewState::Phase::Opening;
    state.durationMs = 1;
    state.output = QRect(0, 0, 1440, 900);
    state.barExpanded = true;
    state.barDurationMs = 1;
    state.barHeight = 150;
    state.spaces = {
        {1, QString(), QRect(600, 46, 160, 100), true, false, false},
        {3, QStringLiteral("Music"), QRect(788, 46, 160, 100), false, false, false},
        {2, QString(), QRect(976, 46, 160, 100), false, true, true},
    };
    state.windows = {
        {QStringLiteral("17"), QRect(200, 300, 400, 250), true, QRect(180, 90, 720, 450)}};
    return state;
}

Astrea::Typhon::Snapshot toplevels()
{
    Astrea::Typhon::Snapshot snapshot;
    Astrea::Typhon::Toplevel window;
    window.id = QStringLiteral("17");
    window.appId = QStringLiteral("org.example.Editor");
    window.title = QStringLiteral("notes.txt");
    snapshot.windows.append(window);
    return snapshot;
}

// Repeater delegates have a visual parent but no QObject parent, so
// QObject::findChild cannot reach them.
QQuickItem *findItem(QQuickItem *item, const QString &name)
{
    if (!item)
        return nullptr;
    if (item->objectName() == name)
        return item;
    const auto children = item->childItems();
    for (QQuickItem *child : children) {
        if (QQuickItem *found = findItem(child, name))
            return found;
    }
    return nullptr;
}

} // namespace

void OverviewQmlSmokeTest::controllerJoinsTyphonGeometryWithToplevels()
{
    OverviewController controller(nullptr, nullptr);
    QSignalSpy visible(&controller, &OverviewController::surfaceVisibleChanged);
    controller.setToplevels(toplevels());
    controller.setWallpaperSource(QStringLiteral("/tmp/wallpaper.jpg"));
    QCOMPARE(controller.wallpaperSource(), QStringLiteral("file:///tmp/wallpaper.jpg"));

    controller.applyState(openState());
    QVERIFY(controller.surfaceVisible());
    QCOMPARE(visible.count(), 1);
    QCOMPARE(controller.spaces().size(), 3);
    const QVariantMap first = controller.spaces().first().toMap();
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("Desktop 1"));
    QCOMPARE(controller.spaces().at(1).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("Music"));
    QVERIFY(controller.spaces().last().toMap().value(QStringLiteral("isNew")).toBool());
    QCOMPARE(controller.cardWindows().size(), 1);
    QCOMPARE(controller.cardWindows().first().toMap().value(QStringLiteral("width")).toInt(), 720);
    const QVariantMap window = controller.windows().first().toMap();
    QCOMPARE(window.value(QStringLiteral("title")).toString(), QStringLiteral("notes.txt"));
    QCOMPARE(window.value(QStringLiteral("appName")).toString(),
             QStringLiteral("org.example.Editor"));

    TyphonOverviewState closing = openState();
    closing.phase = TyphonOverviewState::Phase::Closing;
    closing.windows.clear();
    controller.applyState(closing);
    QVERIFY(controller.closing());
    // Typhon stops listing windows while closing; the card keeps them.
    QCOMPARE(controller.cardWindows().size(), 1);
    QVERIFY(controller.surfaceVisible());
    controller.applyState({});
    QVERIFY(!controller.surfaceVisible());
    QCOMPARE(visible.count(), 2);
}

void OverviewQmlSmokeTest::chromeAndBackdropLoadAndFollowTheState()
{
    OverviewController controller(nullptr, nullptr);
    controller.setToplevels(toplevels());
    controller.applyState(openState());
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("OverviewController"), &controller);
    DockSurfaceGeometry dockGeometry;
    engine.rootContext()->setContextProperty(QStringLiteral("DockSurfaceGeometry"), &dockGeometry);

    for (const QString &name : {QStringLiteral("OverviewBackdrop"),
                                QStringLiteral("OverviewChrome")}) {
        QQmlComponent component(
            &engine,
            QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Overview/%1.qml").arg(name)));
        QVERIFY2(component.status() == QQmlComponent::Ready,
                 qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(object.get());
        QVERIFY(window);
        window->resize(1440, 900);
        window->show();
        QTRY_COMPARE_WITH_TIMEOUT(window->property("presence").toReal(), 1.0, 2000);

        if (name == QStringLiteral("OverviewChrome")) {
            auto *label = findItem(window->contentItem(), QStringLiteral("overviewSpaceLabel-1"));
            QVERIFY(label);
            QCOMPARE(label->property("text").toString(), QStringLiteral("Desktop 1"));
            auto *frame = findItem(window->contentItem(), QStringLiteral("overviewWindowFrame-17"));
            QVERIFY(frame);
            QTRY_VERIFY_WITH_TIMEOUT(frame->isVisible(), 1000);
            // The title uses the Dock's tooltip bubble, under the window.
            auto *bubble = findItem(window->contentItem(), QStringLiteral("overviewWindowTitle-17"));
            QVERIFY(bubble);
            QCOMPARE(bubble->objectName(), QStringLiteral("overviewWindowTitle-17"));
            QCOMPARE(bubble->property("pointerEdge").toString(), QStringLiteral("top"));
            QVERIFY(bubble->isVisible());
            QVERIFY(bubble->y() > 250);
            auto *title = findItem(window->contentItem(), QStringLiteral("overviewWindowTitleText-17"));
            QVERIFY(title);
            QCOMPARE(title->property("text").toString(), QStringLiteral("notes.txt"));
            auto *highlight =
                findItem(window->contentItem(), QStringLiteral("overviewSpaceHighlight-2"));
            QVERIFY(highlight);
            QTRY_COMPARE_WITH_TIMEOUT(highlight->opacity(), 1.0, 1000);
        } else {
            QVERIFY(findItem(window->contentItem(), QStringLiteral("overviewSpaceCard-1")));
            // The shown desktop's card draws its windows at their place,
            // scaled from the output (1440 wide) to the card (160 wide).
            auto *shown = findItem(window->contentItem(), QStringLiteral("overviewSpaceWindows-1"));
            QVERIFY(shown);
            QVERIFY(shown->isVisible());
            auto *thumb = findItem(window->contentItem(), QStringLiteral("overviewSpaceWindow-17"));
            QVERIFY(thumb);
            QCOMPARE(thumb->x(), 20.0);
            QCOMPARE(thumb->y(), 10.0);
            QCOMPARE(thumb->width(), 80.0);
            QCOMPARE(thumb->height(), 50.0);
            auto *other = findItem(window->contentItem(), QStringLiteral("overviewSpaceWindows-3"));
            QVERIFY(other);
            QVERIFY(!other->isVisible());
            QVERIFY(findItem(window->contentItem(), QStringLiteral("overviewSpaceCard-2")));
        }

        auto lifted = openState();
        lifted.spaces[0].lifted = true;
        controller.applyState(lifted);
        const QString prefix = name == QStringLiteral("OverviewChrome")
            ? QStringLiteral("overviewSpaceChrome-") : QStringLiteral("overviewSpaceCard-");
        auto *raised = findItem(window->contentItem(), prefix + QStringLiteral("1"));
        auto *neighbour = findItem(window->contentItem(), prefix + QStringLiteral("2"));
        QVERIFY(raised && neighbour);
        QVERIFY(raised->z() > neighbour->z());
        controller.applyState(openState());
        QVERIFY(raised->z() < neighbour->z());

        TyphonOverviewState closing = openState();
        closing.phase = TyphonOverviewState::Phase::Closing;
        controller.applyState(closing);
        QTRY_COMPARE_WITH_TIMEOUT(window->property("presence").toReal(), 0.0, 2000);
        controller.applyState(openState());
    }
}

void OverviewQmlSmokeTest::desktopMenuOpensOnACardAndEditsItsName()
{
    OverviewController controller(nullptr, nullptr);
    QSignalSpy menu(&controller, &OverviewController::menuChanged);
    controller.openMenu(3, QPoint(800, 120));
    QVERIFY(!controller.menuVisible()); // nothing shown yet

    controller.applyState(openState());
    controller.openMenu(2, QPoint(980, 120));
    QVERIFY(!controller.menuVisible()); // the new desktop has no menu
    controller.openMenu(3, QPoint(800, 120));
    QVERIFY(controller.menuVisible());
    QCOMPARE(controller.menuName(), QStringLiteral("Music"));
    QCOMPARE(controller.menuCard(), QRect(788, 46, 160, 100));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("OverviewController"), &controller);
    Astrea::Shell::ContextMenuController sharedMenu;
    QVERIFY(controller.presentContextMenu(&sharedMenu, QStringLiteral("test-output")));
    QVERIFY(sharedMenu.overviewTarget());
    QCOMPARE(sharedMenu.model()->rowCount(), 1);
    QQmlComponent component(
        &engine, QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/ContextMenu/qml/ContextMenuOverlaySurface.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
    std::unique_ptr<QObject> object(component.createWithInitialProperties({
        {QStringLiteral("contextMenuController"), QVariant::fromValue(&sharedMenu)},
        {QStringLiteral("outputWidth"), 1440}, {QStringLiteral("outputHeight"), 900}}));
    QVERIFY2(object, qPrintable(component.errorString()));
    auto *window = qobject_cast<QQuickWindow *>(object.get());
    QVERIFY(window);
    window->resize(1440, 900);
    window->show();

    auto *card = findItem(window->contentItem(), QStringLiteral("contextMenuView"));
    QVERIFY(card);
    QVERIFY(card->isVisible());
    QVERIFY(!findItem(window->contentItem(), QStringLiteral("overviewMenuEditor")));

    QVERIFY(sharedMenu.activate(sharedMenu.presentationGeneration(), QStringLiteral("overview.rename")));
    QCOMPARE(sharedMenu.lifecycle(), Astrea::Shell::ContextMenuController::Lifecycle::Open);
    QTRY_VERIFY(findItem(window->contentItem(), QStringLiteral("overviewMenuEditor")));
    auto *editor = findItem(window->contentItem(), QStringLiteral("overviewMenuEditor"));
    QVERIFY(editor->isVisible());
    QVERIFY(!card->isVisible());
    auto *input = findItem(window->contentItem(), QStringLiteral("overviewMenuNameInput"));
    QVERIFY(input);
    QCOMPARE(input->property("text").toString(), QStringLiteral("Music"));
    // Under the card, where its label is.
    QCOMPARE(editor->y(), 46.0 + 100.0 + 4.0);

    controller.closeMenu();
    QVERIFY(!controller.menuVisible());
    QVERIFY(!controller.menuEditing());

    // Closing the overview takes the menu with it.
    controller.openMenu(1, QPoint(600, 120));
    QVERIFY(controller.menuVisible());
    TyphonOverviewState closing = openState();
    closing.phase = TyphonOverviewState::Phase::Closing;
    controller.applyState(closing);
    QVERIFY(!controller.menuVisible());
    QVERIFY(menu.count() >= 4);
}

void OverviewQmlSmokeTest::trackSampleMatchesTyphonSpring()
{
    // Values from Typhon's workspace_progress_curve_reference_values test.
    TyphonOverviewTrack track;
    track.start = 0.0;
    track.target = 1.0;
    track.startedAtNs = 1'000'000'000;
    track.stiffness = 300.0;
    track.damping = 38.1051;
    track.displacementEpsilon = 0.002;
    track.velocityEpsilon = 0.05;
    const auto at = [&](quint64 ms) { return track.sample(1'000'000'000 + ms * 1'000'000); };
    QVERIFY(std::abs(at(50).value - 0.206322027) < 1e-6);
    QVERIFY(std::abs(at(100).value - 0.487646583) < 1e-6);
    QVERIFY(std::abs(at(200).value - 0.819076490) < 1e-6);
    QVERIFY(!at(100).settled);
    QCOMPARE(at(2000).value, 1.0);
    QVERIFY(at(2000).settled);

    TyphonOverviewTrack instant;
    instant.target = 1.0;
    QCOMPARE(instant.sample(0).value, 1.0);
    QVERIFY(instant.sample(0).settled);
}

void OverviewQmlSmokeTest::motionStyleFollowsTheSpringTracks()
{
    // Zero stiffness publishes the target at once, so the test needs no clock.
    TyphonOverviewState state = openState();
    state.style = TyphonOverviewState::Style::Motion;
    state.open.target = 1.0;
    state.bar.target = 1.0;
    OverviewController controller(nullptr, nullptr);
    controller.setToplevels(toplevels());
    controller.applyState(state);
    QCOMPARE(controller.style(), QStringLiteral("motion"));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("OverviewController"), &controller);
    DockSurfaceGeometry dockGeometry;
    engine.rootContext()->setContextProperty(QStringLiteral("DockSurfaceGeometry"), &dockGeometry);

    QQmlComponent component(
        &engine, QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Overview/OverviewBackdrop.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
    std::unique_ptr<QObject> object(component.create());
    QVERIFY2(object, qPrintable(component.errorString()));
    auto *window = qobject_cast<QQuickWindow *>(object.get());
    QVERIFY(window);
    window->resize(1440, 900);
    window->show();
    QTRY_COMPARE_WITH_TIMEOUT(window->property("presence").toReal(), 1.0, 1000);
    auto *card = findItem(window->contentItem(), QStringLiteral("overviewSpaceCard-1"));
    QVERIFY(card);
    QCOMPARE(card->y(), 46.0);

    // Closing: the bar slides back above the output with the open track.
    TyphonOverviewState closing = state;
    closing.phase = TyphonOverviewState::Phase::Closing;
    closing.open.target = 0.0;
    closing.bar.target = 0.0;
    controller.applyState(closing);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("presence").toReal(), 0.0, 1000);
    QVERIFY(card->y() + card->height() < 0.0);
}

QTEST_MAIN(OverviewQmlSmokeTest)
#include "OverviewQmlSmokeTest.moc"
