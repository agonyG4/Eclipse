//! Versioned DNS transactions, authorization checkpoints and ambiguous-write verification.
use super::{
    Connection, DEVICE, PROFILE, Properties, QtThread, Reply, Settings, TIMEOUT, VERSION_CONFLICT,
    coherent_profile, connection, error_details,
};
use cxx_qt::CxxQtType;
use cxx_qt_lib::{QString, QStringList};
use futures::{FutureExt, pin_mut, select};
use std::future::Future;
use zbus::zvariant::{OwnedValue, Value};

// Do not reconstruct a connection from QVariant values: retain its exact D-Bus
// signatures and change only the three DNS properties that the UI owns.
fn patch_settings(
    settings: &mut Settings,
    mode: i32,
    ipv4: &[String],
    ipv6: &[String],
) -> zbus::Result<()> {
    let fail = |message: &str| zbus::Error::Failure(message.to_owned());
    if !matches!(mode, 0 | 1) || (mode == 1 && ipv4.is_empty() && ipv6.is_empty()) {
        return Err(fail("Invalid DNS patch"));
    }
    let mut capable_count = 0;
    for (family, servers) in [("ipv4", ipv4), ("ipv6", ipv6)] {
        let properties = settings
            .get_mut(family)
            .ok_or_else(|| fail("Missing IP family"))?;
        let method = properties
            .get("method")
            .and_then(|value| <&str>::try_from(value).ok())
            .unwrap_or("");
        match method {
            "auto" | "manual" | "dhcp" => {
                capable_count += 1;
                properties.insert("ignore-auto-dns".into(), OwnedValue::from(mode == 1));
                properties.remove("dns");
                if mode == 0 {
                    properties.remove("dns-data");
                } else {
                    properties.insert(
                        "dns-data".into(),
                        OwnedValue::try_from(Value::from(servers.to_vec()))?,
                    );
                }
            }
            "disabled" | "ignore" | "link-local" | "shared" if servers.is_empty() => {}
            _ => return Err(fail("Unsupported DNS IP family")),
        }
    }
    if capable_count == 0 {
        return Err(fail("No DNS-capable IP family"));
    }
    Ok(())
}

use crate::network_dns::{
    self as dns,
    ffi::{Family, Mode, Outcome, PersistenceDecision, Phase, UpdateDisposition},
};

pub(super) struct DnsTransaction {
    pub(super) id: u64,
    pub(super) serial: u64,
    pub(super) generation: u64,
    pub(super) owner: String,
    pub(super) profile: String,
    pub(super) device: String,
    pub(super) mode: i32,
    pub(super) ipv4: Vec<String>,
    pub(super) ipv6: Vec<String>,
}

pub(super) struct DnsResult(pub(super) Outcome, pub(super) String);
impl DnsResult {
    fn new(outcome: Outcome) -> Self {
        Self(outcome, String::new())
    }
    fn failed(message: impl Into<String>) -> Self {
        Self(Outcome::Failed, message.into())
    }
    fn indeterminate() -> Self {
        Self(Outcome::Indeterminate, "Astrea could not confirm whether the DNS settings were saved. Reload the current connection settings before trying again.".into())
    }
}

async fn bounded<T>(operation: impl Future<Output = zbus::Result<T>>) -> zbus::Result<T> {
    let operation = operation.fuse();
    let timer = FutureExt::fuse(smol::Timer::after(TIMEOUT));
    pin_mut!(operation, timer);
    select! {
        result = operation => result,
        _ = timer => Err(zbus::Error::Failure("NetworkManager request timed out".into())),
    }
}

fn dns_error_name(error: zbus::Error) -> QString {
    if matches!(&error, zbus::Error::Failure(message) if message == "NetworkManager request timed out")
    {
        return QString::from("org.freedesktop.DBus.Error.Timeout");
    }
    QString::from(error_details(error).0.as_str())
}

