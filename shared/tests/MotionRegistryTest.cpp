#include "motion/MotionRegistry.hpp"

#include <QEasingCurve>
#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

namespace {
bool replaceFile(const QString &path, const QByteArray &bytes)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}
QVariantMap entry(const MotionRegistry &registry, const QString &key)
{
    return registry.values().value(key).toMap();
}
}

class MotionRegistryTest : public QObject {
    Q_OBJECT
private slots:
    void defaultsAndOverrides()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("animations.json");
        MotionRegistry registry(path);
        QVERIFY(QFile::exists(path));
        QCOMPARE(entry(registry, "startMenu.windows11.open").value("duration").toInt(), 240);
        QCOMPARE(entry(registry, "taskbar.click.shrink").value("scale").toDouble(), 0.86);
        QVERIFY(replaceFile(path, R"({"speed":2,"startMenu":{"windows11":{"open":{"duration":420,"curve":[0.2,0,0.4,1]}}},"taskbar":{"click":{"shrink":{"duration":-20,"scale":0.9}}}})"));
        QTRY_COMPARE(registry.speed(), 2.0);
        QCOMPARE(entry(registry, "startMenu.windows11.open").value("duration").toInt(), 420);
        QCOMPARE(entry(registry, "startMenu.windows11.open").value("curve").value<QEasingCurve>().type(), QEasingCurve::BezierSpline);
        QCOMPARE(entry(registry, "taskbar.click.shrink").value("duration").toInt(), 120);
        QCOMPARE(entry(registry, "taskbar.click.shrink").value("scale").toDouble(), 0.9);
        QVERIFY(replaceFile(path, "{"));
        registry.reload();
        QCOMPARE(registry.speed(), 2.0);
        QVERIFY(replaceFile(path, R"({"enabled":false})"));
        QTRY_VERIFY(!registry.enabled());
        QCOMPARE(registry.speed(), 1.0);
        QCOMPARE(entry(registry, "startMenu.windows11.open").value("duration").toInt(), 240);
    }

    void settingsWritesAndConflict()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("animations.json");
        MotionRegistry registry(path);
        QVERIFY(!entry(registry, "theme.app.fast").value("durationOverridden").toBool());
        const QString before = registry.configText();
        QVERIFY(registry.setSpeed(1.5));
        QCOMPARE(registry.speed(), 1.5);
        QVERIFY(!registry.saveConfigText(before, before));
        QVERIFY(!registry.lastError().isEmpty());
        QVERIFY(registry.setEnabled(false));
        QVERIFY(!registry.enabled());
        const auto current = registry.configText();
        QVERIFY(!registry.saveConfigText("{", current));
        QCOMPARE(registry.configText(), current);
        QVERIFY(registry.saveConfigText(R"({"theme":{"app":{"fast":{"duration":333}}}})", current));
        QCOMPARE(entry(registry, "theme.app.fast").value("duration").toInt(), 333);
        QVERIFY(entry(registry, "theme.app.fast").value("durationOverridden").toBool());
        QVERIFY(registry.resetConfig(registry.configText()));
        QVERIFY(registry.enabled());
        QCOMPARE(registry.speed(), 1.0);
        QVERIFY(!entry(registry, "theme.app.fast").value("durationOverridden").toBool());
    }

    void qmlBindingAndCurve()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(ASTREA_QML_IMPORT_PATH));
        QQmlComponent component(&engine);
        component.setData(R"(
import QtQuick
import Astrea.Shared as Shared
Item {
    property int themeDuration: Shared.Motion.duration("theme.app.fast", 1, 175)
    property int spotlightDuration: Shared.Motion.duration("spotlight.spotlightPanel.scale")
    property int configuredDuration: Shared.Motion.duration("startMenu.windows11.open")
    property int closeDuration: Shared.Motion.startMenuCloseDuration("launcher")
    property int curveType: animation.easing.type
    NumberAnimation {
        id: animation
        duration: Shared.Motion.duration("startMenu.windows11.open")
        easing: Shared.Motion.curve("startMenu.windows11.open")
    }
}
)", QUrl());
        QTRY_VERIFY(component.status() != QQmlComponent::Loading);
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        QCOMPARE(object->property("configuredDuration").toInt(), 240);
        QCOMPARE(object->property("themeDuration").toInt(), 175);
        QCOMPARE(object->property("closeDuration").toInt(), 280);
        const QString path = MotionRegistry::defaultPath();
        QVERIFY(replaceFile(path, R"({"speed":2,"componentSpeeds":{"spotlight":2},"startMenu":{"windows11":{"open":{"duration":400,"curve":[0.1,0,0.9,1]}}}})"));
        QTRY_COMPARE(object->property("configuredDuration").toInt(), 200);
        QCOMPARE(object->property("closeDuration").toInt(), 140);
        QCOMPARE(object->property("themeDuration").toInt(), 88);
        QCOMPARE(object->property("spotlightDuration").toInt(), 45);
        QCOMPARE(object->property("curveType").toInt(), int(QEasingCurve::BezierSpline));
    }
};
QTEST_MAIN(MotionRegistryTest)
#include "MotionRegistryTest.moc"
