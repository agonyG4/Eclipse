#include "system/network/NetworkManagerBackend.hpp"
#include <astrea_system_backend/src/network_bus.cxxqt.h>

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFile>
#include <QTimer>
#include <QHash>
#include <QPointer>

#include <algorithm>
#include <tuple>

namespace Astrea::System {

// Keep the existing reconciliation callbacks while migrating method transport.
// All method I/O is Rust-owned; Qt keeps only the compatibility callback shape.
class NetworkBusCall final : public QObject {
    Q_OBJECT
public:
    explicit NetworkBusCall(QObject *parent) : QObject(parent) {}
    QDBusMessage reply() const { return m_reply; }
    void complete(QDBusMessage reply)
    {
        m_reply = std::move(reply);
        emit finished(this);
    }
signals:
    void finished(NetworkBusCall *call);
private:
    QDBusMessage m_reply;
};

class NetworkBusTransport final : public QObject {
    Q_OBJECT
public:
    explicit NetworkBusTransport(QObject *parent) : QObject(parent), m_rust(new RustNetworkBus(this))
    {
        connect(m_rust, &RustNetworkBus::completed, this,
            [this](quint64 id, const QString &name, const QString &message,
                   const QVariantList &arguments) {
                auto pending = m_pending.take(id);
                if (!pending.call)
                    return;
                auto reply = name.isEmpty() ? pending.message.createReply(arguments)
                    : pending.message.createErrorReply(name, message);
                pending.call->complete(std::move(reply));
            });
        connect(m_rust, &RustNetworkBus::owner_changed, this,
            [this](bool available, const QString &error) {
                clearPending();
                emit ownerChanged(available, error);
            });
        connect(m_rust, &RustNetworkBus::network_signal, this, &NetworkBusTransport::networkSignal);
    }

    NetworkBusCall *call(const QDBusMessage &message, QObject *parent,
                         bool retainSettings = false, const NetworkDnsIntent *intent = nullptr)
    {
        auto *call = new NetworkBusCall(parent);
        const QString member = message.member();
        const quint64 id = ++m_nextId;
        m_pending.insert(id, {call, message});
        const auto args = message.arguments();
        const QString argument = member == QLatin1String("GetAll") || member == QLatin1String("Set")
            ? args.value(0).toString() : QString();
        const bool enabled = member == QLatin1String("Set") && args.size() == 3
            && args.at(2).value<QDBusVariant>().variant().toBool();
        const quint64 token = intent ? args.value(0).value<NetworkConnectionSettings>().transportToken : 0;
        const quint64 version = !intent ? 0 : member == QLatin1String("Update2")
            ? intent->preCommitProfileVersionId : args.value(1).toULongLong();
        m_rust->request(id, message.path(), message.interface(), member, argument, enabled,
            retainSettings, token, version, intent ? static_cast<int>(intent->mode) : -1,
            intent ? intent->ipv4Servers : QStringList{}, intent ? intent->ipv6Servers : QStringList{});
        return call;
    }

    void start() { m_rust->start_monitor(); }

    void reset()
    {
        m_rust->reset();
        clearPending();
    }

signals:
    void ownerChanged(bool available, const QString &error);
    void networkSignal(const QString &path, const QString &interfaceName,
                       const QString &member, const QVariantList &arguments);

private:
    void clearPending()
    {
        for (const auto &pending : std::as_const(m_pending))
            if (pending.call)
                pending.call->deleteLater();
        m_pending.clear();
    }

private:
    struct Pending {
        QPointer<NetworkBusCall> call;
        QDBusMessage message;
    };
    RustNetworkBus *m_rust;
    QHash<quint64, Pending> m_pending;
    quint64 m_nextId = 0;
};

class NetworkPropertyWatcher final : public QObject {
    Q_OBJECT

public:
    NetworkPropertyWatcher(QString objectPath, QObject *parent)
        : QObject(parent)
        , path(std::move(objectPath))
    {
    }

    QString path;

signals:
    void propertiesUpdated(const QString &path, const QString &interfaceName,
                           const QVariantMap &changed, const QStringList &invalidated);
    void accessPointAddedSignal(const QString &path);
    void accessPointRemovedSignal(const QString &path);
    void profileUpdatedSignal(const QString &path);
    void profileRemovedSignal(const QString &path);

public slots:
    void propertiesChanged(const QString &interfaceName, const QVariantMap &changed,
                            const QStringList &invalidated)
    {
        emit propertiesUpdated(path, interfaceName, changed, invalidated);
    }

    void activeStateChanged(uint state, uint)
    {
        emit propertiesUpdated(path,
                               QStringLiteral("org.freedesktop.NetworkManager.Connection.Active"),
                               {{QStringLiteral("State"), state}}, {});
    }

    void accessPointAdded(const QString &point)
    {
        emit accessPointAddedSignal(point);
    }

    void accessPointRemoved(const QString &point)
    {
        emit accessPointRemovedSignal(point);
    }

    void profileUpdated() { emit profileUpdatedSignal(path); }
    void profileRemoved() { emit profileRemovedSignal(path); }
};

namespace {

constexpr auto serviceName = "org.freedesktop.NetworkManager";
constexpr auto managerPath = "/org/freedesktop/NetworkManager";
constexpr auto managerInterface = "org.freedesktop.NetworkManager";
constexpr auto propertiesInterface = "org.freedesktop.DBus.Properties";
constexpr auto deviceInterface = "org.freedesktop.NetworkManager.Device";
constexpr uint ethernetDeviceType = 1;
constexpr auto wiredInterface = "org.freedesktop.NetworkManager.Device.Wired";
constexpr auto activeConnectionInterface = "org.freedesktop.NetworkManager.Connection.Active";
constexpr auto settingsConnectionInterface = "org.freedesktop.NetworkManager.Settings.Connection";
constexpr auto ip4ConfigInterface = "org.freedesktop.NetworkManager.IP4Config";
constexpr auto ip6ConfigInterface = "org.freedesktop.NetworkManager.IP6Config";
constexpr auto wirelessInterface = "org.freedesktop.NetworkManager.Device.Wireless";
constexpr auto accessPointInterface = "org.freedesktop.NetworkManager.AccessPoint";
constexpr quint32 settingsUpdate2FlagToDisk = 0x1;

QString objectPathString(const QVariant &value)
{
    return value.canConvert<QDBusObjectPath>() ? value.value<QDBusObjectPath>().path() : value.toString();
}

QVariantMap propertyMapFromDbus(const QVariant &value)
{
    if (value.metaType() != QMetaType::fromType<QDBusArgument>())
        return value.toMap();
    QDBusArgument argument = value.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::MapType)
        return {};
    QVariantMap properties;
    argument >> properties;
    return properties;
}

NetworkConnectionSettings connectionSettingsFromDbus(const QVariant &value, bool *ok)
{
    NetworkConnectionSettings settings;
    const QVariant unwrapped = value.metaType() == QMetaType::fromType<QDBusVariant>()
        ? value.value<QDBusVariant>().variant() : value;
    const QVariantMap envelope = unwrapped.toMap();
    const QVariantMap sections = envelope.value(QStringLiteral("sections")).toMap();
    for (auto it = sections.cbegin(); it != sections.cend(); ++it)
        settings.sections.insert(it.key(), it.value().toMap());
    settings.transportToken = envelope.value(QStringLiteral("token")).toULongLong();
    if (ok)
        *ok = envelope.contains(QStringLiteral("sections"));
    return settings;
}

bool profileVersionFromProperties(const QVariantMap &properties, quint64 *version)
{
    const auto it = properties.constFind(QStringLiteral("VersionId"));
    if (it == properties.cend())
        return false;
    bool ok = false;
    const quint64 parsed = it->toULongLong(&ok);
    if (!ok || parsed == 0)
        return false;
    *version = parsed;
    return true;
}

QString safeDbusFailure(const QDBusMessage &reply)
{
    const QString name = reply.errorName();
    if (name.contains(QStringLiteral("AccessDenied"), Qt::CaseInsensitive)
        || name.contains(QStringLiteral("Permission"), Qt::CaseInsensitive))
        return QStringLiteral("Permission was denied while saving DNS settings");
    return QStringLiteral("Could not save DNS settings");
}

void reportAsyncError(NetworkBusCall *watcher,
                      const NetworkBackend::Callbacks &callbacks)
{
    const QDBusMessage reply = watcher->reply();
    if (reply.type() == QDBusMessage::ErrorMessage && callbacks.errorChanged)
        callbacks.errorChanged(reply.errorMessage());
}

} // namespace

