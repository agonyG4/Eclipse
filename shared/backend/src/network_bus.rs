//! Async NetworkManager method transport. Qt only receives projected read values.
use std::{
    collections::{HashMap, HashSet},
    pin::Pin,
    sync::Arc,
    time::Duration,
};

use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::{QList, QMap, QMapPair_QString_QVariant, QString, QStringList};
use futures::{FutureExt, pin_mut, select};
use zbus::{Connection, zvariant::OwnedValue};

const SERVICE: &str = "org.freedesktop.NetworkManager";
const ROOT: &str = "/org/freedesktop/NetworkManager";
const DBUS: &str = "org.freedesktop.DBus";
const DBUS_PATH: &str = "/org/freedesktop/DBus";
const PROPERTIES: &str = "org.freedesktop.DBus.Properties";
const TIMEOUT: Duration = Duration::from_secs(25);
type Properties = HashMap<String, OwnedValue>;
type QtMap = QMap<QMapPair_QString_QVariant>;
type Settings = HashMap<String, Properties>;
#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        type QStringList = cxx_qt_lib::QStringList;
        include!("cxx-qt-lib/core/qlist/qlist_QVariant.h");
        type QList_QVariant = cxx_qt_lib::QList<cxx_qt_lib::QVariant>;
    }

    extern "RustQt" {
        #[qobject]
        type RustNetworkBus = super::RustNetworkBusRust;
    }

    unsafe extern "RustQt" {
        fn request(
            self: Pin<&mut RustNetworkBus>,
            id: u64,
            path: &QString,
            interface: &QString,
            member: &QString,
            argument: &QString,
            enabled: bool,
        );
        #[qsignal]
        fn completed(
            self: Pin<&mut RustNetworkBus>,
            id: u64,
            error_name: &QString,
            error_message: &QString,
            arguments: &QList_QVariant,
        );
        fn start_dns(
            self: Pin<&mut RustNetworkBus>,
            id: u64,
            profile: &QString,
            device: &QString,
            mode: i32,
            ipv4: &QStringList,
            ipv6: &QStringList,
        );
        fn authorize_dns(self: Pin<&mut RustNetworkBus>, id: u64, allowed: bool);
        #[qsignal]
        fn dns_checkpoint(self: Pin<&mut RustNetworkBus>, id: u64, phase: u8);
        #[qsignal]
        fn dns_completed(self: Pin<&mut RustNetworkBus>, id: u64, outcome: u8, error: &QString);
        fn set_tracked_paths(self: Pin<&mut RustNetworkBus>, paths: &QStringList);
        fn start_monitor(self: Pin<&mut RustNetworkBus>);
        #[qsignal]
        fn owner_changed(self: Pin<&mut RustNetworkBus>, available: bool, error: &QString);
        #[qsignal]
        fn network_signal(
            self: Pin<&mut RustNetworkBus>,
            path: &QString,
            interface: &QString,
            member: &QString,
            arguments: &QList_QVariant,
        );
        fn reset(self: Pin<&mut RustNetworkBus>);
    }
    impl cxx_qt::Threading for RustNetworkBus {}
}

#[derive(Default)]
pub struct RustNetworkBusRust {
    connection: Arc<smol::lock::Mutex<Option<Connection>>>,
    generation: u64,
    request_generation: u64,
    owner: Option<String>,
    cancel_monitor: Option<async_channel::Sender<()>>,
    tracked_paths: HashSet<String>,
    dns_serial: u64,
    dns_permission: Option<(u64, async_channel::Sender<bool>)>,
}

enum Reply {
    Properties(Properties),
    Coherent(Settings, u64),
    Inventory(Vec<(String, Properties, Option<Properties>)>),
    Empty,
}

const DEVICE: &str = "org.freedesktop.NetworkManager.Device";
const WIRELESS: &str = "org.freedesktop.NetworkManager.Device.Wireless";
const AP: &str = "org.freedesktop.NetworkManager.AccessPoint";
const PROFILE: &str = "org.freedesktop.NetworkManager.Settings.Connection";
const MAX_CONCURRENT_READS: usize = 16;
const VERSION_CONFLICT: &str =
    "org.freedesktop.NetworkManager.Settings.Connection.Error.VersionIdMismatch";

// Preserve generated CXX-Qt header names while keeping implementation modules separate.
#[path = "network/dns_transaction.rs"]
mod dns_transaction;
#[path = "network/inventory.rs"]
mod inventory;
#[path = "network/monitor.rs"]
mod monitor;
#[path = "network/profile.rs"]
mod profile;
#[path = "network/transport.rs"]
mod transport;
#[path = "network/wire_projection.rs"]
mod wire_projection;

use crate::network_dns::ffi::Outcome;
use dns_transaction::{DnsResult, DnsTransaction};
use inventory::inventory;
use monitor::{QtThread, monitor_forever};
use profile::coherent_profile;
use transport::{connection, execute, get_properties};
use wire_projection::{arguments, error_details};

