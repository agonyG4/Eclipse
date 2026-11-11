#include "platform/wayland/HiddenSurfaceRelease.hpp"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QTest>

using namespace std::chrono_literals;

class HiddenSurfaceReleaseTest final : public QObject
{
    Q_OBJECT

private slots:
    void destroysNativeSurfaceAfterGraceAndRecreatesOnShow()
    {
        QQuickWindow window;
        window.resize(64, 64);
        AstreaHiddenSurface::releaseWhileHidden(&window, 30ms);
        QVERIFY(!window.isPersistentGraphics());
        QVERIFY(!window.isPersistentSceneGraph());

        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.handle());

        window.hide();
        QTRY_VERIFY_WITH_TIMEOUT(!window.handle(), 1000);

        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.handle());
    }

    void reshowWithinGraceKeepsNativeSurface()
    {
        QQuickWindow window;
        window.resize(64, 64);
        AstreaHiddenSurface::releaseWhileHidden(&window, 200ms);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        window.hide();
        QTest::qWait(50);
        window.show();
        QTest::qWait(300);
        QVERIFY(window.isVisible());
        QVERIFY(window.handle());
    }
};

QTEST_MAIN(HiddenSurfaceReleaseTest)
#include "HiddenSurfaceReleaseTest.moc"