NetworkManagerBackend::NetworkManagerBackend(QObject *parent)
    : QObject(parent), m_bus(new NetworkBusTransport(this))
{
    connect(m_bus, &NetworkBusTransport::ownerChanged, this,
        [this](bool available, const QString &error) {
            if (!m_running)
                return;
            if (!error.isEmpty() && m_callbacks.errorChanged)
                m_callbacks.errorChanged(error);
            publishUnavailable();
            if (available)
                probe();
        });
    connect(m_bus, &NetworkBusTransport::networkSignal, this,
        [this](const QString &path, const QString &interfaceName,
               const QString &member, const QVariantList &args) {
            if (!m_running)
                return;
            if (path == QLatin1String(managerPath)) {
                if (interfaceName == QLatin1String(propertiesInterface) && member == QLatin1String("PropertiesChanged"))
                    managerPropertiesChanged(args.value(0).toString(), args.value(1).toMap(), args.value(2).toStringList());
                else if (interfaceName == QLatin1String(managerInterface) && member == QLatin1String("DeviceAdded"))
                    deviceAdded();
                else if (interfaceName == QLatin1String(managerInterface) && member == QLatin1String("DeviceRemoved"))
                    deviceRemoved(args.value(0).toString());
                return;
            }
            for (NetworkPropertyWatcher *watcher : std::as_const(m_propertyWatchers)) {
                if (watcher->path != path)
                    continue;
                // Callbacks may rebuild the watcher list; do not iterate after dispatch.
                if (interfaceName == QLatin1String(propertiesInterface) && member == QLatin1String("PropertiesChanged"))
                    watcher->propertiesChanged(args.value(0).toString(), args.value(1).toMap(), args.value(2).toStringList());
                else if (interfaceName == QLatin1String(activeConnectionInterface) && member == QLatin1String("StateChanged"))
                    watcher->activeStateChanged(args.value(0).toUInt(), args.value(1).toUInt());
                else if (interfaceName == QLatin1String(settingsConnectionInterface) && member == QLatin1String("Updated"))
                    watcher->profileUpdated();
                else if (interfaceName == QLatin1String(settingsConnectionInterface) && member == QLatin1String("Removed"))
                    watcher->profileRemoved();
                else if (path == m_wifiDevicePath && interfaceName == QLatin1String(wirelessInterface)) {
                    if (member == QLatin1String("AccessPointAdded"))
                        watcher->accessPointAdded(args.value(0).toString());
                    else if (member == QLatin1String("AccessPointRemoved"))
                        watcher->accessPointRemoved(args.value(0).toString());
                }
                return;
            }
        });
}

NetworkManagerBackend::~NetworkManagerBackend()
{
    stop();
}

bool NetworkManagerBackend::start(const Callbacks &callbacks, QString *errorOut)
{
    if (m_running)
        return true;
    m_callbacks = callbacks;
    if (errorOut)
        errorOut->clear();
    // Connection failures are reported asynchronously and retried by Rust.
    m_running = true;
    ++m_generation;
    m_dnsRequestId = 0;
    m_profileRequestId = 0;
    m_state.reset();
    m_scanState.invalidate();
    m_scanClock.start();
    m_trafficTimer = new QTimer(this);
    m_trafficTimer->setInterval(1000);
    connect(m_trafficTimer, &QTimer::timeout, this, &NetworkManagerBackend::sampleTraffic);
    m_trafficClock.start();
    m_trafficTimer->start();
    m_scanCooldownTimer = new QTimer(this);
    m_scanCooldownTimer->setSingleShot(true);
    connect(m_scanCooldownTimer, &QTimer::timeout, this, [this] {
        if (!m_running)
            return;
        if (m_scanState.phase() == NetworkScanPhase::Cooldown) {
            if (m_scanState.cooldownExpired(m_scanClock.elapsed()))
                requestWifiScan();
        } else if (m_scanState.active()) {
            m_scanState.timeout(m_scanClock.elapsed());
            m_snapshot.wifiScanning = false;
            publishReconciledSnapshot();
            if (m_scanState.phase() == NetworkScanPhase::Cooldown && m_scanCooldownTimer)
                m_scanCooldownTimer->start(3000);
        }
    });

    m_bus->start();
    return true;
}

void NetworkManagerBackend::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_bus->reset();
    ++m_generation;
    m_dnsRequestId = 0;
    m_dnsTransactionPhase = NetworkDnsTransactionPhase::Idle;
    rebuildPropertyWatchers();
    m_scanState.invalidate();
    if (m_scanCooldownTimer) {
        m_scanCooldownTimer->stop();
        delete m_scanCooldownTimer;
    }
    m_scanCooldownTimer = nullptr;
    if (m_trafficTimer) {
        m_trafficTimer->stop();
        delete m_trafficTimer;
    }
    m_trafficTimer = nullptr;
    m_haveTrafficSample = false;
    m_trafficInterface.clear();
    m_wifiDevicePath.clear();
    m_activeAccessPointPath.clear();
    m_managerProperties.clear();
    m_deviceProperties.clear();
    m_state.reset();
    m_pendingAccessPointProperties = 0;
    ++m_accessPointRefreshGeneration;
    m_snapshot = {};
    m_callbacks = {};
}

bool NetworkManagerBackend::setWifiEnabled(bool enabled, quint64 requestId)
{
    if (!m_running)
        return false;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), QString::fromLatin1(managerPath),
        QString::fromLatin1(propertiesInterface), QStringLiteral("Set"));
    call << QString::fromLatin1(managerInterface) << QStringLiteral("WirelessEnabled")
         << QVariant::fromValue(QDBusVariant(QVariant(enabled)));
    const quint64 generation = m_generation;
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation, requestId](NetworkBusCall *finished) {
        if (generation == m_generation && m_running) {
            reportAsyncError(finished, m_callbacks);
            const QDBusMessage reply = finished->reply();
            if (m_callbacks.operationFinished)
                m_callbacks.operationFinished(NetworkOperationResult{
                    NetworkOperationKind::WifiEnabled, requestId,
                    reply.type() != QDBusMessage::ErrorMessage,
                    reply.type() == QDBusMessage::ErrorMessage ? reply.errorMessage() : QString()});
        }
        finished->deleteLater();
    });
    return true;
}

bool NetworkManagerBackend::applyDns(NetworkDnsMode mode, const QStringList &servers,
                                     quint64 requestId, QString *errorOut)
{
    const PrimaryConnectionProfileState &profile = m_state.primaryProfile();
    const NetworkDnsPatchResult validation = patchDnsSettings(profile.settings, mode, servers);
    if (!m_running || !m_snapshot.connected || m_snapshot.devicePath.isEmpty()
        || m_snapshot.profilePath.isEmpty() || !profile.available || profile.versionId == 0
        || !m_snapshot.dnsEditable) {
        if (errorOut)
            *errorOut = QStringLiteral("The active connection profile is not editable");
        return false;
    }
    if (!validation.valid) {
        if (errorOut)
            *errorOut = validation.error;
        return false;
    }
    if (m_snapshot.connectionType != NetworkConnectionType::Wired
        && m_snapshot.connectionType != NetworkConnectionType::Wifi) {
        if (errorOut)
            *errorOut = QStringLiteral("DNS changes are supported on physical connections only");
        return false;
    }
    beginDnsOperation(mode, servers, requestId);
    return true;
}

bool NetworkManagerBackend::requestWifiScan()
{
    if (!m_running || m_wifiDevicePath.isEmpty() || !m_snapshot.wifiAvailable)
        return false;
    const qint64 now = m_scanClock.elapsed();
    const auto device = m_state.devices().constFind(m_wifiDevicePath);
    const qint64 lastScan = device == m_state.devices().cend()
        ? -1 : device->wirelessProperties.value(QStringLiteral("LastScan")).toLongLong();
    const quint64 requestId = ++m_scanOperationId;
    m_scanState.request(m_generation, m_wifiDevicePath, lastScan, now, requestId);
    if (m_scanState.phase() != NetworkScanPhase::RequestPending
        || m_scanState.requestId() != requestId) {
        if (m_scanState.phase() == NetworkScanPhase::Cooldown && m_scanCooldownTimer)
            m_scanCooldownTimer->start(static_cast<int>(std::max<qint64>(1,
                m_scanState.cooldownUntilMs() - now)));
        m_snapshot.wifiScanning = m_scanState.active();
        publishReconciledSnapshot();
        return true;
    }
    m_snapshot.wifiScanning = true;
    publishReconciledSnapshot();
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), m_wifiDevicePath,
        QString::fromLatin1(wirelessInterface), QStringLiteral("RequestScan"));
    call << QVariantMap{};
    const quint64 generation = m_generation;
    auto *watcher = m_bus->call(call, this);
    const QString devicePath = m_wifiDevicePath;
    if (m_scanCooldownTimer)
        m_scanCooldownTimer->start(5000);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation, devicePath, requestId](NetworkBusCall *finished) {
        if (generation != m_generation || !m_running) {
            finished->deleteLater();
            return;
        }
        reportAsyncError(finished, m_callbacks);
        const bool success = finished->reply().type() != QDBusMessage::ErrorMessage;
        const qint64 now = m_scanClock.elapsed();
        if (m_scanState.phase() != NetworkScanPhase::RequestPending
            || m_scanState.generation() != generation
            || m_scanState.devicePath() != devicePath
            || m_scanState.requestId() != requestId) {
            finished->deleteLater();
            return;
        }
        m_scanState.requestFinished(generation, devicePath, requestId, success, now);
        if (!success) {
            if (m_scanCooldownTimer)
                m_scanCooldownTimer->stop();
            m_snapshot.wifiScanning = false;
        }
        else if (m_scanState.phase() == NetworkScanPhase::WaitingForLastScan) {
            const auto device = m_state.devices().constFind(devicePath);
            const qint64 lastScan = device == m_state.devices().cend()
                ? -1 : device->wirelessProperties.value(QStringLiteral("LastScan")).toLongLong();
            if (m_scanState.lastScanAdvanced(m_generation, devicePath, lastScan, now)) {
                if (m_scanCooldownTimer)
                    m_scanCooldownTimer->start(3000);
            } else if (m_scanCooldownTimer) {
                m_scanCooldownTimer->start(5000);
            }
        }
        finished->deleteLater();
        if (success && devicePath == m_wifiDevicePath) {
            refreshAccessPoints();
        } else if (!success && m_scanState.phase() == NetworkScanPhase::Cooldown) {
            if (m_scanCooldownTimer)
                m_scanCooldownTimer->start(3000);
            publishReconciledSnapshot();
        } else {
            publishReconciledSnapshot();
        }
    });
    if (m_scanCooldownTimer)
        m_scanCooldownTimer->start(5000);
    return true;
}

