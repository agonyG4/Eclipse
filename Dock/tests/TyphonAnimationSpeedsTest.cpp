#include "core/TyphonAnimationSpeeds.hpp"

#include <QFile>
#include <QSaveFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TyphonAnimationSpeedsTest final : public QObject {
    Q_OBJECT

private slots:
    void slotSpeedMultipliesTheGlobalSpeed();
    void invalidValuesFallBackToTyphonDefaults();
    void followsAtomicRewrites();
};

void TyphonAnimationSpeedsTest::slotSpeedMultipliesTheGlobalSpeed()
{
    const auto values = TyphonAnimationSpeeds::parse(
        R"({"enabled":true,"speed":0.5,"slotSpeeds":{"window.minimize":0.25,"window.restore":2.0}})");
    QVERIFY(values.enabled);
    QCOMPARE(values.minimize, 0.125);
    QCOMPARE(values.restore, 1.0);
}

void TyphonAnimationSpeedsTest::invalidValuesFallBackToTyphonDefaults()
{
    const auto values = TyphonAnimationSpeeds::parse(
        R"({"enabled":false,"speed":9.0,"slotSpeeds":{"window.minimize":0.1}})");
    QVERIFY(!values.enabled);
    QCOMPARE(values.minimize, 1.0);
    QCOMPARE(values.restore, 1.0);
    QCOMPARE(TyphonAnimationSpeeds::parse("not json"), TyphonAnimationSpeeds::Values{});
}

void TyphonAnimationSpeedsTest::followsAtomicRewrites()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("animations.json"));
    const auto write = [&path](const QByteArray &json) {
        QSaveFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(json);
        QVERIFY(file.commit());
    };
    write(R"({"speed":1.0})");
    TyphonAnimationSpeeds speeds(path);
    QCOMPARE(speeds.values().minimize, 1.0);

    QSignalSpy changed(&speeds, &TyphonAnimationSpeeds::changed);
    write(R"({"speed":0.5})");
    QTRY_COMPARE(speeds.values().minimize, 0.5);
    QVERIFY(changed.count() >= 1);

    write(R"({"speed":2.0,"slotSpeeds":{"window.minimize":0.25,"window.restore":4.0}})");
    QTRY_COMPARE(speeds.values().restore, 8.0);
    QCOMPARE(speeds.values().minimize, 0.5);
}

QTEST_GUILESS_MAIN(TyphonAnimationSpeedsTest)
#include "TyphonAnimationSpeedsTest.moc"
