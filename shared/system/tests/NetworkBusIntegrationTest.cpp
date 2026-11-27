#include "system/network/NetworkManagerBackend.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QTest>

using namespace Astrea::System;

namespace {
const QString service = QStringLiteral("org.freedesktop.NetworkManager");
const QString root = QStringLiteral("/org/freedesktop/NetworkManager");
const QString dev = root + QStringLiteral("/Devices/1");
const QString wifi = root + QStringLiteral("/Devices/2");
const QString active = root + QStringLiteral("/ActiveConnection/1");
const QString profile = root + QStringLiteral("/Settings/1");
const QString ip4 = root + QStringLiteral("/IP4Config/1");
const QString ap = root + QStringLiteral("/AccessPoint/1");
const QString prop = QStringLiteral("org.freedesktop.DBus.Properties");
const QString deviceInterface = service + QStringLiteral(".Device");
const QString wirelessInterface = deviceInterface + QStringLiteral(".Wireless");
const QString settingsInterface = service + QStringLiteral(".Settings.Connection");

QVariant path(const QString &value) { return QVariant::fromValue(QDBusObjectPath(value)); }
QVariant paths(std::initializer_list<QString> values)
{
    QList<QDBusObjectPath> result;
    for (const QString &value : values)
        result.append(QDBusObjectPath(value));
    return QVariant::fromValue(result);
}

class Fixture final : public QDBusVirtualObject {
public:
    Fixture() {
        settings.sections = {
            {QStringLiteral("connection"), {{QStringLiteral("id"), QStringLiteral("Test connection")}}},
            {QStringLiteral("ipv4"), {{QStringLiteral("method"), QStringLiteral("auto")},
                                      {QStringLiteral("route-metric"), QVariant::fromValue<qint64>(1234567890123LL)},
                                      {QStringLiteral("dns-search"), QStringList{QStringLiteral("example.test")}}}},
            {QStringLiteral("ipv6"), {{QStringLiteral("method"), QStringLiteral("auto")}}},
            {QStringLiteral("other"), {{QStringLiteral("opaque-bytes"), QByteArray::fromHex("00ff41")}}}
        };
        applied = settings;
    }
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override {
        const auto send = [&](QVariantList args = {}) {
            return bus.send(message.createReply(args));
        };
        const auto error = [&](const QString &name) {
            return bus.send(message.createErrorReply(name, QStringLiteral("Fixture rejected request")));
        };
        const QString member = message.member();
        const QString object = message.path();
        const QVariantList args = message.arguments();
        if (message.interface() == prop && member == QStringLiteral("GetAll")) {
            const QString iface = args.value(0).toString();
            QVariantMap props;
            if (object == root) {
                props = {{QStringLiteral("PrimaryConnection"), path(active)},
                         {QStringLiteral("WirelessHardwareEnabled"), true},
                         {QStringLiteral("WirelessEnabled"), enabled}};
            } else if (object == dev && iface == deviceInterface) {
                props = {{QStringLiteral("DeviceType"), 1u},
                         {QStringLiteral("Interface"), QStringLiteral("fixture0")},
                         {QStringLiteral("HwAddress"), QStringLiteral("00:11:22:33:44:55")},
                         {QStringLiteral("Mtu"), 1500u},
                         {QStringLiteral("InterfaceFlags"), 0x10000u}};
            } else if (object == wifi && iface == deviceInterface) {
                props = {{QStringLiteral("DeviceType"), 2u}};
            } else if (object == wifi && iface == wirelessInterface) {
                props = {{QStringLiteral("LastScan"), QVariant::fromValue(lastScan)},
                         {QStringLiteral("ActiveAccessPoint"), path(ap)}};
            } else if (object == dev && iface == deviceInterface + QStringLiteral(".Wired")) {
                props = {{QStringLiteral("Speed"), 1000u}};
            } else if (object == active) {
                props = {{QStringLiteral("State"), 2u}, {QStringLiteral("Id"), QStringLiteral("Test connection")},
                         {QStringLiteral("Devices"), paths({dev})},
                         {QStringLiteral("Connection"), path(profile)},
                         {QStringLiteral("Ip4Config"), path(ip4)},
                         {QStringLiteral("Ip6Config"), path(QStringLiteral("/"))}};
            } else if (object == ip4) {
                const QList<QVariantMap> addresses{{{QStringLiteral("address"), QStringLiteral("192.0.2.10")},
                                                    {QStringLiteral("prefix"), 24u}}};
                props = {{QStringLiteral("AddressData"), QVariant::fromValue(addresses)},
                         {QStringLiteral("Gateway"), QStringLiteral("192.0.2.1")}};
            } else if (object == profile) {
                props = {{QStringLiteral("VersionId"), QVariant::fromValue(version)}};
            } else if (object == ap) {
                props = {{QStringLiteral("Ssid"), QByteArray("Fixture Wi-Fi")},
                         {QStringLiteral("Strength"), QVariant::fromValue<uchar>(77)},
                         {QStringLiteral("Frequency"), 5180u}, {QStringLiteral("Flags"), 1u}};
            } else {
                return error(QStringLiteral("org.freedesktop.DBus.Error.UnknownObject"));
            }
            return send({props});
        }
        if (member == QStringLiteral("GetDevices"))
            return send({paths({dev, wifi, wifi})});
        if (member == QStringLiteral("GetAllAccessPoints"))
            return send({paths({ap, ap})});
        if (member == QStringLiteral("GetSettings") && object == profile) {
            ++profileReads;
            if (unstableReads > 0) { --unstableReads; ++version; }
            return send({QVariant::fromValue(settings)});
        }
        if (member == QStringLiteral("GetAppliedConnection") && object == dev)
            return send({QVariant::fromValue(applied), QVariant::fromValue(appliedVersion)});
        if (member == QStringLiteral("Update2") || member == QStringLiteral("Reapply")) {
            NetworkConnectionSettings incoming;
            if (args.size() != 3 || !args.at(0).canConvert<QDBusArgument>())
                return error(QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"));
            const QDBusArgument raw = args.at(0).value<QDBusArgument>();
            raw >> incoming;
            // Verify preservation of unrelated nested settings, byte arrays,
            // integer width, and exact NetworkManager DNS data signature.
            const auto v4 = incoming.sections.value(QStringLiteral("ipv4"));
            const QVariant metric = v4.value(QStringLiteral("route-metric"));
            const QVariant data = v4.value(QStringLiteral("dns-data"));
            QStringList dns;
            if (data.canConvert<QDBusArgument>())
                data.value<QDBusArgument>() >> dns;
            else
                dns = data.toStringList();
            preserved = preserved && metric.metaType() == QMetaType::fromType<qint64>()
                && metric.toLongLong() == 1234567890123LL
                && incoming.sections.value(QStringLiteral("other")).value(QStringLiteral("opaque-bytes")).toByteArray()
                    == QByteArray::fromHex("00ff41")
                && v4.value(QStringLiteral("ignore-auto-dns")).toBool()
                && dns == QStringList{QStringLiteral("1.1.1.1")}
                && !v4.contains(QStringLiteral("dns"));
            if (member == QStringLiteral("Update2")) {
                QVariantMap options;
                if (args.at(2).canConvert<QDBusArgument>())
                    args.at(2).value<QDBusArgument>() >> options;
                else
                    options = args.at(2).toMap();
                if (options.value(QStringLiteral("version-id")).toULongLong() != version || args.at(1).toUInt() != 1)
                    return error(QStringLiteral("org.freedesktop.NetworkManager.Settings.Connection.Error.VersionIdMismatch"));
                settings = incoming;
                ++version;
                ++writes;
                if (ambiguousWrite) {
                    ambiguousWrite = false;
                    return error(QStringLiteral("org.freedesktop.DBus.Error.NoReply"));
                }
                return send({QVariantMap{}});
            }
            if (args.at(1).toULongLong() != appliedVersion || args.at(2).toUInt() != 0)
                return error(QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"));
            if (rejectReapply) {
                rejectReapply = false;
                return error(QStringLiteral("org.freedesktop.DBus.Error.Failed"));
            }
            applied = incoming;
            ++appliedVersion;
            ++reapplies;
            return send();
        }
        if (member == QStringLiteral("Set") && object == root) {
            enabled = args.value(2).value<QDBusVariant>().variant().toBool();
            ++toggles;
            auto signal = QDBusMessage::createSignal(root, prop, QStringLiteral("PropertiesChanged"));
            signal << service << QVariantMap{{QStringLiteral("WirelessEnabled"), enabled}} << QStringList{};
            bus.send(signal);
            return send();
        }
        if (member == QStringLiteral("RequestScan") && object == wifi) {
            ++scans;
            ++lastScan;
            auto signal = QDBusMessage::createSignal(wifi, prop, QStringLiteral("PropertiesChanged"));
            signal << wirelessInterface << QVariantMap{{QStringLiteral("LastScan"), QVariant::fromValue(lastScan)}} << QStringList{};
            bus.send(signal);
            return send();
        }
        return error(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"));
    }

    NetworkConnectionSettings settings, applied;
    quint64 version = 123, appliedVersion = 567;
    qint64 lastScan = 100;
    int writes = 0, reapplies = 0, toggles = 0, scans = 0;
    int profileReads = 0, unstableReads = 0;
    bool enabled = true, preserved = true, ambiguousWrite = false, rejectReapply = false;
};
} // namespace

class NetworkBusIntegrationTest final : public QObject {
    Q_OBJECT
private slots:
    void exercisesRealWireSignaturesWithoutTouchingHostNetwork() {
        const QByteArray address = qgetenv("DBUS_SESSION_BUS_ADDRESS");
        QVERIFY(!address.isEmpty());
        QVERIFY(qEnvironmentVariableIsSet("ASTREA_NETWORK_TEST_PRIVATE_BUS"));
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", address);
        qDBusRegisterMetaType<NetworkConnectionSettings>();
        qDBusRegisterMetaType<QList<QVariantMap>>();
        qDBusRegisterMetaType<QList<QDBusObjectPath>>();
        auto bus = QDBusConnection::connectToBus(QString::fromUtf8(address), QStringLiteral("network-fixture"));
        QVERIFY(bus.isConnected());
        QVERIFY(bus.registerService(service));
        Fixture fixture;
        QVERIFY(bus.registerVirtualObject(root, &fixture, QDBusConnection::SubPath));

        NetworkSnapshot snapshot;
        QVector<NetworkOperationResult> operations;
        NetworkManagerBackend backend;
        QString error;
        QVERIFY2(backend.start({[&](NetworkSnapshot value) { snapshot = std::move(value); },
                                [&](QString value) { error = std::move(value); },
                                [&](NetworkOperationResult result) { operations.append(std::move(result)); }},
                               &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(snapshot.connected && snapshot.dnsEditable && snapshot.wifiNetworks.size() == 1, 5000);
        QCOMPARE(snapshot.connectionType, NetworkConnectionType::Wired);
        QCOMPARE(snapshot.ipv4Addresses, QStringList{QStringLiteral("192.0.2.10/24")});
        QCOMPARE(snapshot.ipv4Gateway, QStringLiteral("192.0.2.1"));
        QCOMPARE(snapshot.wifiNetworks.constFirst().ssid, QStringLiteral("Fixture Wi-Fi"));
        QCOMPARE(snapshot.wifiNetworks.constFirst().strength, 77);
        QCOMPARE(snapshot.linkSpeedMbps, 1000u);

        const int initialReads = fixture.profileReads;
        fixture.unstableReads = 1;
        QVERIFY2(backend.applyDns(NetworkDnsMode::Custom, {QStringLiteral("1.1.1.1")}, 91, &error), qPrintable(error));
        QVERIFY(!backend.applyDns(NetworkDnsMode::Custom, {QStringLiteral("1.1.1.1")}, 999, &error));
        QTRY_VERIFY_WITH_TIMEOUT(!operations.isEmpty(), 5000);
        QCOMPARE(operations.constLast().requestId, quint64(91));
        QCOMPARE(operations.constLast().dnsOutcome, NetworkDnsOutcome::Applied);
        QCOMPARE(fixture.writes, 1);
        QCOMPARE(fixture.reapplies, 1);
        QVERIFY(fixture.preserved);
        QVERIFY(fixture.profileReads >= initialReads + 2);
        QTRY_VERIFY_WITH_TIMEOUT(snapshot.dnsEditable, 5000);
        fixture.unstableReads = 3;
        QVERIFY2(backend.applyDns(NetworkDnsMode::Custom, {QStringLiteral("9.9.9.9")}, 93, &error), qPrintable(error));
        QTRY_COMPARE_WITH_TIMEOUT(operations.size(), 2, 5000);
        QCOMPARE(operations.constLast().dnsOutcome, NetworkDnsOutcome::Conflict);
        QCOMPARE(fixture.writes, 1);

        fixture.ambiguousWrite = true;
        QVERIFY2(backend.applyDns(NetworkDnsMode::Custom, {QStringLiteral("1.1.1.1")}, 94, &error), qPrintable(error));
        QTRY_COMPARE_WITH_TIMEOUT(operations.size(), 3, 5000);
        QCOMPARE(operations.constLast().dnsOutcome, NetworkDnsOutcome::Applied);
        QCOMPARE(fixture.writes, 2);
        QCOMPARE(fixture.reapplies, 2);
        QTRY_VERIFY_WITH_TIMEOUT(snapshot.dnsEditable, 5000);

        fixture.rejectReapply = true;
        QVERIFY2(backend.applyDns(NetworkDnsMode::Custom, {QStringLiteral("1.1.1.1")}, 95, &error), qPrintable(error));
        QTRY_COMPARE_WITH_TIMEOUT(operations.size(), 4, 5000);
        QCOMPARE(operations.constLast().dnsOutcome, NetworkDnsOutcome::SavedNeedsReconnect);
        QCOMPARE(fixture.writes, 3);
        QCOMPARE(fixture.reapplies, 2);
        QVERIFY(fixture.preserved);

        QVERIFY(backend.setWifiEnabled(false, 92));
        QTRY_VERIFY_WITH_TIMEOUT(operations.size() >= 5, 5000);
        QCOMPARE(operations.constLast().requestId, quint64(92));
        QVERIFY(operations.constLast().success);
        QCOMPARE(fixture.toggles, 1);
        QTRY_VERIFY_WITH_TIMEOUT(!snapshot.wifiEnabled, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(snapshot.wifiAvailable, 5000);
        QVERIFY(backend.requestWifiScan());
        QTRY_COMPARE_WITH_TIMEOUT(fixture.scans, 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!snapshot.wifiScanning, 5000);
        QVERIFY(bus.unregisterService(service));
        QTRY_VERIFY_WITH_TIMEOUT(!snapshot.daemonAvailable, 5000);
        QVERIFY(bus.registerService(service));
        QTRY_VERIFY_WITH_TIMEOUT(snapshot.connected && snapshot.dnsEditable, 5000);
        QCOMPARE(snapshot.configuredIpv4DnsServers, QStringList{QStringLiteral("1.1.1.1")});
        backend.stop();
        bus.unregisterObject(root);
        bus.unregisterService(service);
        QDBusConnection::disconnectFromBus(QStringLiteral("network-fixture"));
    }
};
QTEST_GUILESS_MAIN(NetworkBusIntegrationTest)
#include "NetworkBusIntegrationTest.moc"
