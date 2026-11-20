#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include "overview/OverviewController.hpp"

class OverviewQmlSmokeTest final : public QObject {
    Q_OBJECT

private slots:
    void controllerJoinsTyphonGeometryWithToplevels();
    void chromeAndBackdropLoadAndFollowTheState();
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
        {1, QRect(600, 46, 160, 100), true, false, false},
        {2, QRect(788, 46, 160, 100), false, true, true},
    };
    state.windows = {{QStringLiteral("17"), QRect(200, 300, 400, 250), true}};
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
    QCOMPARE(controller.spaces().size(), 2);
    const QVariantMap first = controller.spaces().first().toMap();
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("Desktop 1"));
    QVERIFY(controller.spaces().last().toMap().value(QStringLiteral("isNew")).toBool());
    const QVariantMap window = controller.windows().first().toMap();
    QCOMPARE(window.value(QStringLiteral("title")).toString(), QStringLiteral("notes.txt"));
    QCOMPARE(window.value(QStringLiteral("appName")).toString(),
             QStringLiteral("org.example.Editor"));

    TyphonOverviewState closing = openState();
    closing.phase = TyphonOverviewState::Phase::Closing;
    controller.applyState(closing);
    QVERIFY(controller.closing());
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
            auto *highlight =
                findItem(window->contentItem(), QStringLiteral("overviewSpaceHighlight-2"));
            QVERIFY(highlight);
            QTRY_COMPARE_WITH_TIMEOUT(highlight->opacity(), 1.0, 1000);
        } else {
            QVERIFY(findItem(window->contentItem(), QStringLiteral("overviewSpaceCard-1")));
            QVERIFY(findItem(window->contentItem(), QStringLiteral("overviewSpaceCard-2")));
        }

        TyphonOverviewState closing = openState();
        closing.phase = TyphonOverviewState::Phase::Closing;
        controller.applyState(closing);
        QTRY_COMPARE_WITH_TIMEOUT(window->property("presence").toReal(), 0.0, 2000);
        controller.applyState(openState());
    }
}

QTEST_MAIN(OverviewQmlSmokeTest)
#include "OverviewQmlSmokeTest.moc"
