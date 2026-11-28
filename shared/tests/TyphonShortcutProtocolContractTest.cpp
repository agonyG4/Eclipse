#include <QCryptographicHash>
#include <QFile>
#include <QTest>

class TyphonShortcutProtocolContractTest final : public QObject {
    Q_OBJECT

private slots:
    void fixtureMatchesCommittedProtocol();
};

void TyphonShortcutProtocolContractTest::fixtureMatchesCommittedProtocol()
{
    QFile file(QStringLiteral(ASTREA_SHORTCUT_PROTOCOL_SOURCE_FILE));
    QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
    const QByteArray xml = file.readAll();

    QCOMPARE(QCryptographicHash::hash(xml, QCryptographicHash::Sha256).toHex(),
             QByteArrayLiteral("65cb7197adae5db6bf5939ec086f020b328e7dabb6fdecb630f2626d01f54c87"));
    QVERIFY(xml.contains("interface name=\"astrea_shortcuts_manager_v1\""));
    QVERIFY(xml.contains("interface name=\"astrea_shortcut_v1\""));
    QVERIFY(xml.contains("<event name=\"pressed\">"));
    QVERIFY(xml.contains("<event name=\"repeated\">"));
    QVERIFY(xml.contains("<event name=\"released\">"));
    QVERIFY(xml.contains("<event name=\"cancelled\">"));
    QVERIFY(xml.contains("<request name=\"register_shortcut_if_available\" since=\"2\">"));
    QVERIFY(xml.contains("<event name=\"registered\" since=\"2\">"));
    QVERIFY(xml.contains("<event name=\"rejected\" since=\"2\">"));
}

QTEST_GUILESS_MAIN(TyphonShortcutProtocolContractTest)
#include "TyphonShortcutProtocolContractTest.moc"
