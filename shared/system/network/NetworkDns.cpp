#include "system/network/NetworkDns.hpp"
#include <astrea_system_backend/src/network_dns.cxx.h>

#include <QDBusArgument>
#include <QDBusVariant>
#include <QHostAddress>
#include <vector>

namespace Astrea::System {
namespace {

static_assert(static_cast<int>(NetworkDnsMode::Automatic) == static_cast<int>(RustDns::Mode::Automatic));
static_assert(static_cast<int>(NetworkDnsMode::Custom) == static_cast<int>(RustDns::Mode::Custom));
static_assert(static_cast<int>(NetworkDnsMode::Advanced) == static_cast<int>(RustDns::Mode::Advanced));
static_assert(static_cast<int>(NetworkDnsOutcome::Applied) == static_cast<int>(RustDns::Outcome::Applied));
static_assert(static_cast<int>(NetworkDnsOutcome::SavedNeedsReconnect) == static_cast<int>(RustDns::Outcome::SavedNeedsReconnect));
static_assert(static_cast<int>(NetworkDnsOutcome::Conflict) == static_cast<int>(RustDns::Outcome::Conflict));
static_assert(static_cast<int>(NetworkDnsOutcome::Failed) == static_cast<int>(RustDns::Outcome::Failed));
static_assert(static_cast<int>(NetworkDnsOutcome::Indeterminate) == static_cast<int>(RustDns::Outcome::Indeterminate));
static_assert(static_cast<int>(NetworkDnsProfileReadDecision::Proceed) == static_cast<int>(RustDns::ReadDecision::Proceed));
static_assert(static_cast<int>(NetworkDnsProfileReadDecision::Retry) == static_cast<int>(RustDns::ReadDecision::Retry));
static_assert(static_cast<int>(NetworkDnsProfileReadDecision::Conflict) == static_cast<int>(RustDns::ReadDecision::Conflict));
static_assert(static_cast<int>(NetworkDnsProfileReadDecision::Failed) == static_cast<int>(RustDns::ReadDecision::Failed));
static_assert(static_cast<int>(NetworkDnsUpdateDisposition::Conflict) == static_cast<int>(RustDns::UpdateDisposition::Conflict));
static_assert(static_cast<int>(NetworkDnsUpdateDisposition::Rejected) == static_cast<int>(RustDns::UpdateDisposition::Rejected));
static_assert(static_cast<int>(NetworkDnsUpdateDisposition::Verify) == static_cast<int>(RustDns::UpdateDisposition::Verify));
static_assert(static_cast<int>(NetworkDnsPersistenceDecision::Confirmed) == static_cast<int>(RustDns::PersistenceDecision::Confirmed));
static_assert(static_cast<int>(NetworkDnsPersistenceDecision::Failed) == static_cast<int>(RustDns::PersistenceDecision::Failed));
static_assert(static_cast<int>(NetworkDnsPersistenceDecision::Conflict) == static_cast<int>(RustDns::PersistenceDecision::Conflict));
static_assert(static_cast<int>(NetworkDnsPersistenceDecision::Indeterminate) == static_cast<int>(RustDns::PersistenceDecision::Indeterminate));
static_assert(static_cast<int>(NetworkDnsTransactionPhase::Idle) == static_cast<int>(RustDns::Phase::Idle));
static_assert(static_cast<int>(NetworkDnsTransactionPhase::Preparing) == static_cast<int>(RustDns::Phase::Preparing));
static_assert(static_cast<int>(NetworkDnsTransactionPhase::Persisting) == static_cast<int>(RustDns::Phase::Persisting));
static_assert(static_cast<int>(NetworkDnsTransactionPhase::VerifyingPersistence) == static_cast<int>(RustDns::Phase::VerifyingPersistence));
static_assert(static_cast<int>(NetworkDnsTransactionPhase::ApplyingRuntime) == static_cast<int>(RustDns::Phase::ApplyingRuntime));


QVariant unwrap(QVariant value)
{
    while (value.metaType() == QMetaType::fromType<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value;
}

bool decodeDnsData(const QVariant &value, QStringList *servers)
{
    const QVariant unwrapped = unwrap(value);
    if (unwrapped.metaType() == QMetaType::fromType<QStringList>()) {
        *servers = unwrapped.toStringList();
        return true;
    }
    if (unwrapped.metaType() == QMetaType::fromType<QVariantList>()) {
        for (const QVariant &item : unwrapped.toList()) {
            const QVariant server = unwrap(item);
            if (server.metaType() != QMetaType::fromType<QString>())
                return false;
            servers->append(server.toString());
        }
        return true;
    }
    if (unwrapped.metaType() == QMetaType::fromType<QDBusArgument>()) {
        QDBusArgument argument = unwrapped.value<QDBusArgument>();
        if (argument.currentType() != QDBusArgument::ArrayType)
            return false;
        argument.beginArray();
        while (!argument.atEnd()) {
            QString server;
            argument >> server;
            servers->append(server);
        }
        argument.endArray();
        return true;
    }
    return false;
}

RustDns::Family inspectFamily(const QVariantMap &family, QAbstractSocket::NetworkLayerProtocol protocol)
{
    RustDns::Family result;
    result.method = unwrap(family.value(QStringLiteral("method"))).toString();
    result.valid_data = true;
    result.valid_ignore = true;

    const QString dnsDataKey = QStringLiteral("dns-data");
    result.has_data = family.contains(dnsDataKey);
    if (result.has_data) {
        QStringList decoded;
        result.valid_data = decodeDnsData(family.value(dnsDataKey), &decoded);
        if (result.valid_data && !decoded.isEmpty()) {
            const NetworkDnsValidation canonical = canonicalizeDnsServers(decoded);
            if (!canonical.valid || canonical.servers.size() != decoded.size()) {
                result.valid_data = false;
            } else {
                for (const QString &server : canonical.servers) {
                    QHostAddress address;
                    if (!address.setAddress(server) || address.protocol() != protocol) {
                        result.valid_data = false;
                        break;
                    }
                    result.servers.append(address.toString());
                }
            }
        }
    }

    const QString ignoreKey = QStringLiteral("ignore-auto-dns");
    if (family.contains(ignoreKey)) {
        const QVariant value = unwrap(family.value(ignoreKey));
        if (value.metaType() == QMetaType::fromType<bool>())
            result.ignore_automatic = value.toBool();
        else
            result.valid_ignore = false;
    }
    result.legacy = family.contains(QStringLiteral("dns"));
    return result;
}

} // namespace

NetworkDnsProjection projectDns(const NetworkConnectionSettings &settings)
{
    const auto v4 = inspectFamily(settings.sections.value(QStringLiteral("ipv4")), QAbstractSocket::IPv4Protocol);
    const auto v6 = inspectFamily(settings.sections.value(QStringLiteral("ipv6")), QAbstractSocket::IPv6Protocol);
    auto projection = RustDns::project(v4, v6);
    return {static_cast<NetworkDnsMode>(projection.mode), std::move(projection.ipv4),
            std::move(projection.ipv6), projection.editable};
}

NetworkDnsValidation canonicalizeDnsServers(const QStringList &servers)
{
    std::vector<RustDns::Address> parsed;
    parsed.reserve(servers.size());
    for (const QString &raw : servers) {
        const QString trimmed = raw.trimmed();
        if (trimmed.isEmpty())
            continue;
        QHostAddress address;
        if (!address.setAddress(trimmed)) {
            parsed.push_back({{}, 0});
            break;
        }
        const auto family = address.protocol() == QAbstractSocket::IPv4Protocol ? 4
            : address.protocol() == QAbstractSocket::IPv6Protocol ? 6 : 255;
        parsed.push_back({address.toString(), static_cast<uint8_t>(family)});
    }
    auto result = RustDns::validate({parsed.data(), parsed.size()});
    return {result.valid, std::move(result.servers), std::move(result.ipv4),
            std::move(result.ipv6), std::move(result.error)};
}

NetworkDnsPatchResult patchDnsSettings(const NetworkConnectionSettings &settings,
                                       NetworkDnsMode mode,
                                       const QStringList &servers)
{
    NetworkDnsPatchResult result;
    result.settings = settings;
    if (mode == NetworkDnsMode::Advanced) {
        result.error = QStringLiteral("Choose Automatic or Custom DNS to apply settings");
        return result;
    }

    NetworkDnsValidation canonical;
    if (mode == NetworkDnsMode::Custom) {
        canonical = canonicalizeDnsServers(servers);
        if (!canonical.valid) {
            result.error = canonical.error;
            return result;
        }
    }

    QVariantMap ipv4 = settings.sections.value(QStringLiteral("ipv4"));
    QVariantMap ipv6 = settings.sections.value(QStringLiteral("ipv6"));
    const auto v4 = inspectFamily(ipv4, QAbstractSocket::IPv4Protocol);
    const auto v6 = inspectFamily(ipv6, QAbstractSocket::IPv6Protocol);
    const auto policy = RustDns::patch_policy(v4, v6, static_cast<RustDns::Mode>(mode),
        !canonical.ipv4Servers.isEmpty(), !canonical.ipv6Servers.isEmpty());
    if (!policy.error.isEmpty()) {
        result.error = policy.error;
        return result;
    }

    const auto patchFamily = [mode](QVariantMap *family, bool capable,
                                    const QStringList &familyServers) {
        if (!capable)
            return;
        family->insert(QStringLiteral("ignore-auto-dns"), mode == NetworkDnsMode::Custom);
        family->remove(QStringLiteral("dns"));
        if (mode == NetworkDnsMode::Automatic) {
            family->remove(QStringLiteral("dns-data"));
        } else {
            family->insert(QStringLiteral("dns-data"), familyServers);
        }
    };
    patchFamily(&ipv4, policy.patch_v4, canonical.ipv4Servers);
    patchFamily(&ipv6, policy.patch_v6, canonical.ipv6Servers);
    result.settings.sections.insert(QStringLiteral("ipv4"), std::move(ipv4));
    result.settings.sections.insert(QStringLiteral("ipv6"), std::move(ipv6));
    result.valid = true;
    return result;
}

NetworkDnsReapplyPayload prepareDnsReapply(const NetworkConnectionSettings &appliedSettings,
                                           quint64 appliedVersionId,
                                           const NetworkDnsIntent &intent)
{
    NetworkDnsReapplyPayload result;
    if (appliedVersionId == 0) {
        result.error = QStringLiteral("The active connection version is unavailable");
        return result;
    }
    const NetworkDnsPatchResult patch = patchDnsSettings(
        appliedSettings, intent.mode, intent.ipv4Servers + intent.ipv6Servers);
    if (!patch.valid) {
        result.error = patch.error;
        return result;
    }
    result.valid = true;
    result.settings = patch.settings;
    result.appliedVersionId = appliedVersionId;
    return result;
}

QList<QVariant> dnsReapplyArguments(const NetworkDnsReapplyPayload &payload)
{
    return {QVariant::fromValue(payload.settings),
            QVariant::fromValue<qulonglong>(
                static_cast<qulonglong>(payload.appliedVersionId)),
            QVariant::fromValue<quint32>(0)};
}

NetworkDnsAuthorityLossResult dnsAuthorityLossResult(NetworkDnsTransactionPhase phase)
{
    auto result = RustDns::authority_loss(static_cast<RustDns::Phase>(phase));
    return {result.complete, static_cast<NetworkDnsOutcome>(result.outcome),
            std::move(result.error), false};
}

NetworkDnsTransactionPhase dnsTransactionPhaseAfterTerminalResult()
{
    return NetworkDnsTransactionPhase::Idle;
}

NetworkDnsProfileReadDecision dnsProfileReadDecision(bool firstVersionAvailable,
                                                     bool settingsAvailable,
                                                     bool secondVersionAvailable,
                                                     quint64 firstVersion,
                                                     quint64 secondVersion,
                                                     int attempt,
                                                     int maximumAttempts)
{
    return static_cast<NetworkDnsProfileReadDecision>(RustDns::read_decision(
        firstVersionAvailable, settingsAvailable, secondVersionAvailable,
        firstVersion, secondVersion, attempt, maximumAttempts));
}

NetworkDnsUpdateDisposition dnsUpdateErrorDisposition(const QString &errorName)
{
    return static_cast<NetworkDnsUpdateDisposition>(RustDns::update_disposition(errorName));
}

NetworkDnsPersistenceDecision dnsPersistenceDecision(
    bool profileAvailable, const NetworkDnsProjection &projection,
    quint64 observedVersionId, const NetworkDnsIntent &intent)
{
    const bool matches = projection.mode == intent.mode
        && projection.configuredIpv4DnsServers == intent.ipv4Servers
        && projection.configuredIpv6DnsServers == intent.ipv6Servers;
    return static_cast<NetworkDnsPersistenceDecision>(RustDns::persistence(
        profileAvailable, matches, observedVersionId, intent.preCommitProfileVersionId));
}

bool sameNetworkDnsOperationIdentity(const NetworkDnsOperationIdentity &captured,
                                     const NetworkDnsOperationIdentity &current)
{
    const auto convert = [](const NetworkDnsOperationIdentity &id) -> RustDns::Identity {
        return {id.running, id.daemonGeneration, id.refreshGeneration, id.primaryEpoch,
                id.requestId, id.activeConnectionPath, id.profilePath, id.devicePath};
    };
    return RustDns::same_identity(convert(captured), convert(current));
}

QDBusArgument &operator<<(QDBusArgument &argument,
                          const NetworkConnectionSettings &settings)
{
    argument.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QVariantMap>());
    for (auto it = settings.sections.cbegin(); it != settings.sections.cend(); ++it) {
        argument.beginMapEntry();
        argument << it.key() << it.value();
        argument.endMapEntry();
    }
    argument.endMap();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument,
                                NetworkConnectionSettings &settings)
{
    settings.sections.clear();
    argument.beginMap();
    while (!argument.atEnd()) {
        QString name;
        QVariantMap values;
        argument.beginMapEntry();
        argument >> name >> values;
        argument.endMapEntry();
        settings.sections.insert(std::move(name), std::move(values));
    }
    argument.endMap();
    return argument;
}

} // namespace Astrea::System
