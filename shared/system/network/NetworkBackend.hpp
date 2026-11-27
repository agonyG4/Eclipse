#pragma once

#include "system/SystemServiceState.hpp"
#include "system/network/WifiNetworkModel.hpp"
#include "system/network/NetworkDns.hpp"

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace Astrea::System {

struct NetworkSnapshot {
    bool daemonAvailable = false;
    bool wifiAvailable = false;
    bool wifiHardwareEnabled = false;
    bool wifiEnabled = false;
    bool wifiPending = false;
    bool wifiScanning = false;
    NetworkConnectionType connectionType = NetworkConnectionType::None;
    bool connected = false;
    QString connectionName;
    QString interfaceName;
    QString hardwareAddress;
    quint32 mtu = 0;
    bool linkCarrier = false;
    quint32 linkSpeedMbps = 0;
    QStringList ipv4Addresses;
    QString ipv4Gateway;
    QStringList ipv6Addresses;
    QString ipv6Gateway;
    QStringList activeIpv4DnsServers;
    QStringList activeIpv6DnsServers;
    NetworkDnsMode dnsMode = NetworkDnsMode::Advanced;
    QStringList configuredIpv4DnsServers;
    QStringList configuredIpv6DnsServers;
    bool dnsEditable = false;
    QString activeConnectionPath;
    QString profilePath;
    QString devicePath;
    quint64 downloadBytesPerSecond = 0;
    quint64 uploadBytesPerSecond = 0;
    QVector<WifiNetwork> wifiNetworks;
};

enum class NetworkOperationKind {
    WifiEnabled,
    DnsConfiguration,
};

struct NetworkOperationResult {
    NetworkOperationKind kind = NetworkOperationKind::WifiEnabled;
    quint64 requestId = 0;
    bool success = false;
    QString error;
    NetworkDnsOutcome dnsOutcome = NetworkDnsOutcome::Failed;
    bool dnsAuthorityCurrent = true;
};

class NetworkBackend {
public:
    struct Callbacks {
        std::function<void(NetworkSnapshot)> snapshotChanged;
        std::function<void(QString)> errorChanged;
        std::function<void(NetworkOperationResult)> operationFinished;
        // High-frequency statistics are independent of connection and DNS state.
        std::function<void(quint64, quint64)> trafficChanged;
    };

    virtual ~NetworkBackend() = default;
    virtual bool start(const Callbacks &callbacks, QString *errorOut) = 0;
    virtual void stop() = 0;
    virtual bool setWifiEnabled(bool enabled, quint64 requestId) = 0;
    virtual bool requestWifiScan() = 0;
    virtual bool applyDns(NetworkDnsMode mode, const QStringList &servers,
                          quint64 requestId, QString *errorOut) = 0;
};

} // namespace Astrea::System

Q_DECLARE_METATYPE(Astrea::System::NetworkSnapshot)