void NetworkManagerBackend::probe()
{
    if (!m_running)
        return;
    const quint64 generation = m_generation;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), QString::fromLatin1(managerPath),
        QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
    call << QString::fromLatin1(managerInterface);
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation](NetworkBusCall *finished) {
        if (generation != m_generation || !m_running) {
            finished->deleteLater();
            return;
        }
        const QDBusMessage reply = finished->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            if (m_callbacks.errorChanged)
                m_callbacks.errorChanged(reply.errorMessage());
            publishUnavailable();
        } else if (!reply.arguments().isEmpty()) {
            publishFromProperties(propertyMapFromDbus(reply.arguments().constFirst()));
        } else {
            publishFromProperties({});
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::refreshDevices()
{
    if (!m_running)
        return;
    const quint64 generation = m_generation;
    const quint64 refreshGeneration = ++m_refreshGeneration;
    m_activeConnectionPath.clear();
    m_activeAccessPointPath.clear();
    m_wifiDevicePath.clear();
    m_state.clearPrimary();
    m_primaryEpoch = m_state.primaryEpoch();
    m_state.clearAccessPoints();
    ++m_wiredPropertiesRequestId;
    ++m_ipv4ConfigRequestId;
    ++m_ipv6ConfigRequestId;
    m_deviceProperties.clear();
    rebuildPropertyWatchers();
    m_snapshot = m_state.snapshot();
    m_snapshot.wifiScanning = m_scanState.active();
    publishReconciledSnapshot();
    m_pendingDeviceProperties = 0;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), QString::fromLatin1(managerPath),
        QString::fromLatin1(managerInterface), QStringLiteral("GetDevices"));
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation, refreshGeneration](NetworkBusCall *finished) {
        if (generation != m_generation || refreshGeneration != m_refreshGeneration
            || !m_running) {
            finished->deleteLater();
            return;
        }
        const QDBusMessage reply = finished->reply();
        QVector<QString> paths;
        if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty()) {
            for (const QVariant &path : reply.arguments().constFirst().toList())
                paths.append(objectPathString(path));
        }
        std::sort(paths.begin(), paths.end());
        m_state.clearAccessPoints();
        m_pendingDeviceProperties = paths.size();
        if (m_pendingDeviceProperties == 0) {
            rebuildPropertyWatchers();
            reconcileDevices(generation);
            finished->deleteLater();
            return;
        }
        for (const QString &path : paths) {
            QDBusMessage propertiesCall = QDBusMessage::createMethodCall(
                QString::fromLatin1(serviceName), path,
                QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
            propertiesCall << QString::fromLatin1(deviceInterface);
            auto *propertiesWatcher = m_bus->call(propertiesCall, this);
            connect(propertiesWatcher, &NetworkBusCall::finished, this,
                    [this, generation, refreshGeneration, path](NetworkBusCall *deviceWatcher) {
                if (generation == m_generation && refreshGeneration == m_refreshGeneration
                    && m_running) {
                    const QDBusMessage deviceReply = deviceWatcher->reply();
                    if (deviceReply.type() != QDBusMessage::ErrorMessage
                        && !deviceReply.arguments().isEmpty())
                        m_deviceProperties.insert(
                            path, propertyMapFromDbus(deviceReply.arguments().constFirst()));
                    if (--m_pendingDeviceProperties == 0) {
                        rebuildPropertyWatchers();
                        reconcileDevices(generation);
                    }
                }
                deviceWatcher->deleteLater();
            });
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::reconcileDevices(quint64 generation)
{
    if (!m_running || generation != m_generation)
        return;
    m_state.reset();
    m_state.setManagerProperties(m_managerProperties);
    for (auto it = m_deviceProperties.cbegin(); it != m_deviceProperties.cend(); ++it)
        m_state.upsertDevice(it.key(), it.value());
    QStringList wifiPaths;
    for (auto it = m_deviceProperties.cbegin(); it != m_deviceProperties.cend(); ++it) {
        if (it.value().value(QStringLiteral("DeviceType")).toUInt() == 2)
            wifiPaths.append(it.key());
    }
    std::sort(wifiPaths.begin(), wifiPaths.end());
    const quint64 refreshGeneration = m_refreshGeneration;
    m_wirelessRefresh.begin(generation, refreshGeneration, wifiPaths);
    if (!wifiPaths.isEmpty()) {
        for (const QString &path : wifiPaths) {
            QDBusMessage wirelessCall = QDBusMessage::createMethodCall(
                QString::fromLatin1(serviceName), path,
                QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
            wirelessCall << QString::fromLatin1(wirelessInterface);
            auto *wirelessWatcher = m_bus->call(wirelessCall, this);
            connect(wirelessWatcher, &NetworkBusCall::finished, this,
                    [this, generation, refreshGeneration, path](NetworkBusCall *finished) {
                if (generation != m_generation || refreshGeneration != m_refreshGeneration
                    || !m_running
                    || !m_wirelessRefresh.acceptReply(generation, refreshGeneration, path)) {
                    finished->deleteLater();
                    return;
                }
                const QDBusMessage reply = finished->reply();
                if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty())
                    m_state.setWirelessProperties(
                        path, propertyMapFromDbus(reply.arguments().constFirst()));
                if (m_wirelessRefresh.complete())
                    finishDeviceReconciliation(generation);
                finished->deleteLater();
            });
        }
        return;
    }
    finishDeviceReconciliation(generation);
}

void NetworkManagerBackend::finishDeviceReconciliation(quint64 generation)
{
    if (!m_running || generation != m_generation)
        return;
    const bool wifiDeviceChanged = reconcileSelectedWifiDevice();
    m_snapshot = m_state.snapshot();
    m_snapshot.wifiScanning = m_scanState.active();
    const QString primaryPath = objectPathString(
        m_managerProperties.value(QStringLiteral("PrimaryConnection")));
    if (!primaryPath.isEmpty() && primaryPath != QLatin1String("/")) {
        refreshActiveConnection(primaryPath);
        return;
    }
    publishReconciledSnapshot();
    if (!wifiDeviceChanged && m_snapshot.wifiAvailable)
        refreshAccessPoints();
}

bool NetworkManagerBackend::reconcileSelectedWifiDevice()
{
    if (!m_running)
        return false;
    const QString next = m_state.selectedWifiDevicePath();
    if (next == m_wifiDevicePath) {
        m_activeAccessPointPath = m_state.activeAccessPointPath();
        return false;
    }

    ++m_accessPointRefreshGeneration;
    m_scanState.invalidate();
    if (m_scanCooldownTimer)
        m_scanCooldownTimer->stop();
    m_state.clearAccessPoints();
    m_wifiDevicePath = next;
    m_activeAccessPointPath = m_state.activeAccessPointPath();
    m_snapshot = m_state.snapshot();
    m_snapshot.wifiScanning = false;
    rebuildPropertyWatchers();
    publishReconciledSnapshot();
    if (!m_wifiDevicePath.isEmpty() && m_snapshot.wifiAvailable)
        refreshAccessPoints();
    return true;
}

void NetworkManagerBackend::refreshActiveConnection(const QString &objectPath)
{
    if (!m_running || objectPath.isEmpty())
        return;
    const quint64 generation = m_generation;
    const quint64 refreshGeneration = m_refreshGeneration;
    const quint64 primaryEpoch = m_state.beginPrimaryRequest(objectPath);
    m_primaryEpoch = primaryEpoch;
    m_activeConnectionPath = objectPath;
    ++m_profileRequestId;
    ++m_wiredPropertiesRequestId;
    ++m_ipv4ConfigRequestId;
    ++m_ipv6ConfigRequestId;
    m_snapshot = m_state.snapshot();
    m_snapshot.wifiScanning = m_scanState.active();
    rebuildPropertyWatchers();
    publishReconciledSnapshot();
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), objectPath,
        QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
    call << QString::fromLatin1(activeConnectionInterface);
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation, refreshGeneration, primaryEpoch,
             objectPath](NetworkBusCall *finished) {
        if (generation != m_generation || refreshGeneration != m_refreshGeneration
            || primaryEpoch != m_primaryEpoch || objectPath != m_activeConnectionPath
            || !m_running) {
            finished->deleteLater();
            return;
        }
        const QDBusMessage reply = finished->reply();
        bool wifiDeviceChanged = false;
        bool primaryReplyApplied = false;
        if (reply.type() == QDBusMessage::ErrorMessage) {
            if (m_callbacks.errorChanged)
                m_callbacks.errorChanged(reply.errorMessage());
        } else if (!reply.arguments().isEmpty()) {
            const QVariantMap properties = propertyMapFromDbus(reply.arguments().constFirst());
            if (!m_state.applyPrimaryReply(objectPath, primaryEpoch, properties)) {
                finished->deleteLater();
                return;
            }
            primaryReplyApplied = true;
            wifiDeviceChanged = reconcileSelectedWifiDevice();
            m_snapshot = m_state.snapshot();
            m_snapshot.wifiScanning = m_scanState.active();
        }
        if (!wifiDeviceChanged) {
            publishReconciledSnapshot();
            if (m_snapshot.wifiAvailable)
                refreshAccessPoints();
        }
        if (primaryReplyApplied) {
            rebuildPropertyWatchers();
            refreshPrimaryRuntimeDetails();
            refreshPrimaryConnectionProfile();
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::refreshPrimaryRuntimeDetails(bool refreshWired,
                                                         bool refreshIpv4,
                                                         bool refreshIpv6)
{
    if (!m_running || m_activeConnectionPath.isEmpty()
        || m_state.primaryPath() != m_activeConnectionPath
        || m_state.primaryEpoch() != m_primaryEpoch)
        return;

    const QString devicePath = m_state.primaryDevicePath();
    const auto device = m_state.devices().constFind(devicePath);
    const bool connected = !devicePath.isEmpty()
        && m_state.snapshot().connected;
    if (!connected)
        return;

    if (refreshWired && device != m_state.devices().cend()
        && device->deviceProperties.value(QStringLiteral("DeviceType")).toUInt()
            == ethernetDeviceType)
        refreshWiredProperties(devicePath);
    if (refreshIpv4 && !m_state.primaryIpv4Config().objectPath.isEmpty())
        refreshPrimaryIpConfig(true);
    if (refreshIpv6 && !m_state.primaryIpv6Config().objectPath.isEmpty())
        refreshPrimaryIpConfig(false);
}

void NetworkManagerBackend::refreshWiredProperties(const QString &devicePath)
{
    if (!m_running || devicePath.isEmpty() || devicePath != m_state.primaryDevicePath()
        || m_state.primaryPath() != m_activeConnectionPath
        || m_state.primaryEpoch() != m_primaryEpoch)
        return;
    const auto device = m_state.devices().constFind(devicePath);
    if (device == m_state.devices().cend()
        || device->deviceProperties.value(QStringLiteral("DeviceType")).toUInt()
            != ethernetDeviceType
        || !m_state.snapshot().connected)
        return;

    const quint64 generation = m_generation;
    const quint64 refreshGeneration = m_refreshGeneration;
    const quint64 primaryEpoch = m_primaryEpoch;
    const quint64 requestId = ++m_wiredPropertiesRequestId;
    const QString activeConnectionPath = m_activeConnectionPath;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), devicePath,
        QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
    call << QString::fromLatin1(wiredInterface);
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation, refreshGeneration, primaryEpoch, requestId,
             activeConnectionPath, devicePath](NetworkBusCall *finished) {
        if (generation != m_generation || refreshGeneration != m_refreshGeneration
            || primaryEpoch != m_primaryEpoch || requestId != m_wiredPropertiesRequestId
            || activeConnectionPath != m_activeConnectionPath || !m_running
            || devicePath != m_state.primaryDevicePath()) {
            finished->deleteLater();
            return;
        }
        const QDBusMessage reply = finished->reply();
        QVariantMap properties;
        if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty())
            properties = propertyMapFromDbus(reply.arguments().constFirst());
        if (m_state.applyWiredPropertiesReply(activeConnectionPath, primaryEpoch,
                                              devicePath, std::move(properties))) {
            m_snapshot = m_state.snapshot();
            m_snapshot.wifiScanning = m_scanState.active();
            publishReconciledSnapshot();
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::refreshPrimaryIpConfig(bool ipv4)
{
    if (!m_running || m_activeConnectionPath.isEmpty()
        || m_state.primaryPath() != m_activeConnectionPath
        || m_state.primaryEpoch() != m_primaryEpoch
        || !m_state.snapshot().connected)
        return;
    const PrimaryIpConfigState &config = ipv4 ? m_state.primaryIpv4Config()
                                               : m_state.primaryIpv6Config();
    if (config.objectPath.isEmpty() || config.objectPath == QLatin1String("/"))
        return;

    const quint64 generation = m_generation;
    const quint64 refreshGeneration = m_refreshGeneration;
    const quint64 primaryEpoch = m_primaryEpoch;
    const QString activeConnectionPath = m_activeConnectionPath;
    const QString configPath = config.objectPath;
    quint64 requestId = 0;
    if (ipv4)
        requestId = ++m_ipv4ConfigRequestId;
    else
        requestId = ++m_ipv6ConfigRequestId;
    const QString interfaceName = QString::fromLatin1(
        ipv4 ? ip4ConfigInterface : ip6ConfigInterface);
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), configPath,
        QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
    call << interfaceName;
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, ipv4, generation, refreshGeneration, primaryEpoch, requestId,
             activeConnectionPath, configPath, interfaceName](NetworkBusCall *finished) {
        const quint64 currentRequestId = ipv4 ? m_ipv4ConfigRequestId : m_ipv6ConfigRequestId;
        const PrimaryIpConfigState &currentConfig = ipv4 ? m_state.primaryIpv4Config()
                                                          : m_state.primaryIpv6Config();
        if (generation != m_generation || refreshGeneration != m_refreshGeneration
            || primaryEpoch != m_primaryEpoch || requestId != currentRequestId
            || activeConnectionPath != m_activeConnectionPath
            || configPath != currentConfig.objectPath || !m_running) {
            finished->deleteLater();
            return;
        }
        const QDBusMessage reply = finished->reply();
        QVariantMap properties;
        if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty())
            properties = propertyMapFromDbus(reply.arguments().constFirst());
        if (m_state.applyPrimaryIpConfigReply(activeConnectionPath, primaryEpoch,
                                              configPath, ipv4, std::move(properties))) {
            m_snapshot = m_state.snapshot();
            m_snapshot.wifiScanning = m_scanState.active();
            publishReconciledSnapshot();
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::refreshProfileVersion(
    const QString &profilePath, std::function<void(bool, quint64)> completion)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), profilePath,
        QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
    call << QString::fromLatin1(settingsConnectionInterface);
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [completion = std::move(completion)](NetworkBusCall *finished) mutable {
        const QDBusMessage reply = finished->reply();
        quint64 version = 0;
        const bool success = reply.type() != QDBusMessage::ErrorMessage
            && !reply.arguments().isEmpty()
            && profileVersionFromProperties(propertyMapFromDbus(reply.arguments().constFirst()),
                                            &version);
        completion(success, version);
        finished->deleteLater();
    });
}

