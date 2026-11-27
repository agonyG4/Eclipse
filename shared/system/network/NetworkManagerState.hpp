#pragma once

#include "system/network/NetworkBackend.hpp"

#include <QMap>
#include <QSet>
#include <QVariantMap>
#include <memory>

namespace Astrea::System {

struct NetworkDeviceState {
    QString objectPath;
    QVariantMap deviceProperties;
    QVariantMap wirelessProperties;
    QVariantMap wiredProperties;
    bool wirelessInterfacePresent = false;
    bool wiredInterfacePresent = false;
};

struct NetworkAccessPointState {
    QString objectPath;
    QVariantMap properties;
};

struct PrimaryIpConfigState {
    QString objectPath;
    QVariantMap properties;
};

struct PrimaryConnectionProfileState {
    QString objectPath;
    NetworkConnectionSettings settings;
    quint64 versionId = 0;
    bool available = false;
};

class NetworkManagerState final {
public:
    void reset();
    void setManagerProperties(QVariantMap properties);
    void updateManagerProperties(const QVariantMap &changed, const QStringList &invalidated);
    void upsertDevice(const QString &path, QVariantMap properties);
    void setWirelessProperties(const QString &path, QVariantMap properties);
    bool applyWiredPropertiesReply(const QString &activeConnectionPath, quint64 primaryEpoch,
                                   const QString &devicePath, QVariantMap properties);
    void updateDeviceProperties(const QString &path, const QString &interfaceName,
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

    const QMap<QString, NetworkDeviceState> &devices() const { return m_devices; }
    const QMap<QString, NetworkAccessPointState> &accessPoints() const { return m_accessPoints; }
    const QString &primaryPath() const { return m_primaryPath; }
    quint64 primaryEpoch() const { return m_primaryEpoch; }
    QString primaryDevicePath() const { return physicalDeviceForPrimary(); }
    const PrimaryIpConfigState &primaryIpv4Config() const { return m_primaryIpv4Config; }
    const PrimaryIpConfigState &primaryIpv6Config() const { return m_primaryIpv6Config; }
    const PrimaryConnectionProfileState &primaryProfile() const { return m_primaryProfile; }
    QString primaryProfilePath() const;
    QString selectedWifiDevicePath() const;
    QString activeAccessPointPath() const;
    NetworkSnapshot snapshot() const;

private:
    static void applyProperties(QVariantMap &target, const QVariantMap &changed,
                                const QStringList &invalidated);
    void synchronizePrimaryIpConfigPaths();
    void clearPrimaryRuntimeDetails();
    QString physicalDeviceForPrimary() const;
    static QString objectPath(const QVariant &value);
    static QVector<QString> objectPaths(const QVariant &value);

    QVariantMap m_managerProperties;
    QMap<QString, NetworkDeviceState> m_devices;
    QMap<QString, NetworkAccessPointState> m_accessPoints;
    QString m_primaryPath;
    QVariantMap m_primaryProperties;
    PrimaryIpConfigState m_primaryIpv4Config;
    PrimaryIpConfigState m_primaryIpv6Config;
    PrimaryConnectionProfileState m_primaryProfile;
    quint64 m_primaryEpoch = 0;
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