impl qobject::RustNetworkBus {
    fn request(
        self: Pin<&mut Self>,
        id: u64,
        path: &QString,
        interface: &QString,
        member: &QString,
        argument: &QString,
        enabled: bool,
    ) {
        let slot = self.rust().connection.clone();
        let generation = self.rust().request_generation;
        let destination = self.rust().owner.clone();
        let thread = self.qt_thread();
        let (path, interface, member, argument) = (
            String::from(path),
            String::from(interface),
            String::from(member),
            String::from(argument),
        );
        smol::spawn(async move {
            let operation = async {
                let destination = destination.ok_or_else(|| zbus::Error::Failure("NetworkManager has no owner".into()))?;
                execute(&slot, &destination, &path, &interface, &member, &argument, enabled).await
            }.fuse();
            let timeout = FutureExt::fuse(smol::Timer::after(TIMEOUT));
            pin_mut!(operation, timeout);
            let reply = select! {
                result = operation => result.map_err(error_details),
                _ = timeout => Err(("org.freedesktop.DBus.Error.Timeout".into(), "NetworkManager request timed out".into())),
            };
            let _ = thread.queue(move |mut bus| {
                if bus.rust().request_generation != generation { return; }
                let (name, message, args) = match reply {
                    Ok(reply) => (QString::default(), QString::default(), arguments(reply)),
                    Err((name, message)) => (QString::from(name.as_str()), QString::from(message.as_str()), QList::default()),
                };
                bus.as_mut().completed(id, &name, &message, &args);
            });
        }).detach();
    }
    fn start_dns(
        mut self: Pin<&mut Self>,
        id: u64,
        profile: &QString,
        device: &QString,
        mode: i32,
        ipv4: &QStringList,
        ipv6: &QStringList,
    ) {
        let Some(owner) = self.rust().owner.clone() else {
            self.as_mut().dns_completed(
                id,
                Outcome::Failed.repr,
                &QString::from("NetworkManager is unavailable"),
            );
            return;
        };
        let serial = self.rust().dns_serial.wrapping_add(1);
        self.as_mut().rust_mut().dns_serial = serial;
        self.as_mut().rust_mut().dns_permission.take();
        let tx = DnsTransaction {
            id,
            serial,
            generation: self.rust().request_generation,
            owner,
            profile: String::from(profile),
            device: String::from(device),
            mode,
            ipv4: ipv4.iter().map(String::from).collect(),
            ipv6: ipv6.iter().map(String::from).collect(),
        };
        let slot = self.rust().connection.clone();
        let thread = self.qt_thread();
        smol::spawn(async move {
            let DnsResult(outcome, error) = tx.run(&slot, &thread).await;
            let _ = thread.queue(move |mut bus| {
                if bus.rust().request_generation != tx.generation
                    || bus.rust().dns_serial != tx.serial
                {
                    return;
                }
                bus.as_mut()
                    .dns_completed(tx.id, outcome.repr, &QString::from(error.as_str()));
            });
        })
        .detach();
    }

    fn authorize_dns(mut self: Pin<&mut Self>, id: u64, allowed: bool) {
        let mut state = self.as_mut().rust_mut();
        if state
            .dns_permission
            .as_ref()
            .is_some_and(|(pending, _)| *pending == id)
        {
            if let Some((_, sender)) = state.dns_permission.take() {
                let _ = sender.try_send(allowed);
            }
        }
    }

    fn set_tracked_paths(mut self: Pin<&mut Self>, paths: &QStringList) {
        self.as_mut().rust_mut().tracked_paths = paths
            .iter()
            .map(String::from)
            .filter(|path| !path.is_empty() && path != "/")
            .collect();
    }

    fn start_monitor(mut self: Pin<&mut Self>) {
        if self.rust().cancel_monitor.is_some() {
            return;
        }
        let (cancel, cancelled) = async_channel::bounded(1);
        let slot = self.rust().connection.clone();
        let thread = self.qt_thread();
        let generation = self.rust().generation;
        self.as_mut().rust_mut().cancel_monitor = Some(cancel);
        smol::spawn(async move {
            let monitor = monitor_forever(slot, thread, generation).fuse();
            let cancel = cancelled.recv().fuse();
            pin_mut!(monitor, cancel);
            select! { _ = monitor => {}, _ = cancel => {} }
        })
        .detach();
    }

    fn reset(mut self: Pin<&mut Self>) {
        let mut state = self.as_mut().rust_mut();
        state.generation = state.generation.wrapping_add(1);
        state.request_generation = state.request_generation.wrapping_add(1);
        state.owner = None;
        state.cancel_monitor.take();
        state.connection = Arc::default();
        state.tracked_paths.clear();
        state.dns_permission.take();
    }
}

#[cfg(test)]
mod tests {
    use super::wire_projection::project;
    use super::*;
    use cxx_qt_lib::QByteArray;
    use zbus::zvariant::Value;
    #[test]
    fn object_paths_and_unsigned_values_project_without_precision_loss() {
        let v = Value::U64(u64::MAX);
        assert_eq!(project(&v, 0).unwrap().value::<u64>(), Some(u64::MAX));
        let path = zbus::zvariant::ObjectPath::try_from("/org/test").unwrap();
        assert_eq!(
            project(&Value::ObjectPath(path), 0)
                .unwrap()
                .value::<QString>(),
            Some(QString::from("/org/test"))
        );
    }
    #[test]
    fn ssid_bytes_preserve_non_utf8() {
        let v = Value::from(vec![0u8, 255, 65]);
        let bytes = project(&v, 0).unwrap().value::<QByteArray>().unwrap();
        assert_eq!(Vec::<u8>::from(&bytes), vec![0, 255, 65]);
    }
}
