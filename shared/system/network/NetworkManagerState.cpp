#include "system/network/NetworkManagerState.hpp"
#include <astrea_system_backend/src/network_state.cxx.h>
#include <astrea_system_backend/src/network_projection.cxx.h>

#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QHostAddress>
#include <QSet>

#include <algorithm>
#include <tuple>

namespace Astrea::System {

namespace {

QVariant unwrapDbusVariant(QVariant value)
{
    while (value.metaType() == QMetaType::fromType<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value;
}

QVector<QVariantMap> decodeDictionaryArray(const QVariant &value)
{
    QVector<QVariantMap> result;
    const QVariant unwrapped = unwrapDbusVariant(value);
    if (unwrapped.metaType() == QMetaType::fromType<QVariantList>()) {
        for (const QVariant &entry : unwrapped.toList()) {
            const QVariant item = unwrapDbusVariant(entry);
            if (item.metaType() == QMetaType::fromType<QVariantMap>())
                result.append(item.toMap());
        }
        return result;
    }
    if (unwrapped.metaType() != QMetaType::fromType<QDBusArgument>())
        return result;

    QDBusArgument argument = unwrapped.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::ArrayType)
        return result;
    argument.beginArray();
    while (!argument.atEnd()) {
        if (argument.currentType() != QDBusArgument::MapType) {
            QVariant ignored;
            argument >> ignored;
            continue;
        }
        QVariantMap entry;
        argument >> entry;
        result.append(std::move(entry));
    }
    argument.endArray();
    return result;
}

QStringList projectAddresses(const QVariant &value, QAbstractSocket::NetworkLayerProtocol family)
{
    QStringList result;
    QSet<QString> seen;
    const int maxPrefix = family == QAbstractSocket::IPv4Protocol ? 32 : 128;
    for (const QVariantMap &entry : decodeDictionaryArray(value)) {
        const QString rawAddress = unwrapDbusVariant(entry.value(QStringLiteral("address")))
                                       .toString();
        bool prefixOk = false;
        const uint prefix = unwrapDbusVariant(entry.value(QStringLiteral("prefix")))
                                .toUInt(&prefixOk);
        QHostAddress address;
        if (!prefixOk || prefix > static_cast<uint>(maxPrefix)
            || !address.setAddress(rawAddress) || address.protocol() != family)
            continue;
        const QString projected = QStringLiteral("%1/%2").arg(address.toString()).arg(prefix);
        if (seen.contains(projected))
            continue;
        seen.insert(projected);
        result.append(projected);
    }
    return result;
}

QString projectGateway(const QVariant &value, QAbstractSocket::NetworkLayerProtocol family)
{
    const QString rawAddress = unwrapDbusVariant(value).toString();
    if (rawAddress.isEmpty())
        return {};
    QHostAddress address;
    return address.setAddress(rawAddress) && address.protocol() == family
        ? address.toString() : QString();
}

QStringList projectDnsServers(const QVariant &value,
                              QAbstractSocket::NetworkLayerProtocol family)
{
    QStringList result;
    QSet<QString> seen;
    for (const QVariantMap &entry : decodeDictionaryArray(value)) {
        const QString raw = unwrapDbusVariant(entry.value(QStringLiteral("address"))).toString();
        QHostAddress address;
        if (raw.isEmpty() || !address.setAddress(raw) || address.protocol() != family)
            continue;
        const QString canonical = address.toString();
        if (seen.contains(canonical))
            continue;
        seen.insert(canonical);
        result.append(canonical);
    }
    return result;
}

QString objectPath(const QVariant &value)
{
    const QVariant item = unwrapDbusVariant(value);
    if (item.canConvert<QDBusObjectPath>())
        return item.value<QDBusObjectPath>().path();
    return item.toString();
}

QStringList objectPaths(const QVariant &value)
{
    const QVariant item = unwrapDbusVariant(value);
    QStringList result;
    if (item.canConvert<QDBusArgument>()) {
        QDBusArgument argument = item.value<QDBusArgument>();
        if (argument.currentType() != QDBusArgument::ArrayType)
            return result;
        argument.beginArray();
        while (!argument.atEnd()) {
            QDBusObjectPath path;
            argument >> path;
            result.append(path.path());
        }
        argument.endArray();
    } else if (item.metaType() == QMetaType::fromType<QStringList>()) {
        return item.toStringList();
    } else {
        for (const QVariant &entry : item.toList())
            result.append(objectPath(entry));
    }
    return result;
}

// Normalize Qt D-Bus wrappers at the ABI boundary. Rust owns the resulting state.
QVariantMap normalizeProperties(QVariantMap properties)
{
    for (const QString &key : {QStringLiteral("Connection"), QStringLiteral("Ip4Config"),
                               QStringLiteral("Ip6Config"), QStringLiteral("ActiveAccessPoint")}) {
        if (properties.contains(key))
            properties.insert(key, objectPath(properties.value(key)));
    }
    if (properties.contains(QStringLiteral("Devices")))
        properties.insert(QStringLiteral("Devices"), objectPaths(properties.value(QStringLiteral("Devices"))));
    if (properties.contains(QStringLiteral("Ssid")))
        properties.insert(QStringLiteral("Ssid"), QString::fromUtf8(properties.value(QStringLiteral("Ssid")).toByteArray()));
    return properties;
}

QVariantMap normalizeIp(QVariantMap properties, bool ipv4)
{
    const auto family = ipv4 ? QAbstractSocket::IPv4Protocol : QAbstractSocket::IPv6Protocol;
    const auto addresses = QStringLiteral("AddressData");
    const auto gateway = QStringLiteral("Gateway");
    const auto dns = QStringLiteral("NameserverData");
    if (properties.contains(addresses))
        properties.insert(addresses, projectAddresses(properties.value(addresses), family));
    if (properties.contains(gateway))
        properties.insert(gateway, projectGateway(properties.value(gateway), family));
    if (properties.contains(dns))
        properties.insert(dns, projectDnsServers(properties.value(dns), family));
    return properties;
}

} // namespace

struct NetworkManagerState::Impl {
    rust::Box<RustProjection::State> state = RustProjection::new_state();
    NetworkConnectionSettings profileSettings;
};

NetworkManagerState::NetworkManagerState() : m_impl(std::make_unique<Impl>()) {}
NetworkManagerState::~NetworkManagerState() = default;

void NetworkManagerState::reset()
{
    m_impl->state->reset();
    m_impl->profileSettings = {};
}

void NetworkManagerState::setManagerProperties(QVariantMap properties)
{
    m_impl->state->set_manager(normalizeProperties(std::move(properties)));
}
void NetworkManagerState::updateManagerProperties(const QVariantMap &changed, const QStringList &invalidated)
{
    Q_UNUSED(invalidated)
    m_impl->state->update_manager(normalizeProperties(changed));
}
void NetworkManagerState::upsertDevice(const QString &path, QVariantMap properties)
{
    m_impl->state->upsert_device(path, normalizeProperties(std::move(properties)));
}
void NetworkManagerState::setWirelessProperties(const QString &path, QVariantMap properties)
{
    m_impl->state->set_wireless(path, normalizeProperties(std::move(properties)));
}
bool NetworkManagerState::applyWiredPropertiesReply(const QString &active, quint64 epoch,
                                                    const QString &path, QVariantMap properties)
{
    return m_impl->state->apply_wired(active, epoch, path, normalizeProperties(std::move(properties)));
}
void NetworkManagerState::updateDeviceProperties(const QString &path, const QString &interfaceName,
                                                 const QVariantMap &changed, const QStringList &invalidated)
{
    m_impl->state->update_device(path, interfaceName, normalizeProperties(changed), invalidated);
}
RustProjection::PropertyEffects NetworkManagerState::propertiesChanged(
    const QString &path, const QString &interfaceName,
    const QVariantMap &changed, const QStringList &invalidated)
{
    const bool ipv4 = interfaceName == QLatin1String("org.freedesktop.NetworkManager.IP4Config");
    const bool ipv6 = interfaceName == QLatin1String("org.freedesktop.NetworkManager.IP6Config");
    auto effects = m_impl->state->properties_changed(path, interfaceName,
        ipv4 || ipv6 ? normalizeIp(changed, ipv4) : normalizeProperties(changed), invalidated);
    if (!m_impl->state->profile_available())
        m_impl->profileSettings = {};
    return effects;
}
void NetworkManagerState::removeDevice(const QString &path) { m_impl->state->remove_device(path); }
void NetworkManagerState::upsertAccessPoint(const QString &path, QVariantMap properties)
{
    m_impl->state->upsert_ap(path, normalizeProperties(std::move(properties)));
}
void NetworkManagerState::clearAccessPoints() { m_impl->state->clear_aps(); }
void NetworkManagerState::updateAccessPoint(const QString &path, const QVariantMap &changed,
                                            const QStringList &invalidated)
{
    Q_UNUSED(invalidated)
    m_impl->state->update_ap(path, normalizeProperties(changed));
}
void NetworkManagerState::removeAccessPoint(const QString &path) { m_impl->state->remove_ap(path); }
void NetworkManagerState::setPrimaryProperties(const QString &path, QVariantMap properties)
{
    const auto epoch = beginPrimaryRequest(path);
    applyPrimaryReply(path, epoch, std::move(properties));
}
quint64 NetworkManagerState::beginPrimaryRequest(const QString &path)
{
    m_impl->profileSettings = {};
    return m_impl->state->begin_primary(path);
}
bool NetworkManagerState::applyPrimaryReply(const QString &path, quint64 epoch, QVariantMap properties)
{
    if (!m_impl->state->apply_primary(path, epoch, normalizeProperties(std::move(properties))))
        return false;
    if (!m_impl->state->profile_available())
        m_impl->profileSettings = {};
    return true;
}
void NetworkManagerState::updatePrimaryProperties(const QVariantMap &changed, const QStringList &invalidated)
{
    m_impl->state->update_primary(normalizeProperties(changed), invalidated);
    if (!m_impl->state->profile_available())
        m_impl->profileSettings = {};
}
bool NetworkManagerState::applyPrimaryIpConfigReply(const QString &active, quint64 epoch,
                                                    const QString &path, bool ipv4, QVariantMap properties)
{
    return m_impl->state->apply_ip(active, epoch, path, ipv4, normalizeIp(std::move(properties), ipv4));
}
bool NetworkManagerState::updatePrimaryIpConfigProperties(const QString &path, const QString &interfaceName,
                                                          const QVariantMap &changed, const QStringList &invalidated)
{
    return m_impl->state->update_ip(path, interfaceName,
        normalizeIp(changed, interfaceName == QLatin1String("org.freedesktop.NetworkManager.IP4Config")), invalidated);
}
bool NetworkManagerState::applyPrimaryProfileReply(const QString &active, quint64 epoch,
                                                   const QString &path, NetworkConnectionSettings settings,
                                                   quint64 versionId)
{
    const auto dns = projectDns(settings);
    RustProjection::Profile profile{true, versionId, static_cast<int>(dns.mode),
        dns.configuredIpv4DnsServers, dns.configuredIpv6DnsServers, dns.dnsEditable};
    if (!m_impl->state->apply_profile(active, epoch, path, std::move(profile)))
        return false;
    m_impl->profileSettings = std::move(settings);
    return true;
}
void NetworkManagerState::invalidatePrimaryProfile()
{
    m_impl->state->invalidate_profile();
    m_impl->profileSettings = {};
}
void NetworkManagerState::clearPrimaryProfile()
{
    m_impl->state->clear_profile();
    m_impl->profileSettings = {};
}
void NetworkManagerState::clearPrimary()
{
    m_impl->state->clear_primary();
    m_impl->profileSettings = {};
}
quint32 NetworkManagerState::deviceType(const QString &path) const { return m_impl->state->device_type(path); }
qint64 NetworkManagerState::lastScan(const QString &path) const { return m_impl->state->last_scan(path); }
QStringList NetworkManagerState::accessPointPaths() const { return m_impl->state->ap_paths(); }
QString NetworkManagerState::primaryPath() const { return m_impl->state->primary_path(); }
quint64 NetworkManagerState::primaryEpoch() const { return m_impl->state->primary_epoch(); }
QString NetworkManagerState::primaryDevicePath() const { return m_impl->state->primary_device(); }
QString NetworkManagerState::primaryIpConfigPath(bool ipv4) const { return m_impl->state->primary_ip_path(ipv4); }
QString NetworkManagerState::primaryProfilePath() const { return m_impl->state->primary_profile_path(); }
QString NetworkManagerState::selectedWifiDevicePath() const { return m_impl->state->selected_wifi(); }
QString NetworkManagerState::activeAccessPointPath() const { return m_impl->state->active_ap(); }
PrimaryConnectionProfileState NetworkManagerState::primaryProfile() const
{
    return {m_impl->state->profile_path(), m_impl->profileSettings,
            m_impl->state->profile_version(), m_impl->state->profile_available()};
}
NetworkSnapshot NetworkManagerState::snapshot() const
{
    auto value = m_impl->state->snapshot();
    NetworkSnapshot result;
    result.daemonAvailable = true;
    result.wifiAvailable = value.wifi_available;
    result.wifiHardwareEnabled = value.wifi_hardware_enabled;
    result.wifiEnabled = value.wifi_enabled;
    result.connectionType = static_cast<NetworkConnectionType>(value.connection_type);
    result.connected = value.connected;
    result.connectionName = std::move(value.name);
    result.interfaceName = std::move(value.interface_name);
    result.hardwareAddress = std::move(value.hardware_address);
    result.mtu = value.mtu;
    result.linkCarrier = value.carrier;
    result.linkSpeedMbps = value.speed;
    result.ipv4Addresses = std::move(value.ipv4_addresses);
    result.ipv4Gateway = std::move(value.ipv4_gateway);
    result.ipv6Addresses = std::move(value.ipv6_addresses);
    result.ipv6Gateway = std::move(value.ipv6_gateway);
    result.activeIpv4DnsServers = std::move(value.ipv4_dns);
    result.activeIpv6DnsServers = std::move(value.ipv6_dns);
    result.dnsMode = static_cast<NetworkDnsMode>(value.dns_mode);
    result.configuredIpv4DnsServers = std::move(value.configured_ipv4_dns);
    result.configuredIpv6DnsServers = std::move(value.configured_ipv6_dns);
    result.dnsEditable = value.dns_editable;
    result.activeConnectionPath = std::move(value.active_path);
    result.profilePath = std::move(value.profile_path);
    result.devicePath = std::move(value.device_path);
    result.wifiNetworks.reserve(static_cast<qsizetype>(value.wifi_networks.size()));
    for (auto &wifi : value.wifi_networks)
        result.wifiNetworks.append(WifiNetwork{std::move(wifi.ssid), wifi.strength, wifi.active,
            wifi.secured, wifi.frequency, std::move(wifi.bssid), std::move(wifi.path)});
    return result;
}

struct NetworkTrafficSampler::Impl {
    rust::Box<RustProjection::TrafficSampler> sampler = RustProjection::new_traffic_sampler();
};
NetworkTrafficSampler::NetworkTrafficSampler() : m_impl(std::make_unique<Impl>()) {}
NetworkTrafficSampler::~NetworkTrafficSampler() = default;
void NetworkTrafficSampler::reset() { m_impl->sampler->reset(); }
bool NetworkTrafficSampler::sample(const QString &interfaceName, quint64 &download, quint64 &upload)
{
    const auto result = m_impl->sampler->sample(interfaceName);
    if (!result.valid)
        return false;
    download = result.download;
    upload = result.upload;
    return true;
}

// Qt-facing interfaces remain stable; Rust owns the request lifecycle.
struct NetworkWirelessRefreshState::Impl {
    rust::Box<RustNetwork::WirelessRefreshState> state = RustNetwork::new_wireless_refresh_state();
};

NetworkWirelessRefreshState::NetworkWirelessRefreshState() : m_impl(std::make_unique<Impl>()) {}
NetworkWirelessRefreshState::~NetworkWirelessRefreshState() = default;

void NetworkWirelessRefreshState::begin(quint64 daemonGeneration, quint64 refreshGeneration,
                                         const QStringList &devicePaths)
{
    m_impl->state->begin(daemonGeneration, refreshGeneration, devicePaths);
}

bool NetworkWirelessRefreshState::acceptReply(quint64 daemonGeneration, quint64 refreshGeneration,
                                               const QString &devicePath)
{
    return m_impl->state->accept_reply(daemonGeneration, refreshGeneration, devicePath);
}

int NetworkWirelessRefreshState::remaining() const { return m_impl->state->remaining(); }

struct NetworkScanState::Impl {
    rust::Box<RustNetwork::ScanState> state = RustNetwork::new_scan_state();
};

NetworkScanState::NetworkScanState() : m_impl(std::make_unique<Impl>()) {}
NetworkScanState::~NetworkScanState() = default;

RustNetwork::ScanEffects NetworkScanState::scheduleRequest(
    quint64 generation, const QString &device, qint64 lastScan, qint64 nowMs, quint64 requestId)
{
    return m_impl->state->schedule_request(generation, device, lastScan, nowMs, requestId);
}

RustNetwork::ScanEffects NetworkScanState::completeRequest(
    quint64 generation, const QString &device, quint64 requestId, bool success, qint64 nowMs, qint64 lastScan)
{
    return m_impl->state->complete_request(generation, device, requestId, success, nowMs, lastScan);
}

RustNetwork::ScanEffects NetworkScanState::timerElapsed(qint64 nowMs)
{
    return m_impl->state->timer_elapsed(nowMs);
}

RustNetwork::ScanEffects NetworkScanState::observeScan(
    quint64 generation, const QString &device, qint64 lastScan, qint64 nowMs)
{
    return m_impl->state->observe_scan(generation, device, lastScan, nowMs);
}

bool NetworkScanState::request(quint64 generation, const QString &devicePath, qint64 lastScan,
                               qint64 nowMs, quint64 requestId)
{
    Q_UNUSED(nowMs)
    return m_impl->state->request(generation, devicePath, lastScan, requestId);
}

bool NetworkScanState::requestFinished(quint64 generation, const QString &devicePath,
                                       quint64 requestId, bool success, qint64 nowMs)
{
    return m_impl->state->request_finished(generation, devicePath, requestId, success, nowMs);
}

bool NetworkScanState::lastScanAdvanced(quint64 generation, const QString &devicePath,
                                        qint64 lastScan, qint64 nowMs)
{
    return m_impl->state->last_scan_advanced(generation, devicePath, lastScan, nowMs);
}

bool NetworkScanState::cooldownExpired(qint64 nowMs) { return m_impl->state->cooldown_expired(nowMs); }
void NetworkScanState::timeout(qint64 nowMs) { m_impl->state->timeout(nowMs); }
void NetworkScanState::invalidate() { m_impl->state->invalidate(); }

NetworkScanPhase NetworkScanState::phase() const
{
    switch (m_impl->state->phase()) {
    case RustNetwork::ScanPhase::Idle: return NetworkScanPhase::Idle;
    case RustNetwork::ScanPhase::RequestPending: return NetworkScanPhase::RequestPending;
    case RustNetwork::ScanPhase::WaitingForLastScan: return NetworkScanPhase::WaitingForLastScan;
    case RustNetwork::ScanPhase::Cooldown: return NetworkScanPhase::Cooldown;
    }
    Q_UNREACHABLE();
}

bool NetworkScanState::active() const { return m_impl->state->active(); }
bool NetworkScanState::queuedDemand() const { return m_impl->state->queued_demand(); }
quint64 NetworkScanState::generation() const { return m_impl->state->generation(); }
const QString &NetworkScanState::devicePath() const { return m_impl->state->device_path(); }
quint64 NetworkScanState::requestId() const { return m_impl->state->request_id(); }
qint64 NetworkScanState::baselineLastScan() const { return m_impl->state->baseline_last_scan(); }
qint64 NetworkScanState::cooldownUntilMs() const { return m_impl->state->cooldown_until_ms(); }

} // namespace Astrea::System