impl DnsTransaction {
    async fn authorize(&self, thread: &QtThread, phase: Phase) -> bool {
        let (send, receive) = async_channel::bounded(1);
        let (id, serial, generation) = (self.id, self.serial, self.generation);
        if thread
            .queue(move |mut bus| {
                if bus.rust().request_generation != generation || bus.rust().dns_serial != serial {
                    return;
                }
                bus.as_mut().rust_mut().dns_permission = Some((id, send));
                bus.as_mut().dns_checkpoint(id, phase.repr);
                // Direct Qt connections must decide synchronously; fail closed otherwise.
                bus.as_mut().rust_mut().dns_permission.take();
            })
            .is_err()
        {
            return false;
        }
        receive.recv().await.unwrap_or(false)
    }
    pub(super) async fn run(
        &self,
        slot: &smol::lock::Mutex<Option<Connection>>,
        thread: &QtThread,
    ) -> DnsResult {
        if !self.authorize(thread, Phase::Preparing).await {
            return DnsResult::new(Outcome::Conflict);
        }
        let conn = match bounded(connection(slot)).await {
            Ok(conn) => conn,
            Err(_) => return DnsResult::failed("Could not connect to NetworkManager"),
        };
        let (mut settings, version) =
            match bounded(coherent_profile(&conn, &self.owner, &self.profile)).await {
                Ok(Reply::Coherent(settings, version)) => (settings, version),
                Err(error) if dns_error_name(error.clone()) == QString::from(VERSION_CONFLICT) => {
                    return DnsResult::new(Outcome::Conflict);
                }
                _ => return DnsResult::failed("Could not read a consistent DNS profile"),
            };
        if let Err(error) = patch_settings(&mut settings, self.mode, &self.ipv4, &self.ipv6) {
            return DnsResult::failed(error.to_string());
        }
        if !self.authorize(thread, Phase::Persisting).await {
            return DnsResult::new(Outcome::Conflict);
        }
        let args = Properties::from([("version-id".into(), OwnedValue::from(version))]);
        let persisted = bounded(conn.call_method(
            Some(self.owner.as_str()),
            self.profile.as_str(),
            Some(PROFILE),
            "Update2",
            &(settings, 1u32, args),
        ))
        .await;
        if let Err(error) = persisted {
            let name = dns_error_name(error);
            match dns::update_disposition(&name) {
                UpdateDisposition::Conflict => return DnsResult::new(Outcome::Conflict),
                UpdateDisposition::Verify => {
                    if !self.authorize(thread, Phase::VerifyingPersistence).await {
                        return DnsResult::indeterminate();
                    }
                    let decision =
                        match bounded(coherent_profile(&conn, &self.owner, &self.profile)).await {
                            Ok(Reply::Coherent(observed, observed_version)) => {
                                let projection = dns::project(
                                    &dns_family(&observed, true),
                                    &dns_family(&observed, false),
                                );
                                let expected = if self.mode == 0 {
                                    Mode::Automatic
                                } else {
                                    Mode::Custom
                                };
                                let matches = projection.mode == expected
                                    && projection
                                        .ipv4
                                        .iter()
                                        .map(String::from)
                                        .eq(self.ipv4.iter().cloned())
                                    && projection
                                        .ipv6
                                        .iter()
                                        .map(String::from)
                                        .eq(self.ipv6.iter().cloned());
                                dns::persistence(true, matches, observed_version, version)
                            }
                            _ => PersistenceDecision::Indeterminate,
                        };
                    match decision {
                        PersistenceDecision::Confirmed => {}
                        PersistenceDecision::Failed => {
                            return DnsResult::failed("Could not save DNS settings");
                        }
                        PersistenceDecision::Conflict => return DnsResult::new(Outcome::Conflict),
                        _ => return DnsResult::indeterminate(),
                    }
                }
                _ => {
                    let name = String::from(&name).to_ascii_lowercase();
                    return DnsResult::failed(
                        if name.contains("accessdenied") || name.contains("permission") {
                            "Permission was denied while saving DNS settings"
                        } else {
                            "Could not save DNS settings"
                        },
                    );
                }
            }
        }
        if !self.authorize(thread, Phase::ApplyingRuntime).await {
            return DnsResult::new(Outcome::SavedNeedsReconnect);
        }
        let applied = bounded(conn.call_method(
            Some(self.owner.as_str()),
            self.device.as_str(),
            Some(DEVICE),
            "GetAppliedConnection",
            &(0u32,),
        ))
        .await;
        let Ok(applied) = applied else {
            return DnsResult::new(Outcome::SavedNeedsReconnect);
        };
        let Ok((mut settings, version)) = applied.body().deserialize::<(Settings, u64)>() else {
            return DnsResult::new(Outcome::SavedNeedsReconnect);
        };
        if version == 0 || patch_settings(&mut settings, self.mode, &self.ipv4, &self.ipv6).is_err()
        {
            return DnsResult::new(Outcome::SavedNeedsReconnect);
        }
        // Check the current connection again immediately before the runtime write.
        if !self.authorize(thread, Phase::ApplyingRuntime).await {
            return DnsResult::new(Outcome::SavedNeedsReconnect);
        }
        let result = bounded(conn.call_method(
            Some(self.owner.as_str()),
            self.device.as_str(),
            Some(DEVICE),
            "Reapply",
            &(settings, version, 0u32),
        ))
        .await;
        DnsResult::new(if result.is_ok() {
            Outcome::Applied
        } else {
            Outcome::SavedNeedsReconnect
        })
    }
}

fn dns_family(settings: &Settings, ipv4: bool) -> Family {
    let props = settings.get(if ipv4 { "ipv4" } else { "ipv6" });
    let get = |key: &str| props.and_then(|p| p.get(key));
    let method = get("method")
        .and_then(|v| <&str>::try_from(v).ok())
        .unwrap_or("");
    let data = get("dns-data");
    let ignore = get("ignore-auto-dns");
    let mut family = Family {
        method: QString::from(method),
        has_data: data.is_some(),
        valid_data: true,
        ignore_automatic: ignore.and_then(|v| bool::try_from(v).ok()).unwrap_or(false),
        valid_ignore: ignore.is_none_or(|v| bool::try_from(v).is_ok()),
        servers: QStringList::default(),
        legacy: get("dns").is_some(),
    };
    if let Some(data) = data {
        let Ok(array) = <&zbus::zvariant::Array<'_>>::try_from(data) else {
            family.valid_data = false;
            return family;
        };
        if array.element_signature() != &zbus::zvariant::Signature::Str {
            family.valid_data = false;
            return family;
        }
        let mut seen = std::collections::HashSet::new();
        for item in array.inner() {
            let Value::Str(text) = item else {
                family.valid_data = false;
                break;
            };
            let raw = text.as_str();
            let canonical = if ipv4 {
                raw.parse::<std::net::Ipv4Addr>()
                    .ok()
                    .map(|ip| ip.to_string())
            } else {
                let (address, scope) = raw
                    .split_once('%')
                    .map_or((raw, None), |(a, s)| (a, Some(s)));
                address
                    .parse::<std::net::Ipv6Addr>()
                    .ok()
                    .map(|ip| match scope {
                        Some(scope) if !scope.is_empty() => format!("{ip}%{scope}"),
                        _ => ip.to_string(),
                    })
            };
            let Some(canonical) = canonical else {
                family.valid_data = false;
                break;
            };
            if !seen.insert(canonical.clone()) {
                family.valid_data = false;
                break;
            }
            family.servers.append(QString::from(canonical.as_str()));
        }
    }
    family
}
