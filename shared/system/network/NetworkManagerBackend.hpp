#pragma once

#include "system/network/NetworkBackend.hpp"
#include "system/network/NetworkManagerState.hpp"

#include <QDBusObjectPath>
#include <QMap>
#include <QObject>
#include <QElapsedTimer>
#include <functional>
#include <QSet>
#include <QVector>

class QTimer;

namespace Astrea::System {

class NetworkBusTransport;
struct NetworkManagerBackendTestAccess;

class NetworkManagerBackend final : public QObject, public NetworkBackend {
    Q_OBJECT

public:
    explicit NetworkManagerBackend(QObject *parent = nullptr);
    ~NetworkManagerBackend() override;

    bool start(const Callbacks &callbacks, QString *errorOut) override;
    void stop() override;
    bool setWifiEnabled(bool enabled, quint64 requestId) override;
    bool requestWifiScan() override;
    bool applyDns(NetworkDnsMode mode, const QStringList &servers,
                  quint64 requestId, QString *errorOut) override;

private slots:
    void managerPropertiesChanged(const QString &interfaceName,
                                  const QVariantMap &changed,
                                  const QStringList &invalidated);
    void deviceAdded();
    void deviceRemoved(const QString &path);

private:
    void probe();
    void refreshDevices();
    void refreshActiveConnection(const QString &objectPath);
    void refreshPrimaryRuntimeDetails(bool refreshWired = true, bool refreshIpv4 = true,
                                     bool refreshIpv6 = true);
    void refreshWiredProperties(const QString &devicePath);
    void refreshPrimaryIpConfig(bool ipv4);
    void refreshPrimaryConnectionProfile();
    void readCoherentDnsProfile(quint64 daemonGeneration, quint64 refreshGeneration,
                                quint64 primaryEpoch, quint64 profileRequestId,
                                const QString &activeConnectionPath,
                                const QString &profilePath,
                                std::function<void(bool, NetworkConnectionSettings, quint64)> completion,
                                bool requirePrimaryIdentity = true);
    void beginDnsOperation(NetworkDnsMode mode, const QStringList &servers,
                           quint64 requestId);
    bool dnsRequestCurrent(quint64 daemonGeneration, quint64 requestId) const;
    bool dnsIdentityCurrent(quint64 daemonGeneration, quint64 refreshGeneration,
                            quint64 primaryEpoch, quint64 requestId,
                            const QString &activeConnectionPath, const QString &profilePath,
                            const QString &devicePath) const;
    void finishDnsOperation(quint64 daemonGeneration, quint64 requestId,
                            NetworkDnsOutcome outcome, const QString &error = {},
                            bool dnsAuthorityCurrent = true);
    NetworkDnsAuthorityLossResult takeDnsAuthorityLossResult(quint64 &requestId);
    void refreshAccessPoints();
    void refreshAccessPoint(const QString &objectPath);
    void publishUnavailable();
    void publishFromProperties(const QVariantMap &properties);
    void updateTrackedPaths();
    void propertiesChanged(const QString &path, const QString &interfaceName,
                           const QVariantMap &changed, const QStringList &invalidated);
    void finishDeviceReconciliation(quint64 generation);
    bool reconcileSelectedWifiDevice();
    void publishReconciledSnapshot();
    void sampleTraffic();
    void applyScanEffects(const RustNetwork::ScanEffects &effects);

    friend struct NetworkManagerBackendTestAccess;

    Callbacks m_callbacks;
    NetworkBusTransport *m_bus = nullptr;
    QVariantMap m_managerProperties;
    QStringList m_devicePaths;
    NetworkManagerState m_state;
    NetworkScanState m_scanState;
    quint64 m_generation = 0;
    quint64 m_scanOperationId = 0;
    quint64 m_refreshGeneration = 0;
    QString m_wifiDevicePath;
    bool m_running = false;
    QTimer *m_scanCooldownTimer = nullptr;
    QElapsedTimer m_scanClock;
    QTimer *m_trafficTimer = nullptr;
    NetworkSnapshot m_snapshot;
    NetworkTrafficSampler m_trafficSampler;
    QString m_activeConnectionPath;
    quint64 m_primaryEpoch = 0;
    quint64 m_wiredPropertiesRequestId = 0;
    quint64 m_ipv4ConfigRequestId = 0;
    quint64 m_ipv6ConfigRequestId = 0;
    quint64 m_profileRequestId = 0;
    quint64 m_dnsRequestId = 0;
    NetworkDnsTransactionPhase m_dnsTransactionPhase = NetworkDnsTransactionPhase::Idle;
    quint64 m_accessPointRefreshGeneration = 0;
};

} // namespace Astrea::System