void NetworkManagerBackend::readCoherentDnsProfile(
    quint64 daemonGeneration, quint64 refreshGeneration, quint64 primaryEpoch,
    quint64 profileRequestId, const QString &activeConnectionPath, const QString &profilePath,
    int attempt,
    std::function<void(bool, NetworkConnectionSettings, quint64)> completion,
    bool requirePrimaryIdentity)
{
    const auto current = [this, daemonGeneration, refreshGeneration, primaryEpoch,
                          profileRequestId, activeConnectionPath, profilePath,
                          requirePrimaryIdentity] {
        return m_running && daemonGeneration == m_generation
            && (!requirePrimaryIdentity
                || (refreshGeneration == m_refreshGeneration
                    && primaryEpoch == m_primaryEpoch
                    && profileRequestId == m_profileRequestId))
            && (!requirePrimaryIdentity
                || (activeConnectionPath == m_activeConnectionPath
                    && activeConnectionPath == m_state.primaryPath()
                    && profilePath == m_state.primaryProfilePath()))
            && !profilePath.isEmpty() && profilePath != QLatin1String("/");
    };
    if (!current()) {
        completion(false, {}, 0);
        return;
    }

    refreshProfileVersion(profilePath,
        [this, daemonGeneration, refreshGeneration, primaryEpoch, profileRequestId,
         activeConnectionPath, profilePath, attempt, completion, current, requirePrimaryIdentity]
        (bool hasFirstVersion, quint64 firstVersion) mutable {
        if (!current()) {
            completion(false, {}, 0);
            return;
        }
        if (!hasFirstVersion) {
            completion(false, {}, 0);
            return;
        }
        QDBusMessage call = QDBusMessage::createMethodCall(
            QString::fromLatin1(serviceName), profilePath,
            QString::fromLatin1(settingsConnectionInterface), QStringLiteral("GetSettings"));
        auto *watcher = m_bus->call(call, this);
        connect(watcher, &NetworkBusCall::finished, this,
                [this, daemonGeneration, refreshGeneration, primaryEpoch, profileRequestId,
                 activeConnectionPath, profilePath, attempt, firstVersion, completion,
                 current, requirePrimaryIdentity](NetworkBusCall *finished) mutable {
            const QDBusMessage reply = finished->reply();
            if (!current()) {
                completion(false, {}, 0);
                finished->deleteLater();
                return;
            }
            bool decoded = false;
            NetworkConnectionSettings settings;
            if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty())
                settings = connectionSettingsFromDbus(reply.arguments().constFirst(), &decoded);
            if (!decoded) {
                completion(false, {}, 0);
                finished->deleteLater();
                return;
            }
            refreshProfileVersion(profilePath,
                [this, daemonGeneration, refreshGeneration, primaryEpoch, profileRequestId,
                 activeConnectionPath, profilePath, attempt, firstVersion,
                 settings = std::move(settings), completion, current, requirePrimaryIdentity]
                (bool hasSecondVersion, quint64 secondVersion) mutable {
                if (!current()) {
                    completion(false, {}, 0);
                    return;
                }
                const NetworkDnsProfileReadDecision decision = dnsProfileReadDecision(
                    true, true, hasSecondVersion, firstVersion, secondVersion, attempt);
                if (decision == NetworkDnsProfileReadDecision::Proceed) {
                    completion(true, std::move(settings), secondVersion);
                    return;
                }
                if (decision != NetworkDnsProfileReadDecision::Retry) {
                    completion(false, {}, 0);
                    return;
                }
                readCoherentDnsProfile(daemonGeneration, refreshGeneration, primaryEpoch,
                    profileRequestId, activeConnectionPath, profilePath, attempt + 1,
                    std::move(completion), requirePrimaryIdentity);
            });
            finished->deleteLater();
        });
    });
}

