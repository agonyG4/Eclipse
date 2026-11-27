//! NetworkManager DNS policy, separate from Qt's typed D-Bus wire representation.
use cxx_qt_lib::{QString, QStringList};

#[cxx::bridge(namespace = "Astrea::System::RustDns")]
pub(crate) mod ffi {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        #[namespace = ""]
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        #[namespace = ""]
        type QStringList = cxx_qt_lib::QStringList;
    }

    struct Family {
        method: QString,
        has_data: bool,
        valid_data: bool,
        ignore_automatic: bool,
        valid_ignore: bool,
        servers: QStringList,
        legacy: bool,
    }
    #[repr(u8)]
    enum Mode {
        Automatic,
        Custom,
        Advanced,
    }
    struct Projection {
        mode: Mode,
        editable: bool,
        ipv4: QStringList,
        ipv6: QStringList,
    }
    struct PatchPolicy {
        error: QString,
        patch_v4: bool,
        patch_v6: bool,
    }
    #[repr(u8)]
    enum ReadDecision {
        Proceed,
        Retry,
        Conflict,
        Failed,
    }
    #[repr(u8)]
    enum UpdateDisposition {
        Conflict,
        Rejected,
        Verify,
    }
    #[repr(u8)]
    enum PersistenceDecision {
        Confirmed,
        Failed,
        Conflict,
        Indeterminate,
    }
    #[repr(u8)]
    enum Phase {
        Idle,
        Preparing,
        Persisting,
        VerifyingPersistence,
        ApplyingRuntime,
    }
    #[repr(u8)]
    enum Outcome {
        Applied,
        SavedNeedsReconnect,
        Conflict,
        Failed,
        Indeterminate,
    }
    struct AuthorityLoss {
        complete: bool,
        outcome: Outcome,
        error: QString,
    }
    struct Identity {
        running: bool,
        daemon: u64,
        refresh: u64,
        epoch: u64,
        request: u64,
        active: QString,
        profile: QString,
        device: QString,
    }
    // Qt parses addresses for exact compatibility (including scoped IPv6).
    // Rust owns deduplication, family partitioning and input validity.
    struct Address {
        canonical: QString,
        family: u8,
    }
    struct Validation {
        valid: bool,
        servers: QStringList,
        ipv4: QStringList,
        ipv6: QStringList,
        error: QString,
    }
    extern "Rust" {
        fn project(v4: &Family, v6: &Family) -> Projection;
        fn patch_policy(
            v4: &Family,
            v6: &Family,
            mode: Mode,
            has_v4: bool,
            has_v6: bool,
        ) -> PatchPolicy;
        fn validate(addresses: &[Address]) -> Validation;
        fn read_decision(
            first_ok: bool,
            settings_ok: bool,
            second_ok: bool,
            first: u64,
            second: u64,
            attempt: i32,
            max: i32,
        ) -> ReadDecision;
        fn update_disposition(error: &QString) -> UpdateDisposition;
        fn persistence(
            available: bool,
            matches: bool,
            observed: u64,
            previous: u64,
        ) -> PersistenceDecision;
        fn authority_loss(phase: Phase) -> AuthorityLoss;
        fn same_identity(a: &Identity, b: &Identity) -> bool;
    }
}

use ffi::*;

