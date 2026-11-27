#pragma once

#include "system/network/NetworkBackend.hpp"

#include <QMap>
#include <QSet>
#include <QVariantMap>
#include <memory>

namespace Astrea::System {
namespace RustProjection { struct PropertyEffects; }
namespace RustNetwork { struct ScanEffects; }

struct PrimaryConnectionProfileState {
    QString objectPath;
    NetworkConnectionSettings settings;
    quint64 versionId = 0;
    bool available = false;
};

class NetworkManagerState final {
public:
    NetworkManagerState();
    ~NetworkManagerState();
    void reset();
    void setManagerProperties(QVariantMap properties);
    void updateManagerProperties(const QVariantMap &changed, const QStringList &invalidated);
    void upsertDevice(const QString &path, QVariantMap properties);
    void setWirelessProperties(const QString &path, QVariantMap properties);
    bool applyWiredPropertiesReply(const QString &activeConnectionPath, quint64 primaryEpoch,
                                   const QString &devicePath, QVariantMap properties);
    void updateDeviceProperties(const QString &path, const QString &interfaceName,
                                const QVariantMap &changed, const QStringList &invalidated);
    RustProjection::PropertyEffects propertiesChanged(const QString &path, const QString &interfaceName,
                                                        const QVariantMap &changed, const QStringList &invalidated);
    void removeDevice(const QString &path);
    void upsertAccessPoint(const QString &path, QVariantMap properties);
    void clearAccessPoints();
    void updateAccessPoint(const QString &path, const QVariantMap &changed,
                           const QStringList &invalidated);
    void removeAccessPoint(const QString &path);
    void setPrimaryProperties(const QString &path, QVariantMap properties);
    quint64 beginPrimaryRequest(const QString &path);
    bool applyPrimaryReply(const QString &path, quint64 epoch, QVariantMap properties);
    void updatePrimaryProperties(const QVariantMap &changed, const QStringList &invalidated);
    bool applyPrimaryIpConfigReply(const QString &activeConnectionPath, quint64 primaryEpoch,
                                   const QString &configPath, bool ipv4,
                                   QVariantMap properties);
    bool updatePrimaryIpConfigProperties(const QString &configPath,
                                         const QString &interfaceName,
                                         const QVariantMap &changed,
                                         const QStringList &invalidated);
    bool applyPrimaryProfileReply(const QString &activeConnectionPath, quint64 primaryEpoch,
                                  const QString &profilePath,
                                  NetworkConnectionSettings settings, quint64 versionId);
    void invalidatePrimaryProfile();
    void clearPrimaryProfile();
    void clearPrimary();

    quint32 deviceType(const QString &path) const;
    qint64 lastScan(const QString &path) const;
    QStringList accessPointPaths() const;
    QString primaryPath() const;
    quint64 primaryEpoch() const;
    QString primaryDevicePath() const;
    QString primaryIpConfigPath(bool ipv4) const;
    PrimaryConnectionProfileState primaryProfile() const;
    QString primaryProfilePath() const;
    QString selectedWifiDevicePath() const;
    QString activeAccessPointPath() const;
    NetworkSnapshot snapshot() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

class NetworkTrafficSampler final {
public:
    NetworkTrafficSampler();
    ~NetworkTrafficSampler();
    void reset();
    bool sample(const QString &interfaceName, quint64 &download, quint64 &upload);
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

class NetworkWirelessRefreshState final {
public:
    NetworkWirelessRefreshState();
    ~NetworkWirelessRefreshState();
    void begin(quint64 daemonGeneration, quint64 refreshGeneration,
               const QStringList &devicePaths);
    bool acceptReply(quint64 daemonGeneration, quint64 refreshGeneration,
                     const QString &devicePath);
    bool complete() const { return remaining() == 0; }
    int remaining() const;
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

enum class NetworkScanPhase {
    Idle,
    RequestPending,
    WaitingForLastScan,
    Cooldown,
};

class NetworkScanState final {
public:
    NetworkScanState();
    ~NetworkScanState();
    RustNetwork::ScanEffects scheduleRequest(quint64 generation, const QString &device, qint64 lastScan,
                                              qint64 nowMs, quint64 requestId);
    RustNetwork::ScanEffects completeRequest(quint64 generation, const QString &device, quint64 requestId,
                                              bool success, qint64 nowMs, qint64 lastScan);
    RustNetwork::ScanEffects timerElapsed(qint64 nowMs);
    RustNetwork::ScanEffects observeScan(quint64 generation, const QString &device, qint64 lastScan, qint64 nowMs);
    bool request(quint64 generation, const QString &devicePath, qint64 lastScan,
                 qint64 nowMs, quint64 requestId);
    bool requestFinished(quint64 generation, const QString &devicePath,
                         quint64 requestId, bool success, qint64 nowMs);
    bool lastScanAdvanced(quint64 generation, const QString &devicePath, qint64 lastScan,
                          qint64 nowMs);
    bool cooldownExpired(qint64 nowMs);
    void timeout(qint64 nowMs);
    void invalidate();

    NetworkScanPhase phase() const;
    bool active() const;
    bool queuedDemand() const;
    quint64 generation() const;
    const QString &devicePath() const;
    quint64 requestId() const;
    qint64 baselineLastScan() const;
    qint64 cooldownUntilMs() const;
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Astrea::System