void NetworkManagerBackend::refreshPrimaryConnectionProfile()
{
    if (!m_running)
        return;
    const QString profilePath = m_state.primaryProfilePath();
    const quint64 profileRequestId = ++m_profileRequestId;
    m_state.invalidatePrimaryProfile();
    m_snapshot = m_state.snapshot();
    m_snapshot.wifiScanning = m_scanState.active();
    publishReconciledSnapshot();
    if (profilePath.isEmpty() || profilePath == QLatin1String("/"))
        return;

    const quint64 daemonGeneration = m_generation;
    const quint64 refreshGeneration = m_refreshGeneration;
    const quint64 primaryEpoch = m_primaryEpoch;
    const QString activeConnectionPath = m_activeConnectionPath;
    readCoherentDnsProfile(daemonGeneration, refreshGeneration, primaryEpoch,
        profileRequestId, activeConnectionPath, profilePath, 0,
        [this, daemonGeneration, refreshGeneration, primaryEpoch, profileRequestId,
         activeConnectionPath, profilePath]
        (bool success, NetworkConnectionSettings settings, quint64 versionId) {
        if (!m_running || daemonGeneration != m_generation
            || refreshGeneration != m_refreshGeneration || primaryEpoch != m_primaryEpoch
            || profileRequestId != m_profileRequestId
            || activeConnectionPath != m_activeConnectionPath
            || activeConnectionPath != m_state.primaryPath()
            || profilePath != m_state.primaryProfilePath())
            return;
        if (success)
            m_state.applyPrimaryProfileReply(activeConnectionPath, primaryEpoch, profilePath,
                                             std::move(settings), versionId);
        else
            m_state.invalidatePrimaryProfile();
        m_snapshot = m_state.snapshot();
        m_snapshot.wifiScanning = m_scanState.active();
        publishReconciledSnapshot();
    });
}

void NetworkManagerBackend::beginDnsOperation(NetworkDnsMode mode, const QStringList &servers,
                                              quint64 requestId)
{
    m_dnsRequestId = requestId;
    m_dnsTransactionPhase = NetworkDnsTransactionPhase::Preparing;
    const quint64 daemonGeneration = m_generation;
    const quint64 refreshGeneration = m_refreshGeneration;
    const quint64 primaryEpoch = m_primaryEpoch;
    const QString activeConnectionPath = m_activeConnectionPath;
    const QString profilePath = m_state.primaryProfilePath();
    const QString devicePath = m_state.primaryDevicePath();
    continueDnsOperation(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                         activeConnectionPath, profilePath, devicePath, mode, servers, 0);
}

bool NetworkManagerBackend::dnsRequestCurrent(quint64 daemonGeneration, quint64 requestId) const
{
    return m_running && daemonGeneration == m_generation
        && requestId != 0 && requestId == m_dnsRequestId;
}

bool NetworkManagerBackend::dnsIdentityCurrent(
    quint64 daemonGeneration, quint64 refreshGeneration, quint64 primaryEpoch,
    quint64 requestId, const QString &activeConnectionPath, const QString &profilePath,
    const QString &devicePath) const
{
    const NetworkDnsOperationIdentity captured{true, daemonGeneration, refreshGeneration,
        primaryEpoch, requestId, activeConnectionPath, profilePath, devicePath};
    const NetworkDnsOperationIdentity current{m_running, m_generation, m_refreshGeneration,
        m_primaryEpoch, m_dnsRequestId, m_activeConnectionPath, m_state.primaryProfilePath(),
        m_state.primaryDevicePath()};
    return dnsRequestCurrent(daemonGeneration, requestId)
        && sameNetworkDnsOperationIdentity(captured, current)
        && activeConnectionPath == m_state.primaryPath()
        && m_snapshot.connected
        && (m_snapshot.connectionType == NetworkConnectionType::Wired
            || m_snapshot.connectionType == NetworkConnectionType::Wifi);
}

void NetworkManagerBackend::continueDnsOperation(
    quint64 daemonGeneration, quint64 refreshGeneration, quint64 primaryEpoch,
    quint64 requestId, const QString &activeConnectionPath, const QString &profilePath,
    const QString &devicePath, NetworkDnsMode mode, const QStringList &servers, int attempt)
{
    if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                            activeConnectionPath, profilePath, devicePath)) {
        finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Conflict, {}, false);
        return;
    }
    refreshProfileVersion(profilePath,
        [this, daemonGeneration, refreshGeneration, primaryEpoch, requestId,
         activeConnectionPath, profilePath, devicePath, mode, servers, attempt]
        (bool hasFirstVersion, quint64 firstVersion) {
        if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                                activeConnectionPath, profilePath, devicePath)) {
            finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Conflict, {}, false);
            return;
        }
        if (!hasFirstVersion) {
            finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Failed,
                               QStringLiteral("Could not read the current DNS profile version"));
            return;
        }
        QDBusMessage call = QDBusMessage::createMethodCall(
            QString::fromLatin1(serviceName), profilePath,
            QString::fromLatin1(settingsConnectionInterface), QStringLiteral("GetSettings"));
        auto *watcher = m_bus->call(call, this, true);
        connect(watcher, &NetworkBusCall::finished, this,
                [this, daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                 activeConnectionPath, profilePath, devicePath, mode, servers, attempt,
                 firstVersion](NetworkBusCall *finished) {
            const QDBusMessage reply = finished->reply();
            if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch,
                                    requestId, activeConnectionPath, profilePath, devicePath)) {
                finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Conflict,
                                   {}, false);
                finished->deleteLater();
                return;
            }
            bool decoded = false;
            NetworkConnectionSettings settings;
            if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty())
                settings = connectionSettingsFromDbus(reply.arguments().constFirst(), &decoded);
            if (!decoded) {
                finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Failed,
                                   QStringLiteral("Could not read the current DNS profile"));
                finished->deleteLater();
                return;
            }
            refreshProfileVersion(profilePath,
                [this, daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                 activeConnectionPath, profilePath, devicePath, mode, servers, attempt,
                 firstVersion, settings = std::move(settings)]
                (bool hasSecondVersion, quint64 secondVersion) mutable {
                if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch,
                                        requestId, activeConnectionPath, profilePath, devicePath)) {
                    finishDnsOperation(daemonGeneration, requestId,
                                       NetworkDnsOutcome::Conflict, {}, false);
                    return;
                }
                const NetworkDnsProfileReadDecision decision = dnsProfileReadDecision(
                    true, true, hasSecondVersion, firstVersion, secondVersion, attempt);
                if (decision == NetworkDnsProfileReadDecision::Retry) {
                    continueDnsOperation(daemonGeneration, refreshGeneration, primaryEpoch,
                        requestId, activeConnectionPath, profilePath, devicePath,
                        mode, servers, attempt + 1);
                    return;
                }
                if (decision == NetworkDnsProfileReadDecision::Conflict) {
                    finishDnsOperation(daemonGeneration, requestId,
                                       NetworkDnsOutcome::Conflict);
                    return;
                }
                if (decision == NetworkDnsProfileReadDecision::Failed) {
                    finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Failed,
                                       QStringLiteral("Could not verify the current DNS profile version"));
                    return;
                }
                const NetworkDnsPatchResult patched = patchDnsSettings(settings, mode, servers);
                if (!patched.valid) {
                    finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Failed,
                                       patched.error);
                    return;
                }
                NetworkDnsIntent intent;
                intent.mode = mode;
                intent.preCommitProfileVersionId = secondVersion;
                if (mode == NetworkDnsMode::Custom) {
                    const NetworkDnsValidation canonical = canonicalizeDnsServers(servers);
                    if (!canonical.valid) {
                        finishDnsOperation(daemonGeneration, requestId,
                                           NetworkDnsOutcome::Failed, canonical.error);
                        return;
                    }
                    intent.ipv4Servers = canonical.ipv4Servers;
                    intent.ipv6Servers = canonical.ipv6Servers;
                }
                persistDnsOperation(daemonGeneration, refreshGeneration, primaryEpoch,
                    requestId, activeConnectionPath, profilePath, devicePath,
                    patched.settings, std::move(intent));
            });
            finished->deleteLater();
        });
    });
}

