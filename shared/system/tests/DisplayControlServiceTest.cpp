#include "system/display/DisplayControlService.hpp"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using Astrea::System::DisplayControlService;

namespace {

// Writes an executable shell script and returns its path.
QString writeTool(const QTemporaryDir &directory, const QString &name, const QByteArray &body)
{
    const QString path = directory.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    file.write("#!/bin/sh\n");
    file.write(body);
    file.close();
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                        | QFileDevice::ExeOwner);
    return path;
}

QStringList readLog(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

} // namespace

class DisplayControlServiceTest final : public QObject {
    Q_OBJECT

private slots:
    void parsesDetectedDisplays();
    void parsesVcpReplies();
    void readsBrightnessOfTheFirstDisplay();
    void collapsesWritesWhileOneRuns();
    void followsTheTargetConnector();
    void missingDdcutilLeavesBrightnessUnavailable();
    void togglesVrrAndRemembersThePolicy();
};

void DisplayControlServiceTest::parsesDetectedDisplays()
{
    const QString output = QStringLiteral(
        "Display 1\n"
        "   I2C bus:          /dev/i2c-3\n"
        "   DRM connector:    card0-DP-1\n"
        "   drm_connector_id: 779\n"
        "   Monitor:          MSD:CRS24B:0000000000001\n"
        "\n"
        "Invalid display\n"
        "   I2C bus:          /dev/i2c-5\n"
        "   DRM connector:    card0-HDMI-A-1\n"
        "\n"
        "Display 2\n"
        "   I2C bus:          /dev/i2c-7\n"
        "   DRM connector:    card1-DP-3\n");
    const auto monitors = DisplayControlService::parseDetect(output);
    QCOMPARE(monitors.size(), 2);
    QCOMPARE(monitors.at(0).bus, 3);
    QCOMPARE(monitors.at(0).connector, QStringLiteral("DP-1"));
    QCOMPARE(monitors.at(1).bus, 7);
    QCOMPARE(monitors.at(1).connector, QStringLiteral("DP-3"));
    QVERIFY(DisplayControlService::parseDetect(QString()).isEmpty());
}

void DisplayControlServiceTest::parsesVcpReplies()
{
    QCOMPARE(DisplayControlService::parseVcp(QStringLiteral("VCP 10 C 70 100\n")),
             qMakePair(70, 100));
    QCOMPARE(DisplayControlService::parseVcp(QStringLiteral("VCP 10 C 300 255")),
             qMakePair(255, 255));
    QCOMPARE(DisplayControlService::parseVcp(QStringLiteral("VCP 10 ERR")), qMakePair(-1, -1));
    QCOMPARE(DisplayControlService::parseVcp(QStringLiteral("VCP 10 C 5 0")), qMakePair(-1, -1));
}

void DisplayControlServiceTest::readsBrightnessOfTheFirstDisplay()
{
    QTemporaryDir directory;
    const QString tool = writeTool(directory, QStringLiteral("ddcutil"),
        "case \"$*\" in\n"
        "  'detect --terse') printf 'Display 1\\n   I2C bus: /dev/i2c-4\\n   DRM connector: card0-DP-2\\n' ;;\n"
        "  *getvcp*) echo 'VCP 10 C 35 50' ;;\n"
        "esac\n");
    qputenv("ASTREA_DDCUTIL", tool.toUtf8());
    DisplayControlService service;
    qunsetenv("ASTREA_DDCUTIL");

    service.refreshBrightness();
    QTRY_VERIFY(service.brightnessReady());
    QVERIFY(service.brightnessAvailable());
    QCOMPARE(service.brightness(), 70);
    QCOMPARE(service.brightnessConnector(), QStringLiteral("DP-2"));
    QCOMPARE(service.brightnessConnectors(), QStringList{QStringLiteral("DP-2")});
}

void DisplayControlServiceTest::collapsesWritesWhileOneRuns()
{
    QTemporaryDir directory;
    const QString log = directory.filePath(QStringLiteral("calls.log"));
    const QString tool = writeTool(directory, QStringLiteral("ddcutil"),
        QByteArray("echo \"$*\" >> '") + log.toUtf8() + "'\n"
        "case \"$*\" in\n"
        "  'detect --terse') printf 'Display 1\\n   I2C bus: /dev/i2c-3\\n   DRM connector: card0-DP-1\\n' ;;\n"
        "  *getvcp*) echo 'VCP 10 C 100 100' ;;\n"
        "  *setvcp*) sleep 0.3 ;;\n"
        "esac\n");
    qputenv("ASTREA_DDCUTIL", tool.toUtf8());
    DisplayControlService service;
    qunsetenv("ASTREA_DDCUTIL");

    service.refreshBrightness();
    QTRY_VERIFY(service.brightnessReady());
    service.setBrightness(10);
    service.setBrightness(20);
    service.adjustBrightness(10);
    QCOMPARE(service.brightness(), 30);
    QTRY_COMPARE(readLog(log).filter(QStringLiteral("setvcp")).size(), 2);
    QTest::qWait(450);
    const QStringList writes = readLog(log).filter(QStringLiteral("setvcp"));
    QCOMPARE(writes.size(), 2);
    QCOMPARE(writes.at(0),
             QStringLiteral("--bus 3 setvcp 10 10 --noverify --sleep-multiplier=0.05"));
    QCOMPARE(writes.at(1),
             QStringLiteral("--bus 3 setvcp 10 30 --noverify --sleep-multiplier=0.05"));
    QCOMPARE(service.brightnessError(), QString());
}