fn capable(f: &Family) -> bool {
    matches!(String::from(&f.method).as_str(), "auto" | "manual" | "dhcp")
}
fn known(f: &Family) -> bool {
    capable(f)
        || matches!(
            String::from(&f.method).as_str(),
            "disabled" | "ignore" | "link-local" | "shared"
        )
}
pub(crate) fn project(v4: &Family, v6: &Family) -> Projection {
    let families = [v4, v6];
    let editable = families
        .iter()
        .all(|f| known(f) && f.valid_data && f.valid_ignore);
    let mut mode = Mode::Advanced;
    if editable
        && families.iter().any(|f| capable(f))
        && !families.iter().any(|f| {
            (!capable(f) && (f.has_data || f.legacy || f.ignore_automatic))
                || (!f.has_data && f.legacy)
        })
    {
        let any_manual = families.iter().any(|f| !f.servers.is_empty());
        if !any_manual && families.iter().all(|f| !capable(f) || !f.ignore_automatic) {
            mode = Mode::Automatic;
        } else if any_manual && families.iter().all(|f| !capable(f) || f.ignore_automatic) {
            mode = Mode::Custom;
        }
    }
    Projection {
        mode,
        editable,
        ipv4: if v4.valid_data {
            v4.servers.clone()
        } else {
            QStringList::default()
        },
        ipv6: if v6.valid_data {
            v6.servers.clone()
        } else {
            QStringList::default()
        },
    }
}
fn patch_policy(v4: &Family, v6: &Family, mode: Mode, has_v4: bool, has_v6: bool) -> PatchPolicy {
    let a = capable(v4);
    let b = capable(v6);
    let error = if mode == Mode::Advanced {
        "Choose Automatic or Custom DNS to apply settings"
    } else if !known(v4) || !known(v6) {
        "The connection uses an unsupported IP method"
    } else if mode == Mode::Custom && ((has_v4 && !a) || (has_v6 && !b)) {
        "A DNS server family is incompatible with this connection's IP method"
    } else if !a && !b {
        "This connection has no IP family that supports DNS servers"
    } else {
        ""
    };
    PatchPolicy {
        error: QString::from(error),
        patch_v4: a,
        patch_v6: b,
    }
}
fn validate(addresses: &[Address]) -> Validation {
    let mut r = Validation {
        valid: false,
        servers: Default::default(),
        ipv4: Default::default(),
        ipv6: Default::default(),
        error: Default::default(),
    };
    let mut seen = std::collections::HashSet::new();
    for address in addresses {
        if address.family == 0 {
            r.error = QString::from("Enter literal IPv4 or IPv6 addresses only");
            return r;
        }
        if !seen.insert(String::from(&address.canonical)) {
            continue;
        }
        if address.family != 4 && address.family != 6 {
            r.error = QString::from("Enter literal IPv4 or IPv6 addresses only");
            r.servers = Default::default();
            r.ipv4 = Default::default();
            r.ipv6 = Default::default();
            return r;
        }
        r.servers.append(address.canonical.clone());
        if address.family == 4 {
            r.ipv4.append(address.canonical.clone());
        } else {
            r.ipv6.append(address.canonical.clone());
        }
    }
    if r.servers.is_empty() {
        r.error = QString::from("Enter at least one DNS server");
    } else {
        r.valid = true;
    }
    r
}
fn read_decision(
    first_ok: bool,
    settings_ok: bool,
    second_ok: bool,
    first: u64,
    second: u64,
    attempt: i32,
    max: i32,
) -> ReadDecision {
    if !first_ok
        || !settings_ok
        || !second_ok
        || first == 0
        || second == 0
        || max <= 0
        || attempt < 0
    {
        ReadDecision::Failed
    } else if first == second {
        ReadDecision::Proceed
    } else if attempt.saturating_add(1) < max {
        ReadDecision::Retry
    } else {
        ReadDecision::Conflict
    }
}
pub(crate) fn update_disposition(error: &QString) -> UpdateDisposition {
    match String::from(error).as_str() {
        "org.freedesktop.NetworkManager.Settings.Connection.Error.VersionIdMismatch" => {
            UpdateDisposition::Conflict
        }
        ""
        | "org.freedesktop.DBus.Error.NoReply"
        | "org.freedesktop.DBus.Error.Timeout"
        | "org.freedesktop.DBus.Error.Disconnected"
        | "org.freedesktop.DBus.Error.ServiceUnknown"
        | "org.freedesktop.DBus.Error.NameHasNoOwner"
        | "org.freedesktop.DBus.Error.NoServer" => UpdateDisposition::Verify,
        _ => UpdateDisposition::Rejected,
    }
}
pub(crate) fn persistence(
    available: bool,
    matches: bool,
    observed: u64,
    previous: u64,
) -> PersistenceDecision {
    if !available || observed == 0 {
        PersistenceDecision::Indeterminate
    } else if matches {
        PersistenceDecision::Confirmed
    } else if previous != 0 && observed == previous {
        PersistenceDecision::Failed
    } else {
        PersistenceDecision::Conflict
    }
}
fn authority_loss(phase: Phase) -> AuthorityLoss {
    let (complete, outcome, error) = match phase {
        Phase::Preparing => (
            true,
            Outcome::Failed,
            "NetworkManager became unavailable before DNS settings could be saved.",
        ),
        Phase::Persisting | Phase::VerifyingPersistence => (
            true,
            Outcome::Indeterminate,
            "Astrea could not confirm whether the DNS settings were saved. Reload the current connection settings before trying again.",
        ),
        Phase::ApplyingRuntime => (true, Outcome::SavedNeedsReconnect, ""),
        _ => (false, Outcome::Failed, ""),
    };
    AuthorityLoss {
        complete,
        outcome,
        error: QString::from(error),
    }
}
fn same_identity(a: &Identity, b: &Identity) -> bool {
    a.running
        && b.running
        && a.daemon == b.daemon
        && a.refresh == b.refresh
        && a.epoch == b.epoch
        && a.request != 0
        && a.request == b.request
        && !a.active.is_empty()
        && a.active == b.active
        && !a.profile.is_empty()
        && a.profile == b.profile
        && !a.device.is_empty()
        && a.device == b.device
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn ambiguous_updates_and_version_overflow() {
        assert!(
            read_decision(true, true, true, 1, 2, i32::MAX, i32::MAX) == ReadDecision::Conflict
        );
        assert!(persistence(true, false, 7, 7) == PersistenceDecision::Failed);
        assert!(persistence(false, true, 7, 7) == PersistenceDecision::Indeterminate);
        assert!(
            update_disposition(&QString::from("org.freedesktop.DBus.Error.Timeout"))
                == UpdateDisposition::Verify
        );
        assert!(authority_loss(Phase::Persisting).outcome == Outcome::Indeterminate);
    }
    #[test]
    fn deduplication_keeps_family_order() {
        let addresses = [
            Address {
                canonical: QString::from("::1"),
                family: 6,
            },
            Address {
                canonical: QString::from("1.1.1.1"),
                family: 4,
            },
            Address {
                canonical: QString::from("::1"),
                family: 6,
            },
        ];
        let result = validate(&addresses);
        assert!(result.valid);
        assert_eq!(result.servers.len(), 2);
        assert_eq!(result.ipv4.len(), 1);
        assert_eq!(result.ipv6.len(), 1);
    }
}