void NetworkManagerBackend::persistDnsOperation(
    quint64 daemonGeneration, quint64 refreshGeneration, quint64 primaryEpoch,
    quint64 requestId, const QString &activeConnectionPath, const QString &profilePath,
    const QString &devicePath, NetworkConnectionSettings settings, NetworkDnsIntent intent)
{
    if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                            activeConnectionPath, profilePath, devicePath)) {
        finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Conflict, {}, false);
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), profilePath,
        QString::fromLatin1(settingsConnectionInterface), QStringLiteral("Update2"));
    const QVariantMap arguments{{QStringLiteral("version-id"),
                                 QVariant::fromValue(intent.preCommitProfileVersionId)}};
    call << QVariant::fromValue(settings) << settingsUpdate2FlagToDisk << arguments;
    m_dnsTransactionPhase = NetworkDnsTransactionPhase::Persisting;
    auto *watcher = m_bus->call(call, this, false, &intent);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, daemonGeneration, refreshGeneration, primaryEpoch, requestId,
             activeConnectionPath, profilePath, devicePath, intent]
            (NetworkBusCall *finished) {
        const QDBusMessage reply = finished->reply();
        if (!dnsRequestCurrent(daemonGeneration, requestId)) {
            finished->deleteLater();
            return;
        }
        if (reply.type() != QDBusMessage::ReplyMessage) {
            const NetworkDnsUpdateDisposition disposition =
                reply.type() == QDBusMessage::ErrorMessage
                    ? dnsUpdateErrorDisposition(reply.errorName())
                    : NetworkDnsUpdateDisposition::Verify;
            if (disposition == NetworkDnsUpdateDisposition::Verify) {
                verifyDnsPersistence(daemonGeneration, refreshGeneration, primaryEpoch,
                    requestId, activeConnectionPath, profilePath, devicePath, intent);
                finished->deleteLater();
                return;
            }
            const bool identityCurrent = dnsIdentityCurrent(daemonGeneration,
                refreshGeneration, primaryEpoch, requestId,
                activeConnectionPath, profilePath, devicePath);
            refreshPrimaryConnectionProfile();
            const bool conflict = disposition == NetworkDnsUpdateDisposition::Conflict
                || !identityCurrent;
            finishDnsOperation(daemonGeneration, requestId,
                conflict ? NetworkDnsOutcome::Conflict : NetworkDnsOutcome::Failed,
                conflict ? QString() : safeDbusFailure(reply), identityCurrent);
            finished->deleteLater();
            return;
        }
        m_dnsTransactionPhase = NetworkDnsTransactionPhase::ApplyingRuntime;
        refreshPrimaryConnectionProfile();
        if (!dnsRequestCurrent(daemonGeneration, requestId)) {
            finished->deleteLater();
            return;
        }
        if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                                activeConnectionPath, profilePath, devicePath)) {
            finishDnsOperation(daemonGeneration, requestId,
                               NetworkDnsOutcome::SavedNeedsReconnect, {}, false);
        } else {
            reapplyDnsOperation(daemonGeneration, refreshGeneration, primaryEpoch,
                                requestId, activeConnectionPath, profilePath, devicePath,
                                intent);
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::verifyDnsPersistence(
    quint64 daemonGeneration, quint64 refreshGeneration, quint64 primaryEpoch,
    quint64 requestId, const QString &activeConnectionPath, const QString &profilePath,
    const QString &devicePath, NetworkDnsIntent intent)
{
    if (!dnsRequestCurrent(daemonGeneration, requestId))
        return;
    m_dnsTransactionPhase = NetworkDnsTransactionPhase::VerifyingPersistence;
    const quint64 profileRequestId = ++m_profileRequestId;
    readCoherentDnsProfile(daemonGeneration, refreshGeneration, primaryEpoch,
        profileRequestId, activeConnectionPath, profilePath, 0,
        [this, daemonGeneration, refreshGeneration, primaryEpoch, requestId,
         activeConnectionPath, profilePath, devicePath, intent]
        (bool success, NetworkConnectionSettings settings, quint64 versionId) mutable {
        if (!dnsRequestCurrent(daemonGeneration, requestId))
            return;
        const NetworkDnsProjection projection = success
            ? projectDns(settings) : NetworkDnsProjection{};
        const NetworkDnsPersistenceDecision decision = dnsPersistenceDecision(
            success, projection, versionId, intent);
        if (decision == NetworkDnsPersistenceDecision::Confirmed)
            m_dnsTransactionPhase = NetworkDnsTransactionPhase::ApplyingRuntime;

        const bool identityCurrent = dnsIdentityCurrent(
            daemonGeneration, refreshGeneration, primaryEpoch, requestId,
            activeConnectionPath, profilePath, devicePath);
        bool profileIsCurrent = success && identityCurrent;
        if (profileIsCurrent) {
            profileIsCurrent = m_state.applyPrimaryProfileReply(
                activeConnectionPath, primaryEpoch, profilePath, settings, versionId);
            if (profileIsCurrent) {
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                publishReconciledSnapshot();
            }
        }
        if (!profileIsCurrent)
            refreshPrimaryConnectionProfile();

        switch (decision) {
        case NetworkDnsPersistenceDecision::Confirmed:
            if (!profileIsCurrent) {
                finishDnsOperation(daemonGeneration, requestId,
                                   NetworkDnsOutcome::SavedNeedsReconnect, {}, identityCurrent);
            } else {
                reapplyDnsOperation(daemonGeneration, refreshGeneration, primaryEpoch,
                                    requestId, activeConnectionPath, profilePath,
                                    devicePath, intent);
            }
            return;
        case NetworkDnsPersistenceDecision::Failed:
            finishDnsOperation(daemonGeneration, requestId,
                profileIsCurrent ? NetworkDnsOutcome::Failed : NetworkDnsOutcome::Conflict,
                profileIsCurrent ? QStringLiteral("Could not save DNS settings") : QString(),
                identityCurrent);
            return;
        case NetworkDnsPersistenceDecision::Conflict:
            finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Conflict);
            return;
        case NetworkDnsPersistenceDecision::Indeterminate:
            finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Indeterminate,
                QStringLiteral("Astrea could not confirm whether the DNS settings were saved. Reload the current connection settings before trying again."));
            return;
        }
    }, false);
}

void NetworkManagerBackend::reapplyDnsOperation(
    quint64 daemonGeneration, quint64 refreshGeneration, quint64 primaryEpoch,
    quint64 requestId, const QString &activeConnectionPath, const QString &profilePath,
    const QString &devicePath, NetworkDnsIntent intent)
{
    if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                            activeConnectionPath, profilePath, devicePath)) {
        finishDnsOperation(daemonGeneration, requestId,
                           NetworkDnsOutcome::SavedNeedsReconnect, {}, false);
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), devicePath,
        QString::fromLatin1(deviceInterface), QStringLiteral("GetAppliedConnection"));
    call << quint32(0);
    auto *watcher = m_bus->call(call, this, true);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, daemonGeneration, refreshGeneration, primaryEpoch, requestId,
             activeConnectionPath, profilePath, devicePath, intent]
            (NetworkBusCall *finished) {
        const QDBusMessage reply = finished->reply();
        if (!dnsRequestCurrent(daemonGeneration, requestId)) {
            finished->deleteLater();
            return;
        }
        if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                                activeConnectionPath, profilePath, devicePath)) {
            finishDnsOperation(daemonGeneration, requestId,
                               NetworkDnsOutcome::SavedNeedsReconnect, {}, false);
            finished->deleteLater();
            return;
        }
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
            finishDnsOperation(daemonGeneration, requestId,
                               NetworkDnsOutcome::SavedNeedsReconnect);
            finished->deleteLater();
            return;
        }
        bool settingsDecoded = false;
        NetworkConnectionSettings appliedSettings =
            connectionSettingsFromDbus(reply.arguments().at(0), &settingsDecoded);
        bool appliedVersionDecoded = false;
        const quint64 appliedVersionId =
            reply.arguments().at(1).toULongLong(&appliedVersionDecoded);
        if (!settingsDecoded || !appliedVersionDecoded || appliedVersionId == 0) {
            finishDnsOperation(daemonGeneration, requestId,
                               NetworkDnsOutcome::SavedNeedsReconnect);
            finished->deleteLater();
            return;
        }
        const NetworkDnsReapplyPayload payload = prepareDnsReapply(
            appliedSettings, appliedVersionId, intent);
        if (!payload.valid) {
            finishDnsOperation(daemonGeneration, requestId,
                               NetworkDnsOutcome::SavedNeedsReconnect);
            finished->deleteLater();
            return;
        }
        if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                                activeConnectionPath, profilePath, devicePath)) {
            finishDnsOperation(daemonGeneration, requestId,
                               NetworkDnsOutcome::SavedNeedsReconnect, {}, false);
            finished->deleteLater();
            return;
        }
        QDBusMessage reapply = QDBusMessage::createMethodCall(
            QString::fromLatin1(serviceName), devicePath,
            QString::fromLatin1(deviceInterface), QStringLiteral("Reapply"));
        reapply.setArguments(dnsReapplyArguments(payload));
        auto *reapplyWatcher = m_bus->call(reapply, this, false, &intent);
        connect(reapplyWatcher, &NetworkBusCall::finished, this,
                [this, daemonGeneration, refreshGeneration, primaryEpoch, requestId,
                 activeConnectionPath, profilePath, devicePath]
                (NetworkBusCall *reapplyFinished) {
            const QDBusMessage reapplyReply = reapplyFinished->reply();
            if (!dnsRequestCurrent(daemonGeneration, requestId)) {
                reapplyFinished->deleteLater();
                return;
            }
            if (!dnsIdentityCurrent(daemonGeneration, refreshGeneration, primaryEpoch,
                                    requestId, activeConnectionPath, profilePath, devicePath)) {
                finishDnsOperation(daemonGeneration, requestId,
                                   NetworkDnsOutcome::SavedNeedsReconnect, {}, false);
            } else if (reapplyReply.type() == QDBusMessage::ErrorMessage) {
                finishDnsOperation(daemonGeneration, requestId,
                                   NetworkDnsOutcome::SavedNeedsReconnect);
            } else {
                refreshPrimaryIpConfig(true);
                refreshPrimaryIpConfig(false);
                finishDnsOperation(daemonGeneration, requestId, NetworkDnsOutcome::Applied);
            }
            reapplyFinished->deleteLater();
        });
        finished->deleteLater();
    });
}