void DisplayControlServiceTest::followsTheTargetConnector()
{
    QTemporaryDir directory;
    const QString tool = writeTool(directory, QStringLiteral("ddcutil"),
        "case \"$*\" in\n"
        "  'detect --terse') printf 'Display 1\\n   I2C bus: /dev/i2c-3\\n   DRM connector: card0-DP-1\\n"
        "Display 2\\n   I2C bus: /dev/i2c-6\\n   DRM connector: card0-HDMI-A-1\\n' ;;\n"
        "  '--bus 3 getvcp 10 --terse') echo 'VCP 10 C 40 100' ;;\n"
        "  '--bus 6 getvcp 10 --terse') echo 'VCP 10 C 90 100' ;;\n"
        "esac\n");
    qputenv("ASTREA_DDCUTIL", tool.toUtf8());
    DisplayControlService service;
    qunsetenv("ASTREA_DDCUTIL");

    service.setTargetConnector(QStringLiteral("HDMI-A-1"));
    service.refreshBrightness();
    QTRY_VERIFY(service.brightnessReady());
    QCOMPARE(service.brightness(), 90);

    service.setTargetConnector(QStringLiteral("DP-1"));
    QVERIFY(!service.brightnessReady());
    QTRY_VERIFY(service.brightnessReady());
    QCOMPARE(service.brightness(), 40);

    service.setTargetConnector(QStringLiteral("DP-9"));
    QVERIFY(!service.brightnessAvailable());
}

void DisplayControlServiceTest::missingDdcutilLeavesBrightnessUnavailable()
{
    qputenv("ASTREA_DDCUTIL", "/nonexistent/astrea-ddcutil");
    DisplayControlService service;
    qunsetenv("ASTREA_DDCUTIL");
    service.refreshBrightness();
    QTRY_VERIFY(!service.brightnessError().isEmpty());
    QVERIFY(!service.brightnessAvailable());
    service.setBrightness(50);
    QVERIFY(!service.brightnessReady());
}

void DisplayControlServiceTest::togglesVrrAndRemembersThePolicy()
{
    QTemporaryDir directory;
    const QString state = directory.filePath(QStringLiteral("policy"));
    QFile seed(state);
    QVERIFY(seed.open(QIODevice::WriteOnly));
    seed.write("on");
    seed.close();
    const QString tool = writeTool(directory, QStringLiteral("astreactl"),
        QByteArray("state='") + state.toUtf8() + "'\n"
        "[ \"$1\" = --json ] || exit 2\n"
        "if [ \"$3\" = set ]; then printf '%s' \"$4\" > \"$state\"; fi\n"
        "printf '{\"policy\":\"%s\",\"source\":\"saved\"}\\n' \"$(cat \"$state\")\"\n");
    qputenv("ASTREA_ASTREACTL", tool.toUtf8());
    DisplayControlService service;
    qunsetenv("ASTREA_ASTREACTL");

    QVERIFY(!service.vrrAvailable());
    service.refreshVrr();
    QTRY_VERIFY(service.vrrAvailable());
    QCOMPARE(service.vrrPolicy(), QStringLiteral("on"));
    QVERIFY(service.vrrEnabled());

    service.setVrrEnabled(false);
    QCOMPARE(service.vrrPolicy(), QStringLiteral("off"));
    QTRY_VERIFY(!service.vrrBusy());
    QCOMPARE(service.vrrPolicy(), QStringLiteral("off"));
    QVERIFY(!service.vrrEnabled());

    service.setVrrEnabled(true);
    QTRY_VERIFY(!service.vrrBusy());
    QCOMPARE(service.vrrPolicy(), QStringLiteral("on"));

    service.setVrrPolicy(QStringLiteral("bogus"));
    QCOMPARE(service.vrrPolicy(), QStringLiteral("on"));
}

QTEST_GUILESS_MAIN(DisplayControlServiceTest)
#include "DisplayControlServiceTest.moc"