void NetworkManagerBackend::finishDnsOperation(quint64 daemonGeneration, quint64 requestId,
                                               NetworkDnsOutcome outcome,
                                               const QString &error,
                                               bool dnsAuthorityCurrent)
{
    if (!dnsRequestCurrent(daemonGeneration, requestId))
        return;
    const quint64 completedRequestId = m_dnsRequestId;
    m_dnsRequestId = 0;
    m_dnsTransactionPhase = dnsTransactionPhaseAfterTerminalResult();
    if (!m_callbacks.operationFinished)
        return;
    NetworkOperationResult result;
    result.kind = NetworkOperationKind::DnsConfiguration;
    result.requestId = completedRequestId;
    result.success = outcome == NetworkDnsOutcome::Applied;
    result.error = error;
    result.dnsOutcome = outcome;
    result.dnsAuthorityCurrent = dnsAuthorityCurrent;
    m_callbacks.operationFinished(std::move(result));
}

NetworkDnsAuthorityLossResult NetworkManagerBackend::takeDnsAuthorityLossResult(
    quint64 &requestId)
{
    NetworkDnsAuthorityLossResult result = dnsAuthorityLossResult(m_dnsTransactionPhase);
    requestId = m_dnsRequestId;
    m_dnsRequestId = 0;
    m_dnsTransactionPhase = dnsTransactionPhaseAfterTerminalResult();
    if (requestId == 0 || !result.shouldComplete)
        return {};
    return result;
}

void NetworkManagerBackend::refreshAccessPoints()
{
    if (!m_running || m_wifiDevicePath.isEmpty())
        return;
    const quint64 generation = m_generation;
    const quint64 refreshGeneration = m_refreshGeneration;
    const quint64 accessPointRefreshGeneration = ++m_accessPointRefreshGeneration;
    const QString wifiDevicePath = m_wifiDevicePath;
    m_state.clearAccessPoints();
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), wifiDevicePath,
        QString::fromLatin1(wirelessInterface), QStringLiteral("GetAllAccessPoints"));
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation, refreshGeneration, accessPointRefreshGeneration,
             wifiDevicePath](NetworkBusCall *finished) {
        if (generation != m_generation || refreshGeneration != m_refreshGeneration
            || accessPointRefreshGeneration != m_accessPointRefreshGeneration
            || wifiDevicePath != m_wifiDevicePath || !m_running) {
            finished->deleteLater();
            return;
        }
        QVector<QString> paths;
        const QDBusMessage reply = finished->reply();
        if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty()) {
            for (const QVariant &path : reply.arguments().constFirst().toList())
                paths.append(objectPathString(path));
        }
        std::sort(paths.begin(), paths.end());
        m_pendingAccessPointProperties = paths.size();
        if (paths.isEmpty()) {
            m_snapshot = m_state.snapshot();
            m_snapshot.wifiScanning = m_scanState.active();
            publishReconciledSnapshot();
            finished->deleteLater();
            return;
        }
        for (const QString &path : paths) {
            QDBusMessage propertiesCall = QDBusMessage::createMethodCall(
                QString::fromLatin1(serviceName), path,
                QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
            propertiesCall << QString::fromLatin1(accessPointInterface);
            auto *propertiesWatcher = m_bus->call(propertiesCall, this);
            connect(propertiesWatcher, &NetworkBusCall::finished, this,
                    [this, generation, refreshGeneration, accessPointRefreshGeneration,
                     path](NetworkBusCall *apWatcher) {
                if (generation == m_generation && refreshGeneration == m_refreshGeneration
                    && accessPointRefreshGeneration == m_accessPointRefreshGeneration
                    && m_running) {
                    const QDBusMessage apReply = apWatcher->reply();
                    if (apReply.type() != QDBusMessage::ErrorMessage
                        && !apReply.arguments().isEmpty()) {
                        const QVariantMap properties = propertyMapFromDbus(
                            apReply.arguments().constFirst());
                        m_state.upsertAccessPoint(path, properties);
                    }
                    if (--m_pendingAccessPointProperties == 0) {
                        m_snapshot = m_state.snapshot();
                        m_snapshot.wifiScanning = m_scanState.active();
                        publishReconciledSnapshot();
                        rebuildPropertyWatchers();
                    }
                }
                apWatcher->deleteLater();
            });
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::refreshAccessPoint(const QString &objectPath)
{
    if (!m_running || objectPath.isEmpty() || m_wifiDevicePath.isEmpty())
        return;
    const quint64 generation = m_generation;
    const quint64 refreshGeneration = m_refreshGeneration;
    const quint64 accessPointRefreshGeneration = m_accessPointRefreshGeneration;
    const QString wifiDevicePath = m_wifiDevicePath;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(serviceName), objectPath,
        QString::fromLatin1(propertiesInterface), QStringLiteral("GetAll"));
    call << QString::fromLatin1(accessPointInterface);
    auto *watcher = m_bus->call(call, this);
    connect(watcher, &NetworkBusCall::finished, this,
            [this, generation, refreshGeneration, accessPointRefreshGeneration, wifiDevicePath,
             objectPath](NetworkBusCall *finished) {
        if (generation == m_generation && refreshGeneration == m_refreshGeneration
            && accessPointRefreshGeneration == m_accessPointRefreshGeneration
            && wifiDevicePath == m_wifiDevicePath && m_running) {
            const QDBusMessage reply = finished->reply();
            if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty()) {
                m_state.upsertAccessPoint(
                    objectPath, propertyMapFromDbus(reply.arguments().constFirst()));
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                publishReconciledSnapshot();
                rebuildPropertyWatchers();
            }
        }
        finished->deleteLater();
    });
}

void NetworkManagerBackend::managerPropertiesChanged(const QString &interfaceName,
                                                     const QVariantMap &changed,
                                                     const QStringList &invalidated)
{
    if (!m_running || interfaceName != QString::fromLatin1(managerInterface))
        return;
    Q_UNUSED(invalidated)
    for (auto it = changed.constBegin(); it != changed.constEnd(); ++it)
        m_managerProperties.insert(it.key(), it.value());
    refreshDevices();
}

void NetworkManagerBackend::deviceAdded()
{
    probe();
}

void NetworkManagerBackend::deviceRemoved(const QString &path)
{
    m_state.removeDevice(path);
    if (path == m_wifiDevicePath) {
        ++m_accessPointRefreshGeneration;
        m_scanState.invalidate();
        if (m_scanCooldownTimer)
            m_scanCooldownTimer->stop();
        m_state.clearAccessPoints();
        m_wifiDevicePath.clear();
        m_activeAccessPointPath.clear();
        m_snapshot = m_state.snapshot();
        m_snapshot.wifiScanning = false;
        publishReconciledSnapshot();
    }
    probe();
}

void NetworkManagerBackend::rebuildPropertyWatchers()
{
    for (NetworkPropertyWatcher *watcher : std::as_const(m_propertyWatchers)) {
        // Defer destruction while a signal handler is still on the stack.
        watcher->disconnect(this);
        watcher->deleteLater();
    }
    m_propertyWatchers.clear();
    if (!m_running)
        return;
    QStringList paths = m_deviceProperties.keys();
    paths.append(m_activeConnectionPath);
    paths.append(m_state.primaryIpv4Config().objectPath);
    paths.append(m_state.primaryIpv6Config().objectPath);
    paths.append(m_state.primaryProfilePath());
    for (auto it = m_state.accessPoints().cbegin(); it != m_state.accessPoints().cend(); ++it)
        paths.append(it.key());
    paths.removeDuplicates();
    for (const QString &path : paths) {
        if (path.isEmpty())
            continue;
        auto *watcher = new NetworkPropertyWatcher(path, this);
        connect(watcher, &NetworkPropertyWatcher::propertiesUpdated, this,
                [this](const QString &path, const QString &interfaceName,
                       const QVariantMap &changed, const QStringList &invalidated) {
            if (!m_running)
                return;
            if (interfaceName == QString::fromLatin1(wiredInterface)) {
                if (path != m_state.primaryDevicePath())
                    return;
                ++m_wiredPropertiesRequestId;
                m_state.updateDeviceProperties(path, interfaceName, changed, invalidated);
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                publishReconciledSnapshot();
                if (!invalidated.isEmpty())
                    refreshWiredProperties(path);
                return;
            }
            const bool isIpv4Config = interfaceName == QString::fromLatin1(ip4ConfigInterface);
            const bool isIpv6Config = interfaceName == QString::fromLatin1(ip6ConfigInterface);
            if (isIpv4Config || isIpv6Config) {
                const bool relevantChanged = changed.contains(QStringLiteral("AddressData"))
                    || changed.contains(QStringLiteral("Gateway"))
                    || changed.contains(QStringLiteral("NameserverData"))
                    || changed.contains(QStringLiteral("DnsPriority"));
                const bool relevantInvalidated = invalidated.contains(
                    QStringLiteral("AddressData"))
                    || invalidated.contains(QStringLiteral("Gateway"))
                    || invalidated.contains(QStringLiteral("NameserverData"))
                    || invalidated.contains(QStringLiteral("DnsPriority"));
                if (!relevantChanged && !relevantInvalidated)
                    return;
                if (!m_state.updatePrimaryIpConfigProperties(path, interfaceName,
                                                              changed, invalidated))
                    return;
                if (isIpv4Config)
                    ++m_ipv4ConfigRequestId;
                else
                    ++m_ipv6ConfigRequestId;
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                publishReconciledSnapshot();
                refreshPrimaryIpConfig(isIpv4Config);
                return;
            }
            if (interfaceName == QString::fromLatin1(deviceInterface)
                || interfaceName == QString::fromLatin1(wirelessInterface)) {
                m_state.updateDeviceProperties(path, interfaceName, changed, invalidated);
                if (interfaceName == QString::fromLatin1(wirelessInterface)
                    && changed.contains(QStringLiteral("LastScan"))) {
                    if (m_scanState.lastScanAdvanced(
                            m_generation, path,
                            changed.value(QStringLiteral("LastScan")).toLongLong(),
                            m_scanClock.elapsed())) {
                        if (m_scanCooldownTimer) {
                            m_scanCooldownTimer->stop();
                            m_scanCooldownTimer->start(3000);
                        }
                    }
                }
                if (interfaceName == QString::fromLatin1(wirelessInterface)
                    && changed.contains(QStringLiteral("ActiveAccessPoint"))) {
                    const QString activePath = objectPathString(
                        changed.value(QStringLiteral("ActiveAccessPoint")));
                    if (!activePath.isEmpty() && activePath != QLatin1String("/"))
                        refreshAccessPoint(activePath);
                }
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                publishReconciledSnapshot();
                if (!invalidated.isEmpty())
                    refreshDevices();
                return;
            }
            if (interfaceName == QString::fromLatin1(activeConnectionInterface)
                && path == m_activeConnectionPath) {
                const QString oldDevicePath = m_state.primaryDevicePath();
                const QString oldIpv4Path = m_state.primaryIpv4Config().objectPath;
                const QString oldIpv6Path = m_state.primaryIpv6Config().objectPath;
                const QString oldProfilePath = m_state.primaryProfilePath();
                m_state.updatePrimaryProperties(changed, invalidated);
                const bool profileChanged = oldProfilePath != m_state.primaryProfilePath();
                if (profileChanged) {
                    ++m_profileRequestId;
                    rebuildPropertyWatchers();
                }
                if (!invalidated.isEmpty() || changed.contains(QStringLiteral("State"))) {
                    refreshActiveConnection(path);
                    return;
                }
                const bool deviceChanged = oldDevicePath != m_state.primaryDevicePath();
                const bool ipv4Changed = oldIpv4Path != m_state.primaryIpv4Config().objectPath;
                const bool ipv6Changed = oldIpv6Path != m_state.primaryIpv6Config().objectPath;
                reconcileSelectedWifiDevice();
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                if (ipv4Changed || ipv6Changed)
                    rebuildPropertyWatchers();
                publishReconciledSnapshot();
                if (deviceChanged || ipv4Changed || ipv6Changed)
                    refreshPrimaryRuntimeDetails(deviceChanged, ipv4Changed, ipv6Changed);
                if (profileChanged)
                    refreshPrimaryConnectionProfile();
                return;
            }
            if (interfaceName == QString::fromLatin1(settingsConnectionInterface)
                && path == m_state.primaryProfilePath()) {
                refreshPrimaryConnectionProfile();
                return;
            }
            if (interfaceName == QString::fromLatin1(accessPointInterface)) {
                m_state.updateAccessPoint(path, changed, invalidated);
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                publishReconciledSnapshot();
                if (!invalidated.isEmpty())
                    refreshAccessPoints();
            }
        });
        connect(watcher, &NetworkPropertyWatcher::accessPointAddedSignal, this,
                [this](const QString &point) { refreshAccessPoint(point); });
        connect(watcher, &NetworkPropertyWatcher::accessPointRemovedSignal, this,
                [this](const QString &point) {
            ++m_accessPointRefreshGeneration;
            m_state.removeAccessPoint(point);
            m_snapshot = m_state.snapshot();
            m_snapshot.wifiScanning = m_scanState.active();
            publishReconciledSnapshot();
            rebuildPropertyWatchers();
        });
        if (watcher->path == m_state.primaryProfilePath()) {
            connect(watcher, &NetworkPropertyWatcher::profileUpdatedSignal, this,
                    [this](const QString &profilePath) {
                if (profilePath == m_state.primaryProfilePath())
                    refreshPrimaryConnectionProfile();
            });
            connect(watcher, &NetworkPropertyWatcher::profileRemovedSignal, this,
                    [this](const QString &profilePath) {
                if (profilePath != m_state.primaryProfilePath())
                    return;
                ++m_profileRequestId;
                m_state.invalidatePrimaryProfile();
                m_snapshot = m_state.snapshot();
                m_snapshot.wifiScanning = m_scanState.active();
                publishReconciledSnapshot();
            });
        }
        m_propertyWatchers.append(watcher);
    }
}

void NetworkManagerBackend::publishUnavailable()
{
    quint64 dnsRequestId = 0;
    const NetworkDnsAuthorityLossResult dnsResult = takeDnsAuthorityLossResult(dnsRequestId);
    ++m_generation;
    ++m_accessPointRefreshGeneration;
    m_managerProperties.clear();
    m_deviceProperties.clear();
    m_wifiDevicePath.clear();
    m_activeAccessPointPath.clear();
    m_activeConnectionPath.clear();
    m_state.reset();
    m_scanState.invalidate();
    m_haveTrafficSample = false;
    m_trafficInterface.clear();
    rebuildPropertyWatchers();
    m_snapshot = {};
    if (m_callbacks.snapshotChanged)
        m_callbacks.snapshotChanged(m_snapshot);
    if (dnsResult.shouldComplete && dnsRequestId != 0 && m_callbacks.operationFinished) {
        NetworkOperationResult result;
        result.kind = NetworkOperationKind::DnsConfiguration;
        result.requestId = dnsRequestId;
        result.success = dnsResult.outcome == NetworkDnsOutcome::Applied;
        result.error = dnsResult.error;
        result.dnsOutcome = dnsResult.outcome;
        result.dnsAuthorityCurrent = dnsResult.dnsAuthorityCurrent;
        m_callbacks.operationFinished(std::move(result));
    }
}

void NetworkManagerBackend::publishFromProperties(const QVariantMap &properties)
{
    if (!m_running)
        return;
    m_managerProperties = properties;
    refreshDevices();
}

void NetworkManagerBackend::publishReconciledSnapshot()
{
    if (!m_running || !m_callbacks.snapshotChanged)
        return;
    m_snapshot.daemonAvailable = true;
    m_callbacks.snapshotChanged(m_snapshot);
}

void NetworkManagerBackend::sampleTraffic()
{
    if (!m_running || m_snapshot.interfaceName.isEmpty() || !m_callbacks.snapshotChanged)
        return;
    const QString interfaceName = m_snapshot.interfaceName;
    if (m_trafficInterface != interfaceName) {
        m_trafficInterface = interfaceName;
        m_haveTrafficSample = false;
        m_previousRx = 0;
        m_previousTx = 0;
        m_trafficClock.restart();
    }
    QFile rxFile(QStringLiteral("/sys/class/net/%1/statistics/rx_bytes").arg(interfaceName));
    QFile txFile(QStringLiteral("/sys/class/net/%1/statistics/tx_bytes").arg(interfaceName));
    if (!rxFile.open(QIODevice::ReadOnly) || !txFile.open(QIODevice::ReadOnly))
        return;
    bool rxOk = false;
    bool txOk = false;
    const quint64 rx = rxFile.readAll().trimmed().toULongLong(&rxOk);
    const quint64 tx = txFile.readAll().trimmed().toULongLong(&txOk);
    const qint64 elapsed = m_trafficClock.restart();
    if (!rxOk || !txOk || elapsed <= 0 || !m_haveTrafficSample
        || rx < m_previousRx || tx < m_previousTx) {
        m_previousRx = rx;
        m_previousTx = tx;
        m_haveTrafficSample = rxOk && txOk;
        m_snapshot.downloadBytesPerSecond = 0;
        m_snapshot.uploadBytesPerSecond = 0;
        m_callbacks.snapshotChanged(m_snapshot);
        return;
    }
    m_snapshot.downloadBytesPerSecond = (rx - m_previousRx) * 1000 / elapsed;
    m_snapshot.uploadBytesPerSecond = (tx - m_previousTx) * 1000 / elapsed;
    m_previousRx = rx;
    m_previousTx = tx;
    m_callbacks.snapshotChanged(m_snapshot);
}

} // namespace Astrea::System

#include "NetworkManagerBackend.moc"
