use std::borrow::Cow;
use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::pin::Pin;
use std::sync::{Arc, Mutex};
use std::thread::JoinHandle;

use async_channel::{Receiver, Sender};
use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::{QString, QStringList};
use futures::{FutureExt, StreamExt};
use zbus::message::{Header, Message};
use zbus::object_server::SignalEmitter;
use zbus::zvariant::Value;
use zbus::{Connection, Proxy, fdo::DBusProxy};

const DEFAULT_ITEM_PATH: &str = "/StatusNotifierItem";

#[derive(Debug, Clone, PartialEq, Eq)]
enum Authority {
    None,
    OwnedFreedesktop,
    OwnedKde,
    ExternalFreedesktop { owner: String, conflict: bool },
    ExternalKde { owner: String, conflict: bool },
}

impl Authority {
    fn as_qstring_list(&self) -> QStringList {
        let (name, owner, conflict) = match self {
            Self::None => ("", "", false),
            Self::OwnedFreedesktop => ("org.freedesktop.StatusNotifierWatcher", "", false),
            Self::OwnedKde => ("org.kde.StatusNotifierWatcher", "", false),
            Self::ExternalFreedesktop { owner, conflict } => (
                "org.freedesktop.StatusNotifierWatcher",
                owner.as_str(),
                *conflict,
            ),
            Self::ExternalKde { owner, conflict } => {
                ("org.kde.StatusNotifierWatcher", owner.as_str(), *conflict)
            }
        };
        [
            QString::from(name),
            QString::from(owner),
            QString::from(if conflict { "true" } else { "false" }),
        ]
        .into_iter()
        .collect()
    }
}

fn select_authority(freedesktop: Option<&str>, kde: Option<&str>, local_owner: &str) -> Authority {
    match (
        freedesktop.filter(|owner| !owner.is_empty()),
        kde.filter(|owner| !owner.is_empty()),
    ) {
        (Some(fdo), Some(kde)) if fdo == local_owner && kde != local_owner => {
            Authority::ExternalKde {
                owner: kde.to_owned(),
                conflict: true,
            }
        }
        (Some(fdo), Some(kde)) if kde == local_owner && fdo != local_owner => {
            Authority::ExternalFreedesktop {
                owner: fdo.to_owned(),
                conflict: true,
            }
        }
        (Some(fdo), _) if fdo == local_owner => Authority::OwnedFreedesktop,
        (Some(fdo), Some(kde)) if fdo != kde => Authority::ExternalFreedesktop {
            owner: fdo.to_owned(),
            conflict: true,
        },
        (Some(fdo), _) => Authority::ExternalFreedesktop {
            owner: fdo.to_owned(),
            conflict: false,
        },
        (None, Some(kde)) if kde == local_owner => Authority::OwnedKde,
        (None, Some(kde)) => Authority::ExternalKde {
            owner: kde.to_owned(),
            conflict: false,
        },
        (None, None) => Authority::None,
    }
}

fn is_watcher_name(name: &str) -> bool {
    matches!(
        name,
        "org.freedesktop.StatusNotifierWatcher" | "org.kde.StatusNotifierWatcher"
    )
}

fn should_observe_owner_change(name: &str, observed_names: &BTreeSet<String>) -> bool {
    is_watcher_name(name) || observed_names.contains(name)
}

#[derive(Debug)]
enum BusEvent {
    AliasesChanged,
    OwnerVanished(String),
    ServiceOwnerChanged {
        service: String,
        old_owner: String,
        new_owner: String,
    },
    ItemRegistered {
        watcher_owner: String,
        registration: String,
    },
    ItemUnregistered {
        watcher_owner: String,
        registration: String,
    },
    PropertiesChanged {
        watcher_owner: String,
    },
    LocalMutation(LocalMutation),
}

async fn spawn_owner_change_listener(
    connection: Connection,
    events: Sender<BusEvent>,
    observed_names: Arc<Mutex<BTreeSet<String>>>,
) -> Option<Sender<()>> {
    let (cancel, cancellation) = async_channel::bounded::<()>(1);
    let (ready_sender, ready_receiver) = async_channel::bounded::<()>(1);
    smol::spawn(async move {
        let proxy = match Proxy::new_owned(
            connection,
            "org.freedesktop.DBus",
            "/org/freedesktop/DBus",
            "org.freedesktop.DBus",
        )
        .await
        {
            Ok(proxy) => proxy,
            Err(_) => {
                let _ = ready_sender.send(()).await;
                return;
            }
        };
        let Ok(mut stream) = proxy.receive_signal("NameOwnerChanged").await else {
            let _ = ready_sender.send(()).await;
            return;
        };
        if ready_sender.send(()).await.is_err() {
            return;
        }
        loop {
            let next_message = stream.next().fuse();
            let cancelled = cancellation.recv().fuse();
            futures::pin_mut!(next_message, cancelled);
            let message = futures::select! {
                message = next_message => match message { Some(message) => message, None => return },
                _ = cancelled => return,
                complete => return,
            };
            if let Ok((name, old_owner, new_owner)) = message.body().deserialize::<(String, String, String)>() {
                let observed = observed_names
                    .lock()
                    .is_ok_and(|names| should_observe_owner_change(&name, &names));
                let event = if !observed {
                    None
                } else if name.starts_with(':') && !old_owner.is_empty() && new_owner.is_empty() {
                        Some(BusEvent::OwnerVanished(name))
                    } else if is_watcher_name(&name) {
                        Some(BusEvent::AliasesChanged)
                    } else if !name.starts_with(':') && valid_service_name(&name) {
                        Some(BusEvent::ServiceOwnerChanged {
                            service: name,
                            old_owner,
                            new_owner,
                        })
                    } else {
                        None
                    };
                if let Some(event) = event
                    && events.send(event).await.is_err()
                {
                    return;
                }
            }
        }
    })
    .detach();
    ready_receiver.recv().await.ok().map(|()| cancel)
}

async fn spawn_watcher_signal_listener(
    connection: Connection,
    watcher_owner: String,
    watcher_name: String,
    events: Sender<BusEvent>,
) -> Option<Sender<()>> {
    let (cancel, cancellation) = async_channel::bounded::<()>(1);
    let (ready_sender, ready_receiver) = async_channel::bounded::<bool>(1);
    smol::spawn(async move {
        let proxy = match Proxy::new_owned(
            connection,
            watcher_owner.clone(),
            "/StatusNotifierWatcher",
            watcher_name.clone(),
        )
        .await
        {
            Ok(proxy) => proxy,
            Err(_) => {
                let _ = ready_sender.send(false).await;
                return;
            }
        };
        let properties_proxy = match Proxy::new_owned(
            proxy.connection().clone(),
            watcher_owner.clone(),
            "/StatusNotifierWatcher",
            "org.freedesktop.DBus.Properties",
        )
        .await
        {
            Ok(proxy) => proxy,
            Err(_) => {
                let _ = ready_sender.send(false).await;
                return;
            }
        };
        let (Ok(mut registered), Ok(mut unregistered), Ok(mut properties)) = (
            proxy.receive_signal("StatusNotifierItemRegistered").await,
            proxy.receive_signal("StatusNotifierItemUnregistered").await,
            properties_proxy.receive_signal("PropertiesChanged").await,
        ) else {
            let _ = ready_sender.send(false).await;
            return;
        };
        if ready_sender.send(true).await.is_err() {
            return;
        }
        loop {
            let registered_next = registered.next().fuse();
            let unregistered_next = unregistered.next().fuse();
            let properties_next = properties.next().fuse();
            let cancelled = cancellation.recv().fuse();
            futures::pin_mut!(registered_next, unregistered_next, properties_next, cancelled);
            let event = futures::select! {
                message = registered_next => message.and_then(|message: Message| {
                    message.body().deserialize::<(String,)>().ok().map(|(registration,)| {
                        BusEvent::ItemRegistered { watcher_owner: watcher_owner.clone(), registration }
                    })
                }),
                message = unregistered_next => message.and_then(|message: Message| {
                    message.body().deserialize::<(String,)>().ok().map(|(registration,)| {
                        BusEvent::ItemUnregistered { watcher_owner: watcher_owner.clone(), registration }
                    })
                }),
                message = properties_next => message.map(|_| {
                    BusEvent::PropertiesChanged { watcher_owner: watcher_owner.clone() }
                }),
                _ = cancelled => return,
                complete => None,
            };
            let Some(event) = event else { return; };
            if events.send(event).await.is_err() { return; }
        }
    })
    .detach();
    ready_receiver
        .recv()
        .await
        .ok()
        .filter(|ready| *ready)
        .map(|_| cancel)
}

async fn request_local_aliases(connection: &Connection) -> bool {
    let freedesktop = connection
        .request_name("org.freedesktop.StatusNotifierWatcher")
        .await
        .is_ok();
    let kde = connection
        .request_name("org.kde.StatusNotifierWatcher")
        .await
        .is_ok();
    if freedesktop && kde {
        true
    } else {
        if freedesktop {
            let _ = connection
                .release_name("org.freedesktop.StatusNotifierWatcher")
                .await;
        }
        if kde {
            let _ = connection
                .release_name("org.kde.StatusNotifierWatcher")
                .await;
        }
        false
    }
}

async fn release_local_aliases(connection: &Connection) {
    let _ = connection
        .release_name("org.freedesktop.StatusNotifierWatcher")
        .await;
    let _ = connection
        .release_name("org.kde.StatusNotifierWatcher")
        .await;
}

async fn export_local_interfaces(
    connection: &Connection,
    local_interface: &LocalWatcherInterface,
) -> Result<(), zbus::Error> {
    connection
        .object_server()
        .at(
            "/StatusNotifierWatcher",
            FreedesktopWatcherInterface(local_interface.clone()),
        )
        .await?;
    if let Err(error) = connection
        .object_server()
        .at(
            "/StatusNotifierWatcher",
            KdeWatcherInterface(local_interface.clone()),
        )
        .await
    {
        let _ = connection
            .object_server()
            .remove::<FreedesktopWatcherInterface, _>("/StatusNotifierWatcher")
            .await;
        return Err(error);
    }
    Ok(())
}

async fn unexport_local_interfaces(connection: &Connection) {
    let _ = connection
        .object_server()
        .remove::<FreedesktopWatcherInterface, _>("/StatusNotifierWatcher")
        .await;
    let _ = connection
        .object_server()
        .remove::<KdeWatcherInterface, _>("/StatusNotifierWatcher")
        .await;
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct ItemAddress {
    service: String,
    object_path: String,
    unique_owner: String,
}

impl ItemAddress {
    fn key(&self) -> String {
        format!("{}|{}", self.service, self.object_path)
    }
}

fn matching_unregistration_keys(
    addresses: &BTreeMap<String, ItemAddress>,
    registration: &str,
) -> Vec<String> {
    if registration.starts_with('/') {
        return addresses
            .iter()
            .filter_map(|(key, address)| (address.object_path == registration).then(|| key.clone()))
            .collect();
    }
    normalize_registration(registration, "")
        .ok()
        .and_then(|address| {
            addresses
                .contains_key(&address.key())
                .then(|| address.key())
        })
        .into_iter()
        .collect()
}

fn normalize_registration(registration: &str, sender: &str) -> Result<ItemAddress, String> {
    let value = registration.trim();
    let sender = sender.trim();
    if value.is_empty() {
        return Err("empty StatusNotifierItem registration".to_owned());
    }
    let (service, object_path) = if value.starts_with('/') {
        (sender.to_owned(), value.to_owned())
    } else if let Some(slash) = value.find('/') {
        (value[..slash].to_owned(), value[slash..].to_owned())
    } else {
        (value.to_owned(), DEFAULT_ITEM_PATH.to_owned())
    };
    if !valid_service_name(&service) || !valid_object_path(&object_path) || object_path == "/" {
        return Err(format!(
            "malformed StatusNotifierItem registration: {value}"
        ));
    }
    let unique_owner = if service.starts_with(':') {
        service.clone()
    } else {
        String::new()
    };
    Ok(ItemAddress {
        service,
        object_path,
        unique_owner,
    })
}

pub(crate) fn valid_service_name(name: &str) -> bool {
    if name.is_empty() || name.len() > 255 {
        return false;
    }
    let (name, unique) = match name.strip_prefix(':') {
        Some(name) => (name, true),
        None => (name, false),
    };
    let components: Vec<_> = name.split('.').collect();
    components.len() >= 2
        && components.iter().all(|part| {
            let mut chars = part.chars();
            let Some(first) = chars.next() else {
                return false;
            };
            let allowed = |ch: char| ch.is_ascii_alphanumeric() || ch == '_' || ch == '-';
            allowed(first) && (unique || !first.is_ascii_digit()) && chars.all(allowed)
        })
}

pub(crate) fn valid_object_path(path: &str) -> bool {
    if path == "/" {
        return true;
    }
    path.starts_with('/')
        && path[1..].split('/').all(|part| {
            !part.is_empty()
                && part
                    .chars()
                    .all(|ch| ch.is_ascii_alphanumeric() || ch == '_')
        })
}

#[derive(Debug, Clone, PartialEq, Eq)]
enum LocalMutation {
    ItemRegistered { registration: String, owner: String },
    ItemUnregistered { registration: String, owner: String },
    HostRegisteredChanged { host: String, registered: bool },
    Rejected(String),
}

#[derive(Debug, Clone)]
struct ItemRecord {
    registration: String,
    owner: String,
}

#[derive(Debug, Clone)]
struct HostRequest {
    owner: String,
    generation: u64,
}

#[derive(Debug, Default)]
struct LocalWatcherState {
    items: BTreeMap<String, ItemRecord>,
    hosts: BTreeMap<String, String>,
    pending_hosts: BTreeMap<String, HostRequest>,
    next_host_generation: u64,
}

impl LocalWatcherState {
    fn items(&self) -> Vec<String> {
        let mut items: Vec<_> = self
            .items
            .values()
            .map(|record| record.registration.clone())
            .collect();
        items.sort();
        items
    }

    fn host_registered(&self) -> bool {
        !self.hosts.is_empty()
    }

    fn register_item(
        &mut self,
        registration: &str,
        owner: &str,
    ) -> Result<Vec<LocalMutation>, String> {
        let mut address = normalize_registration(registration, owner)?;
        if address.unique_owner.is_empty() {
            address.unique_owner = owner.to_owned();
        }
        let key = address.key();
        let canonical = format!("{}{}", address.service, address.object_path);
        if self
            .items
            .get(&key)
            .is_some_and(|record| record.owner == owner)
        {
            return Ok(Vec::new());
        }
        let mut changes = Vec::new();
        if let Some(existing) = self.items.remove(&key) {
            changes.push(LocalMutation::ItemUnregistered {
                registration: existing.registration,
                owner: existing.owner,
            });
        }
        self.items.insert(
            key,
            ItemRecord {
                registration: canonical.clone(),
                owner: owner.to_owned(),
            },
        );
        changes.push(LocalMutation::ItemRegistered {
            registration: canonical,
            owner: owner.to_owned(),
        });
        Ok(changes)
    }

    fn unregister_item(&mut self, registration: &str, owner: &str) -> Vec<LocalMutation> {
        let Ok(mut address) = normalize_registration(registration, owner) else {
            return Vec::new();
        };
        if address.unique_owner.is_empty() {
            address.unique_owner = owner.to_owned();
        }
        self.items
            .remove(&address.key())
            .map(|record| {
                vec![LocalMutation::ItemUnregistered {
                    registration: record.registration,
                    owner: record.owner,
                }]
            })
            .unwrap_or_default()
    }

    fn begin_host_verification(&mut self, host: &str, owner: &str) -> Option<u64> {
        if !valid_service_name(host) || !valid_service_name(owner) || !owner.starts_with(':') {
            return None;
        }
        if host.starts_with(':') {
            if host == owner {
                self.register_verified_host(host, owner);
            }
            return None;
        }
        self.next_host_generation = self.next_host_generation.saturating_add(1);
        let generation = self.next_host_generation;
        self.pending_hosts.insert(
            host.to_owned(),
            HostRequest {
                owner: owner.to_owned(),
                generation,
            },
        );
        Some(generation)
    }

    fn finish_host_verification(
        &mut self,
        host: &str,
        owner: &str,
        generation: u64,
        resolved_owner: Option<&str>,
    ) -> bool {
        let matches = self
            .pending_hosts
            .get(host)
            .is_some_and(|request| request.owner == owner && request.generation == generation);
        if !matches {
            return false;
        }
        self.pending_hosts.remove(host);
        if resolved_owner != Some(owner) {
            return false;
        }
        !self.register_verified_host(host, owner).is_empty()
    }

    fn register_verified_host(&mut self, host: &str, owner: &str) -> Vec<LocalMutation> {
        let was_registered = self.host_registered();
        let changed = self
            .hosts
            .get(host)
            .is_none_or(|previous| previous != owner);
        self.hosts.insert(host.to_owned(), owner.to_owned());
        if !was_registered || changed {
            vec![LocalMutation::HostRegisteredChanged {
                host: host.to_owned(),
                registered: true,
            }]
        } else {
            Vec::new()
        }
    }

    fn remove_owner(&mut self, owner: &str) -> Vec<LocalMutation> {
        self.pending_hosts
            .retain(|_, request| request.owner != owner);
        let mut changes = Vec::new();
        let keys: Vec<_> = self
            .items
            .iter()
            .filter(|(_, record)| record.owner == owner)
            .map(|(key, _)| key.clone())
            .collect();
        for key in keys {
            if let Some(record) = self.items.remove(&key) {
                changes.push(LocalMutation::ItemUnregistered {
                    registration: record.registration,
                    owner: record.owner,
                });
            }
        }
        let hosts: Vec<_> = self
            .hosts
            .iter()
            .filter(|(_, registered_owner)| registered_owner.as_str() == owner)
            .map(|(host, _)| host.clone())
            .collect();
        for host in hosts {
            self.hosts.remove(&host);
            changes.push(LocalMutation::HostRegisteredChanged {
                host,
                registered: false,
            });
        }
        changes
    }

    fn remove_service(&mut self, service: &str) -> Vec<LocalMutation> {
        self.pending_hosts.remove(service);
        let mut changes = Vec::new();
        let keys: Vec<_> = self
            .items
            .iter()
            .filter(|(_, record)| {
                record
                    .registration
                    .strip_prefix(service)
                    .is_some_and(|suffix| suffix.starts_with('/'))
            })
            .map(|(key, _)| key.clone())
            .collect();
        for key in keys {
            if let Some(record) = self.items.remove(&key) {
                changes.push(LocalMutation::ItemUnregistered {
                    registration: record.registration,
                    owner: record.owner,
                });
            }
        }
        if self.hosts.remove(service).is_some() {
            changes.push(LocalMutation::HostRegisteredChanged {
                host: service.to_owned(),
                registered: false,
            });
        }
        changes
    }

    fn clear(&mut self) -> Vec<LocalMutation> {
        let mut changes = self
            .items
            .values()
            .map(|record| LocalMutation::ItemUnregistered {
                registration: record.registration.clone(),
                owner: record.owner.clone(),
            })
            .collect::<Vec<_>>();
        changes.extend(
            self.hosts
                .iter()
                .map(|(host, _)| LocalMutation::HostRegisteredChanged {
                    host: host.clone(),
                    registered: false,
                }),
        );
        self.items.clear();
        self.hosts.clear();
        self.pending_hosts.clear();
        changes
    }
}

#[derive(Clone)]
struct LocalWatcherInterface {
    state: Arc<Mutex<LocalWatcherState>>,
    events: Sender<LocalMutation>,
    observed_names: Arc<Mutex<BTreeSet<String>>>,
}

impl LocalWatcherInterface {
    fn registered_items(&self) -> Vec<String> {
        self.state
            .lock()
            .map(|state| state.items())
            .unwrap_or_default()
    }

    fn host_registered(&self) -> bool {
        self.state.lock().is_ok_and(|state| state.host_registered())
    }

    async fn register_item(
        &self,
        registration: String,
        header: Header<'_>,
        emitter: SignalEmitter<'_>,
    ) {
        let owner = header.sender().map(ToString::to_string).unwrap_or_default();
        if let Ok(address) = normalize_registration(&registration, &owner)
            && let Ok(mut names) = self.observed_names.lock()
        {
            names.insert(address.service);
            names.insert(owner.clone());
        }
        let changes = self
            .state
            .lock()
            .map_err(|_| "local watcher state lock was poisoned".to_owned())
            .and_then(|mut state| state.register_item(&registration, &owner));
        match changes {
            Ok(changes) => publish_local_mutations(&self.events, &emitter, changes).await,
            Err(error) => {
                let _ = self.events.send(LocalMutation::Rejected(error)).await;
            }
        }
    }

    async fn unregister_item(
        &self,
        registration: String,
        header: Header<'_>,
        emitter: SignalEmitter<'_>,
    ) {
        let owner = header.sender().map(ToString::to_string).unwrap_or_default();
        let changes = self
            .state
            .lock()
            .map(|mut state| state.unregister_item(&registration, &owner))
            .unwrap_or_default();
        publish_local_mutations(&self.events, &emitter, changes).await;
    }

    async fn register_host(&self, host: String, header: Header<'_>, emitter: SignalEmitter<'_>) {
        let owner = header.sender().map(ToString::to_string).unwrap_or_default();
        if let Ok(mut names) = self.observed_names.lock() {
            names.insert(host.clone());
            names.insert(owner.clone());
        }
        if host.starts_with(':') {
            let changes = if host == owner {
                self.state
                    .lock()
                    .map(|mut state| state.register_verified_host(&host, &owner))
                    .unwrap_or_default()
            } else {
                Vec::new()
            };
            publish_local_mutations(&self.events, &emitter, changes).await;
            return;
        }
        let request = self
            .state
            .lock()
            .ok()
            .and_then(|mut state| state.begin_host_verification(&host, &owner));
        let Some(request) = request else {
            return;
        };
        let Ok(bus) = DBusProxy::new(emitter.connection()).await else {
            return;
        };
        let resolved_owner = bus
            .get_name_owner(host.as_str().try_into().expect("validated D-Bus host"))
            .await
            .ok()
            .map(|resolved| resolved.to_string());
        let changed = self
            .state
            .lock()
            .map(|mut state| {
                state.finish_host_verification(&host, &owner, request, resolved_owner.as_deref())
            })
            .unwrap_or(false);
        if changed {
            publish_local_mutations(
                &self.events,
                &emitter,
                vec![LocalMutation::HostRegisteredChanged {
                    host,
                    registered: true,
                }],
            )
            .await;
        }
    }
}

struct FreedesktopWatcherInterface(LocalWatcherInterface);
struct KdeWatcherInterface(LocalWatcherInterface);

#[zbus::interface(name = "org.freedesktop.StatusNotifierWatcher")]
impl FreedesktopWatcherInterface {
    #[zbus(property)]
    fn registered_status_notifier_items(&self) -> Vec<String> {
        self.0.registered_items()
    }
    #[zbus(property)]
    fn is_status_notifier_host_registered(&self) -> bool {
        self.0.host_registered()
    }
    #[zbus(property)]
    fn protocol_version(&self) -> i32 {
        0
    }

    async fn register_status_notifier_item(
        &self,
        registration: String,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        self.0.register_item(registration, header, emitter).await;
    }
    async fn unregister_status_notifier_item(
        &self,
        registration: String,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        self.0.unregister_item(registration, header, emitter).await;
    }
    async fn register_status_notifier_host(
        &self,
        host: String,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        self.0.register_host(host, header, emitter).await;
    }
    #[zbus(signal)]
    async fn status_notifier_item_registered(
        emitter: &SignalEmitter<'_>,
        registration: &str,
    ) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn status_notifier_item_unregistered(
        emitter: &SignalEmitter<'_>,
        registration: &str,
    ) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn status_notifier_host_registered(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;
}

#[zbus::interface(name = "org.kde.StatusNotifierWatcher")]
impl KdeWatcherInterface {
    #[zbus(property)]
    fn registered_status_notifier_items(&self) -> Vec<String> {
        self.0.registered_items()
    }
    #[zbus(property)]
    fn is_status_notifier_host_registered(&self) -> bool {
        self.0.host_registered()
    }
    #[zbus(property)]
    fn protocol_version(&self) -> i32 {
        0
    }

    async fn register_status_notifier_item(
        &self,
        registration: String,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        self.0.register_item(registration, header, emitter).await;
    }
    async fn unregister_status_notifier_item(
        &self,
        registration: String,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        self.0.unregister_item(registration, header, emitter).await;
    }
    async fn register_status_notifier_host(
        &self,
        host: String,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        self.0.register_host(host, header, emitter).await;
    }
    #[zbus(signal)]
    async fn status_notifier_item_registered(
        emitter: &SignalEmitter<'_>,
        registration: &str,
    ) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn status_notifier_item_unregistered(
        emitter: &SignalEmitter<'_>,
        registration: &str,
    ) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn status_notifier_host_registered(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;
}

async fn publish_local_mutations(
    events: &Sender<LocalMutation>,
    emitter: &SignalEmitter<'_>,
    mutations: Vec<LocalMutation>,
) {
    let has_changes = !mutations.is_empty();
    for mutation in mutations {
        let _ = events.send(mutation.clone()).await;
        let signal = match &mutation {
            LocalMutation::ItemRegistered { registration, .. } => {
                Some(("StatusNotifierItemRegistered", registration))
            }
            LocalMutation::ItemUnregistered { registration, .. } => {
                Some(("StatusNotifierItemUnregistered", registration))
            }
            _ => None,
        };
        if let Some((signal, registration)) = signal {
            for interface in [
                "org.freedesktop.StatusNotifierWatcher",
                "org.kde.StatusNotifierWatcher",
            ] {
                let _ = emitter.emit(interface, signal, registration).await;
            }
        } else if matches!(
            mutation,
            LocalMutation::HostRegisteredChanged {
                registered: true,
                ..
            }
        ) {
            for interface in [
                "org.freedesktop.StatusNotifierWatcher",
                "org.kde.StatusNotifierWatcher",
            ] {
                let _ = emitter
                    .emit(interface, "StatusNotifierHostRegistered", &())
                    .await;
            }
        }
    }
    if has_changes {
        let invalidated = [
            "RegisteredStatusNotifierItems",
            "IsStatusNotifierHostRegistered",
        ];
        for interface in [
            "org.freedesktop.StatusNotifierWatcher",
            "org.kde.StatusNotifierWatcher",
        ] {
            if let Ok(interface_name) = interface.try_into() {
                let _ = zbus::fdo::Properties::properties_changed(
                    emitter,
                    interface_name,
                    HashMap::<&str, Value<'_>>::new(),
                    Cow::Borrowed(&invalidated),
                )
                .await;
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use std::collections::{BTreeMap, BTreeSet};

    use super::{
        Authority, ItemAddress, LocalMutation, LocalWatcherState, is_watcher_name,
        matching_unregistration_keys, normalize_registration, select_authority,
        should_observe_owner_change,
    };

    #[test]
    fn validates_service_and_object_path_protocol_syntax() {
        for value in [
            "org.example.Application",
            "org.kde.SomeService",
            "org.example-legacy.Application",
            "org._7_zip.Archiver",
            ":1.42",
            ":1.105",
            ":abc.1",
            ":1.application",
            ":foo-bar._7",
        ] {
            assert!(super::valid_service_name(value), "{value}");
        }
        for value in [
            ":1",
            "org..example",
            ".example",
            "org.example.",
            "7.example.Application",
            "org.$example.Application",
        ] {
            assert!(!super::valid_service_name(value), "{value}");
        }
        assert!(!super::valid_service_name(&format!(
            "org.example{}",
            "x".repeat(250)
        )));
        assert!(super::valid_object_path("/"));
        assert!(super::valid_object_path(&format!(
            "/org/example{}",
            "x".repeat(180)
        )));
        for value in ["/org//example", "/org/example/", "relative/path"] {
            assert!(!super::valid_object_path(value), "{value}");
        }
    }

    #[test]
    fn normalizes_registration_forms_and_rejects_malformed_values() {
        let service = normalize_registration("org.example.Tray", "").unwrap();
        assert_eq!(
            (service.service.as_str(), service.object_path.as_str()),
            ("org.example.Tray", "/StatusNotifierItem")
        );
        let combined = normalize_registration("com.canonical.AppIndicator/foo/bar", "").unwrap();
        assert_eq!(
            (combined.service.as_str(), combined.object_path.as_str()),
            ("com.canonical.AppIndicator", "/foo/bar")
        );
        for value in ["", "not a service", "org.example.Service/"] {
            assert!(normalize_registration(value, "").is_err());
        }
    }

    #[test]
    fn freedesktop_is_preferred_for_external_alias_conflicts() {
        let authority = select_authority(Some(":1.20"), Some(":1.21"), ":1.99");
        assert_eq!(
            authority,
            Authority::ExternalFreedesktop {
                owner: ":1.20".to_owned(),
                conflict: true,
            }
        );
    }

    #[test]
    fn owner_change_filter_accepts_only_watcher_aliases() {
        assert!(is_watcher_name("org.freedesktop.StatusNotifierWatcher"));
        assert!(is_watcher_name("org.kde.StatusNotifierWatcher"));
        assert!(!is_watcher_name("org.example.Tray"));
    }

    #[test]
    fn unobserved_well_known_owner_changes_are_ignored() {
        let observed = BTreeSet::from(["org.example.Tray".to_owned()]);
        assert!(should_observe_owner_change(
            "org.freedesktop.StatusNotifierWatcher",
            &observed
        ));
        assert!(should_observe_owner_change("org.example.Tray", &observed));
        assert!(!should_observe_owner_change(
            "org.example.Unrelated",
            &observed
        ));
    }

    #[test]
    fn path_only_unregistration_matches_registered_item_paths() {
        let registered = BTreeMap::from([
            (
                "org.example.Tray|/org/example/Tray".to_owned(),
                ItemAddress {
                    service: "org.example.Tray".to_owned(),
                    object_path: "/org/example/Tray".to_owned(),
                    unique_owner: ":1.42".to_owned(),
                },
            ),
            (
                "org.example.Other|/org/example/Other".to_owned(),
                ItemAddress {
                    service: "org.example.Other".to_owned(),
                    object_path: "/org/example/Other".to_owned(),
                    unique_owner: ":1.42".to_owned(),
                },
            ),
        ]);

        assert_eq!(
            matching_unregistration_keys(&registered, "/org/example/Tray"),
            vec!["org.example.Tray|/org/example/Tray"]
        );
    }

    #[test]
    fn an_external_kde_alias_displaces_our_owned_freedesktop_alias() {
        let authority = select_authority(Some(":1.99"), Some(":1.21"), ":1.99");
        assert_eq!(
            authority,
            Authority::ExternalKde {
                owner: ":1.21".to_owned(),
                conflict: true,
            }
        );
    }

    #[test]
    fn an_external_freedesktop_alias_displaces_our_owned_kde_alias() {
        let authority = select_authority(Some(":1.20"), Some(":1.99"), ":1.99");
        assert_eq!(
            authority,
            Authority::ExternalFreedesktop {
                owner: ":1.20".to_owned(),
                conflict: true,
            }
        );
    }

    #[test]
    fn local_path_only_registration_uses_the_method_caller_as_owner() {
        let address = normalize_registration("/org/example/Tray", ":1.42").unwrap();
        assert_eq!(address.service, ":1.42");
        assert_eq!(address.object_path, "/org/example/Tray");
        assert_eq!(address.unique_owner, ":1.42");
    }

    #[test]
    fn local_replacement_emits_unregistration_before_registration() {
        let mut local = LocalWatcherState::default();
        let first = local.register_item("org.example.Tray", ":1.42").unwrap();
        assert_eq!(
            first,
            vec![LocalMutation::ItemRegistered {
                registration: "org.example.Tray/StatusNotifierItem".to_owned(),
                owner: ":1.42".to_owned(),
            }]
        );

        let replacement = local.register_item("org.example.Tray", ":1.43").unwrap();
        assert_eq!(
            replacement,
            vec![
                LocalMutation::ItemUnregistered {
                    registration: "org.example.Tray/StatusNotifierItem".to_owned(),
                    owner: ":1.42".to_owned(),
                },
                LocalMutation::ItemRegistered {
                    registration: "org.example.Tray/StatusNotifierItem".to_owned(),
                    owner: ":1.43".to_owned(),
                },
            ]
        );
    }

    #[test]
    fn repeated_local_item_registration_by_same_owner_is_silent() {
        let mut local = LocalWatcherState::default();
        local.register_item("org.example.Tray", ":1.42").unwrap();
        assert!(
            local
                .register_item("org.example.Tray", ":1.42")
                .unwrap()
                .is_empty()
        );
    }

    #[test]
    fn stale_well_known_host_verification_cannot_restore_a_removed_host() {
        let mut local = LocalWatcherState::default();
        let request = local
            .begin_host_verification("org.example.Host", ":1.42")
            .unwrap();
        local.remove_owner(":1.42");
        assert!(!local.finish_host_verification(
            "org.example.Host",
            ":1.42",
            request,
            Some(":1.42"),
        ));
        assert!(!local.host_registered());
    }

    #[test]
    fn owner_loss_removes_owned_items_and_hosts() {
        let mut local = LocalWatcherState::default();
        local.register_item("org.example.Tray", ":1.42").unwrap();
        local.register_verified_host("org.example.Host", ":1.42");
        let events = local.remove_owner(":1.42");
        assert!(events.contains(&LocalMutation::ItemUnregistered {
            registration: "org.example.Tray/StatusNotifierItem".to_owned(),
            owner: ":1.42".to_owned(),
        }));
        assert!(!local.host_registered());
        assert!(local.items().is_empty());
    }

    #[test]
    fn well_known_service_owner_change_removes_registered_items() {
        let mut local = LocalWatcherState::default();
        local.register_item("org.example.Tray", ":1.42").unwrap();

        let changes = local.remove_service("org.example.Tray");

        assert_eq!(
            changes,
            vec![LocalMutation::ItemUnregistered {
                registration: "org.example.Tray/StatusNotifierItem".to_owned(),
                owner: ":1.42".to_owned(),
            }]
        );
        assert!(local.items().is_empty());
    }

    #[test]
    fn clearing_local_authority_reports_removed_items_and_hosts() {
        let mut local = LocalWatcherState::default();
        local.register_item("org.example.Tray", ":1.42").unwrap();
        local.register_verified_host("org.example.Host", ":1.42");

        let changes = local.clear();

        assert!(changes.contains(&LocalMutation::ItemUnregistered {
            registration: "org.example.Tray/StatusNotifierItem".to_owned(),
            owner: ":1.42".to_owned(),
        }));
        assert!(changes.contains(&LocalMutation::HostRegisteredChanged {
            host: "org.example.Host".to_owned(),
            registered: false,
        }));
        assert!(local.items().is_empty());
        assert!(!local.host_registered());
    }
}
#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        type QStringList = cxx_qt_lib::QStringList;
    }

    extern "RustQt" {
        #[qobject]
        #[qproperty(i32, mode, READ = mode, NOTIFY = state_changed)]
        #[qproperty(QString, watcher_name, cxx_name = "watcherName", READ = watcher_name, NOTIFY = state_changed)]
        #[qproperty(QString, watcher_owner, cxx_name = "watcherOwner", READ = watcher_owner, NOTIFY = state_changed)]
        #[qproperty(QString, host_service_name, cxx_name = "hostServiceName", READ = host_service_name, NOTIFY = state_changed)]
        #[qproperty(bool, host_registered, cxx_name = "hostRegistered", READ = host_registered, NOTIFY = state_changed)]
        #[qproperty(i32, protocol_version, cxx_name = "protocolVersion", READ = protocol_version, CONSTANT)]
        #[qproperty(QString, last_error, cxx_name = "lastError", READ = last_error, NOTIFY = state_changed)]
        type RustStatusNotifierWatcherBridge = super::RustStatusNotifierWatcherBridgeRust;
    }

    unsafe extern "RustQt" {
        fn mode(self: &RustStatusNotifierWatcherBridge) -> i32;
        #[cxx_name = "watcherName"]
        fn watcher_name(self: &RustStatusNotifierWatcherBridge) -> QString;
        #[cxx_name = "watcherOwner"]
        fn watcher_owner(self: &RustStatusNotifierWatcherBridge) -> QString;
        #[cxx_name = "hostServiceName"]
        fn host_service_name(self: &RustStatusNotifierWatcherBridge) -> QString;
        #[cxx_name = "hostRegistered"]
        fn host_registered(self: &RustStatusNotifierWatcherBridge) -> bool;
        #[cxx_name = "protocolVersion"]
        fn protocol_version(self: &RustStatusNotifierWatcherBridge) -> i32;
        #[cxx_name = "lastError"]
        fn last_error(self: &RustStatusNotifierWatcherBridge) -> QString;

        #[qsignal]
        #[cxx_name = "stateChanged"]
        fn state_changed(self: Pin<&mut RustStatusNotifierWatcherBridge>);
        #[qsignal]
        #[cxx_name = "itemRegistered"]
        fn item_registered(
            self: Pin<&mut RustStatusNotifierWatcherBridge>,
            service: &QString,
            object_path: &QString,
            unique_owner: &QString,
        );
        #[qsignal]
        #[cxx_name = "itemUnregistered"]
        fn item_unregistered(self: Pin<&mut RustStatusNotifierWatcherBridge>, key: &QString);
        #[qsignal]
        #[cxx_name = "itemOwnerVanished"]
        fn item_owner_vanished(
            self: Pin<&mut RustStatusNotifierWatcherBridge>,
            key: &QString,
            unique_owner: &QString,
        );
        #[qsignal]
        #[cxx_name = "healthWarning"]
        fn health_warning(self: Pin<&mut RustStatusNotifierWatcherBridge>, warning: &QString);

        #[qinvokable]
        fn start(self: Pin<&mut RustStatusNotifierWatcherBridge>);
        #[qinvokable]
        fn stop(self: Pin<&mut RustStatusNotifierWatcherBridge>);
        #[qinvokable]
        #[cxx_name = "registerTestAddress"]
        fn register_test_address(
            self: Pin<&mut RustStatusNotifierWatcherBridge>,
            service: &QString,
            object_path: &QString,
            unique_owner: &QString,
        );
        #[qinvokable]
        #[cxx_name = "unregisterTestKey"]
        fn unregister_test_key(self: Pin<&mut RustStatusNotifierWatcherBridge>, key: &QString);
        #[qinvokable]
        #[cxx_name = "selectAuthorityForTest"]
        fn select_authority_for_test(
            self: &RustStatusNotifierWatcherBridge,
            freedesktop_owner: &QString,
            kde_owner: &QString,
        ) -> QStringList;
    }

    impl cxx_qt::Threading for RustStatusNotifierWatcherBridge {}
}

#[derive(Default)]
pub struct RustStatusNotifierWatcherBridgeRust {
    mode: i32,
    watcher_name: String,
    watcher_owner: String,
    host_service_name: String,
    host_registered: bool,
    last_error: String,
    generation: u64,
    addresses: BTreeMap<String, ItemAddress>,
    worker: Option<WatcherWorker>,
}

#[derive(Clone, Debug)]
struct PublicSnapshot {
    mode: i32,
    watcher_name: String,
    watcher_owner: String,
    host_service_name: String,
    host_registered: bool,
    last_error: String,
}

impl Default for PublicSnapshot {
    fn default() -> Self {
        Self {
            mode: 0,
            watcher_name: String::new(),
            watcher_owner: String::new(),
            host_service_name: String::new(),
            host_registered: false,
            last_error: String::new(),
        }
    }
}

enum WorkerEvent {
    Snapshot(PublicSnapshot),
    ItemRegistered(ItemAddress),
    ItemUnregistered(String),
    ItemOwnerVanished(String, String),
    HealthWarning(String),
}

enum WorkerCommand {
    Stop,
}

struct WatcherWorker {
    commands: Sender<WorkerCommand>,
    thread: Option<JoinHandle<()>>,
}

impl WatcherWorker {
    fn spawn(
        qt_thread: cxx_qt::CxxQtThread<qobject::RustStatusNotifierWatcherBridge>,
        generation: u64,
    ) -> Self {
        let (commands, receiver) = async_channel::unbounded();
        let thread = std::thread::Builder::new()
            .name("status-notifier-zbus".to_owned())
            .spawn(move || smol::block_on(run_watcher_worker(receiver, qt_thread, generation)))
            .ok();
        Self { commands, thread }
    }

    fn stop(mut self) {
        let _ = self.commands.try_send(WorkerCommand::Stop);
        // Dropping a JoinHandle detaches the worker; shutdown must not block the Qt thread.
        self.thread.take();
    }
}

fn post_worker_event(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustStatusNotifierWatcherBridge>,
    generation: u64,
    event: WorkerEvent,
) {
    let _ = qt_thread.queue(move |mut object| {
        object.as_mut().apply_worker_event(generation, event);
    });
}

async fn run_watcher_worker(
    commands: Receiver<WorkerCommand>,
    qt_thread: cxx_qt::CxxQtThread<qobject::RustStatusNotifierWatcherBridge>,
    generation: u64,
) {
    let worker = run_watcher_worker_inner(qt_thread, generation).fuse();
    let stop = commands.recv().fuse();
    futures::pin_mut!(worker, stop);
    futures::select! {
        _ = stop => {},
        _ = worker => {},
    }
}

async fn run_watcher_worker_inner(
    qt_thread: cxx_qt::CxxQtThread<qobject::RustStatusNotifierWatcherBridge>,
    generation: u64,
) {
    let connection = match Connection::session().await {
        Ok(connection) => connection,
        Err(error) => {
            post_worker_event(
                &qt_thread,
                generation,
                WorkerEvent::Snapshot(PublicSnapshot {
                    last_error: format!("session bus is unavailable: {error}"),
                    ..PublicSnapshot::default()
                }),
            );
            return;
        }
    };
    let unique_name = connection
        .unique_name()
        .map(ToString::to_string)
        .unwrap_or_default();
    let host_service_name = unique_name
        .strip_prefix(':')
        .map(|name| {
            format!(
                "org.freedesktop.StatusNotifierHost-{}-{}-1",
                name.replace('.', "-"),
                std::process::id()
            )
        })
        .unwrap_or_default();
    let host_service_owned = !host_service_name.is_empty()
        && connection
            .request_name(host_service_name.as_str())
            .await
            .is_ok();
    let dbus = match DBusProxy::new(&connection).await {
        Ok(dbus) => dbus,
        Err(error) => {
            post_worker_event(
                &qt_thread,
                generation,
                WorkerEvent::Snapshot(PublicSnapshot {
                    last_error: format!("cannot create session bus proxy: {error}"),
                    ..PublicSnapshot::default()
                }),
            );
            return;
        }
    };
    let local_state = Arc::new(Mutex::new(LocalWatcherState::default()));
    let observed_names = Arc::new(Mutex::new(BTreeSet::from([
        unique_name.clone(),
        host_service_name.clone(),
    ])));
    let (local_events, local_event_receiver) = async_channel::unbounded();
    let local_interface = LocalWatcherInterface {
        state: local_state.clone(),
        events: local_events,
        observed_names: observed_names.clone(),
    };
    let mut last_authority: Option<(String, String)> = None;
    let mut addresses = BTreeMap::<String, ItemAddress>::new();
    let mut snapshot = PublicSnapshot::default();
    let mut watcher_listener_cancel: Option<Sender<()>> = None;
    let (events, event_receiver) = async_channel::unbounded();
    let Some(_owner_listener_cancel) =
        spawn_owner_change_listener(connection.clone(), events.clone(), observed_names.clone())
            .await
    else {
        post_worker_event(
            &qt_thread,
            generation,
            WorkerEvent::Snapshot(PublicSnapshot {
                last_error: "cannot subscribe to session bus owner changes".to_owned(),
                ..PublicSnapshot::default()
            }),
        );
        return;
    };
    let local_mutation_events = events.clone();
    smol::spawn(async move {
        while let Ok(mutation) = local_event_receiver.recv().await {
            if local_mutation_events
                .send(BusEvent::LocalMutation(mutation))
                .await
                .is_err()
            {
                return;
            }
        }
    })
    .detach();
    let mut local_aliases_owned = false;
    loop {
        let mut current_observed_names =
            BTreeSet::from([unique_name.clone(), host_service_name.clone()]);
        for address in addresses.values() {
            current_observed_names.insert(address.service.clone());
            current_observed_names.insert(address.unique_owner.clone());
        }
        if let Ok(state) = local_state.lock() {
            for record in state.items.values() {
                current_observed_names.insert(record.owner.clone());
                if let Ok(address) = normalize_registration(&record.registration, &record.owner) {
                    current_observed_names.insert(address.service);
                }
            }
            current_observed_names.extend(state.hosts.keys().cloned());
            current_observed_names.extend(state.pending_hosts.keys().cloned());
            current_observed_names.extend(
                state
                    .pending_hosts
                    .values()
                    .map(|request| request.owner.clone()),
            );
        }
        if let Ok(mut observed) = observed_names.lock() {
            *observed = current_observed_names;
        }
        let fdo_owner = dbus
            .get_name_owner(
                "org.freedesktop.StatusNotifierWatcher"
                    .try_into()
                    .expect("static bus name"),
            )
            .await
            .ok()
            .map(|owner| owner.to_string());
        let kde_owner = dbus
            .get_name_owner(
                "org.kde.StatusNotifierWatcher"
                    .try_into()
                    .expect("static bus name"),
            )
            .await
            .ok()
            .map(|owner| owner.to_string());
        let authority = select_authority(fdo_owner.as_deref(), kde_owner.as_deref(), &unique_name);
        let selected = match &authority {
            Authority::ExternalFreedesktop { owner, conflict }
            | Authority::ExternalKde { owner, conflict } => Some((
                if matches!(authority, Authority::ExternalFreedesktop { .. }) {
                    "org.freedesktop.StatusNotifierWatcher"
                } else {
                    "org.kde.StatusNotifierWatcher"
                }
                .to_owned(),
                owner.clone(),
                *conflict,
            )),
            _ => None,
        };
        if selected.is_some() && local_aliases_owned {
            let mutations = local_state
                .lock()
                .map(|mut state| state.clear())
                .unwrap_or_default();
            if let Ok(emitter) = SignalEmitter::new(&connection, "/StatusNotifierWatcher") {
                publish_local_mutations(&local_interface.events, &emitter, mutations.clone()).await;
            }
            for mutation in mutations {
                if let LocalMutation::ItemUnregistered {
                    registration,
                    owner,
                } = mutation
                    && let Ok(mut address) = normalize_registration(&registration, &owner)
                {
                    address.unique_owner = owner;
                    let key = address.key();
                    post_worker_event(
                        &qt_thread,
                        generation,
                        WorkerEvent::ItemOwnerVanished(key.clone(), address.unique_owner),
                    );
                    post_worker_event(&qt_thread, generation, WorkerEvent::ItemUnregistered(key));
                }
            }
            addresses.clear();
            release_local_aliases(&connection).await;
            unexport_local_interfaces(&connection).await;
            local_aliases_owned = false;
        }
        if selected.is_none() && matches!(authority, Authority::None) && !local_aliases_owned {
            if export_local_interfaces(&connection, &local_interface)
                .await
                .is_ok()
            {
                if request_local_aliases(&connection).await {
                    local_aliases_owned = true;
                    let mutations = local_state
                        .lock()
                        .map(|mut state| {
                            state.register_verified_host(&host_service_name, &unique_name)
                        })
                        .unwrap_or_default();
                    if let Ok(emitter) = SignalEmitter::new(&connection, "/StatusNotifierWatcher") {
                        publish_local_mutations(&local_interface.events, &emitter, mutations).await;
                    }
                    continue;
                }
                unexport_local_interfaces(&connection).await;
            }
        }
        if let Some((name, owner, conflict)) = selected {
            snapshot.mode = 1;
            snapshot.watcher_name = name.clone();
            snapshot.watcher_owner = owner.clone();
            snapshot.last_error = if conflict {
                "freedesktop and KDE watcher owners differ; preferring freedesktop".to_owned()
            } else {
                String::new()
            };
            if last_authority.as_ref() != Some(&(name.clone(), owner.clone())) {
                if conflict {
                    post_worker_event(
                        &qt_thread,
                        generation,
                        WorkerEvent::HealthWarning(snapshot.last_error.clone()),
                    );
                }
                if let Some(cancel) = watcher_listener_cancel.take() {
                    let _ = cancel.try_send(());
                }
                for (key, address) in std::mem::take(&mut addresses) {
                    post_worker_event(
                        &qt_thread,
                        generation,
                        WorkerEvent::ItemOwnerVanished(key.clone(), address.unique_owner),
                    );
                    post_worker_event(&qt_thread, generation, WorkerEvent::ItemUnregistered(key));
                }
                let Some(listener_cancel) = spawn_watcher_signal_listener(
                    connection.clone(),
                    owner.clone(),
                    name.clone(),
                    events.clone(),
                )
                .await
                else {
                    snapshot.last_error = "cannot subscribe to external watcher signals".to_owned();
                    // Retry persistent authorities without spinning; dropping this worker
                    // also drops the timer, so stop commands remain responsive.
                    smol::Timer::after(std::time::Duration::from_millis(250)).await;
                    continue;
                };
                watcher_listener_cancel = Some(listener_cancel);
                if dbus
                    .get_name_owner(name.as_str().try_into().expect("selected watcher name"))
                    .await
                    .ok()
                    .map(|owner| owner.to_string())
                    .as_deref()
                    != Some(owner.as_str())
                {
                    last_authority = None;
                    continue;
                }
                let host_registered = if host_service_owned {
                    if let Ok(proxy) = Proxy::new(
                        &connection,
                        owner.as_str(),
                        "/StatusNotifierWatcher",
                        name.as_str(),
                    )
                    .await
                    {
                        if proxy
                            .call_method(
                                "RegisterStatusNotifierHost",
                                &(host_service_name.as_str(),),
                            )
                            .await
                            .is_ok()
                        {
                            proxy
                                .get_property::<bool>("IsStatusNotifierHostRegistered")
                                .await
                                .unwrap_or(false)
                        } else {
                            false
                        }
                    } else {
                        false
                    }
                } else {
                    false
                };
                let current_owner = dbus
                    .get_name_owner(name.as_str().try_into().expect("selected watcher name"))
                    .await
                    .ok()
                    .map(|owner| owner.to_string());
                if current_owner.as_deref() != Some(owner.as_str()) {
                    continue;
                }
                snapshot.host_service_name = if host_service_owned {
                    host_service_name.clone()
                } else {
                    String::new()
                };
                snapshot.host_registered = host_registered;
                last_authority = Some((name.clone(), owner.clone()));
            }
            if let Ok(proxy) = Proxy::new(
                &connection,
                owner.as_str(),
                "/StatusNotifierWatcher",
                name.as_str(),
            )
            .await
            {
                if let Ok(registrations) = proxy
                    .get_property::<Vec<String>>("RegisteredStatusNotifierItems")
                    .await
                {
                    let mut current = BTreeMap::new();
                    for registration in registrations {
                        if let Ok(mut address) = normalize_registration(&registration, "") {
                            if address.unique_owner.is_empty() {
                                address.unique_owner = dbus
                                    .get_name_owner(
                                        address
                                            .service
                                            .as_str()
                                            .try_into()
                                            .expect("validated service"),
                                    )
                                    .await
                                    .map(|owner| owner.to_string())
                                    .unwrap_or_default();
                            }
                            if !address.unique_owner.is_empty() {
                                current.insert(address.key(), address);
                            }
                        }
                    }
                    if dbus
                        .get_name_owner(name.as_str().try_into().expect("selected watcher name"))
                        .await
                        .ok()
                        .as_ref()
                        .map(ToString::to_string)
                        .as_deref()
                        != Some(owner.as_str())
                    {
                        continue;
                    }
                    for key in addresses.keys().filter(|key| !current.contains_key(*key)) {
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemUnregistered(key.clone()),
                        );
                    }
                    for (key, address) in &current {
                        if addresses.get(key) != Some(address) {
                            post_worker_event(
                                &qt_thread,
                                generation,
                                WorkerEvent::ItemRegistered(address.clone()),
                            );
                        }
                    }
                    addresses = current;
                }
            }
        } else {
            if matches!(authority, Authority::OwnedFreedesktop | Authority::OwnedKde) {
                let name = if matches!(authority, Authority::OwnedFreedesktop) {
                    "org.freedesktop.StatusNotifierWatcher"
                } else {
                    "org.kde.StatusNotifierWatcher"
                };
                let current_authority = (name.to_owned(), unique_name.clone());
                if last_authority.as_ref() != Some(&current_authority) {
                    for (key, address) in std::mem::take(&mut addresses) {
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemOwnerVanished(key.clone(), address.unique_owner),
                        );
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemUnregistered(key),
                        );
                    }
                }
                let current = local_state
                    .lock()
                    .map(|state| {
                        state
                            .items
                            .values()
                            .filter_map(|record| {
                                normalize_registration(&record.registration, &record.owner)
                                    .ok()
                                    .map(|mut address| {
                                        address.unique_owner = record.owner.clone();
                                        (address.key(), address)
                                    })
                            })
                            .collect::<BTreeMap<_, _>>()
                    })
                    .unwrap_or_default();
                for key in addresses.keys().filter(|key| !current.contains_key(*key)) {
                    post_worker_event(
                        &qt_thread,
                        generation,
                        WorkerEvent::ItemUnregistered(key.clone()),
                    );
                }
                for (key, address) in &current {
                    if addresses.get(key) != Some(address) {
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemRegistered(address.clone()),
                        );
                    }
                }
                addresses = current;
                snapshot = PublicSnapshot {
                    mode: 2,
                    watcher_name: name.to_owned(),
                    watcher_owner: unique_name.clone(),
                    host_service_name: if host_service_owned {
                        host_service_name.clone()
                    } else {
                        String::new()
                    },
                    host_registered: local_state
                        .lock()
                        .is_ok_and(|state| state.host_registered()),
                    last_error: String::new(),
                };
                last_authority = Some(current_authority);
            } else {
                for (key, address) in std::mem::take(&mut addresses) {
                    post_worker_event(
                        &qt_thread,
                        generation,
                        WorkerEvent::ItemOwnerVanished(key.clone(), address.unique_owner),
                    );
                    post_worker_event(&qt_thread, generation, WorkerEvent::ItemUnregistered(key));
                }
                last_authority = None;
                snapshot = PublicSnapshot {
                    mode: 0,
                    watcher_owner: unique_name.clone(),
                    last_error: "no external StatusNotifierWatcher is available".to_owned(),
                    ..PublicSnapshot::default()
                };
            }
        }
        post_worker_event(
            &qt_thread,
            generation,
            WorkerEvent::Snapshot(snapshot.clone()),
        );
        let Ok(event) = event_receiver.recv().await else {
            break;
        };
        match event {
            BusEvent::AliasesChanged => {}
            BusEvent::OwnerVanished(owner) => {
                let vanished_keys: Vec<_> = addresses
                    .iter()
                    .filter_map(|(key, address)| {
                        (address.unique_owner == owner).then(|| key.clone())
                    })
                    .collect();
                for key in vanished_keys {
                    if let Some(address) = addresses.remove(&key) {
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemOwnerVanished(key.clone(), address.unique_owner),
                        );
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemUnregistered(key),
                        );
                    }
                }
                let mutations = local_state
                    .lock()
                    .map(|mut state| state.remove_owner(&owner))
                    .unwrap_or_default();
                if let Ok(emitter) = SignalEmitter::new(&connection, "/StatusNotifierWatcher") {
                    publish_local_mutations(&local_interface.events, &emitter, mutations.clone())
                        .await;
                }
                for mutation in mutations {
                    if let LocalMutation::ItemUnregistered {
                        registration,
                        owner: item_owner,
                    } = mutation
                        && let Ok(mut address) = normalize_registration(&registration, &item_owner)
                    {
                        address.unique_owner = item_owner;
                        let key = address.key();
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemOwnerVanished(key.clone(), address.unique_owner),
                        );
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemUnregistered(key),
                        );
                    }
                }
            }
            BusEvent::ServiceOwnerChanged {
                service,
                old_owner,
                new_owner,
            } => {
                if !old_owner.is_empty() && old_owner != new_owner {
                    let owner_mutations = local_state
                        .lock()
                        .map(|mut state| state.remove_owner(&old_owner))
                        .unwrap_or_default();
                    if let Ok(emitter) = SignalEmitter::new(&connection, "/StatusNotifierWatcher") {
                        publish_local_mutations(&local_interface.events, &emitter, owner_mutations)
                            .await;
                    }
                }
                let local_mutations = local_state
                    .lock()
                    .map(|mut state| state.remove_service(&service))
                    .unwrap_or_default();
                if let Ok(emitter) = SignalEmitter::new(&connection, "/StatusNotifierWatcher") {
                    publish_local_mutations(&local_interface.events, &emitter, local_mutations)
                        .await;
                }
                let removed_keys: Vec<_> = addresses
                    .iter()
                    .filter_map(|(key, address)| {
                        let unique_match = address.unique_owner == service;
                        let well_known_match =
                            !service.starts_with(':') && address.service == service;
                        (unique_match
                            || well_known_match
                                && (new_owner.is_empty() || address.unique_owner != new_owner))
                            .then(|| key.clone())
                    })
                    .collect();
                for key in removed_keys {
                    if let Some(address) = addresses.remove(&key) {
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemOwnerVanished(key.clone(), address.unique_owner),
                        );
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemUnregistered(key),
                        );
                    }
                }
            }
            BusEvent::PropertiesChanged { watcher_owner } => {
                if snapshot.watcher_owner != watcher_owner {
                    continue;
                }
                let Ok(proxy) = Proxy::new(
                    &connection,
                    watcher_owner.as_str(),
                    "/StatusNotifierWatcher",
                    snapshot.watcher_name.as_str(),
                )
                .await
                else {
                    continue;
                };
                if let Ok(host_registered) = proxy
                    .get_property::<bool>("IsStatusNotifierHostRegistered")
                    .await
                {
                    let current_owner = dbus
                        .get_name_owner(
                            snapshot
                                .watcher_name
                                .as_str()
                                .try_into()
                                .expect("selected watcher name"),
                        )
                        .await
                        .ok()
                        .map(|owner| owner.to_string());
                    if current_owner.as_deref() != Some(watcher_owner.as_str()) {
                        continue;
                    }
                    snapshot.host_registered = host_registered;
                    post_worker_event(
                        &qt_thread,
                        generation,
                        WorkerEvent::Snapshot(snapshot.clone()),
                    );
                }
            }
            BusEvent::LocalMutation(LocalMutation::Rejected(error)) => {
                post_worker_event(&qt_thread, generation, WorkerEvent::HealthWarning(error));
            }
            BusEvent::LocalMutation(_) => {}
            BusEvent::ItemRegistered {
                watcher_owner,
                registration,
            } => {
                if snapshot.watcher_owner != watcher_owner {
                    continue;
                }
                if let Ok(mut address) = normalize_registration(&registration, "") {
                    if let Ok(mut observed) = observed_names.lock() {
                        observed.insert(address.service.clone());
                    }
                    if address.unique_owner.is_empty() {
                        address.unique_owner = dbus
                            .get_name_owner(
                                address
                                    .service
                                    .as_str()
                                    .try_into()
                                    .expect("validated service"),
                            )
                            .await
                            .map(|owner| owner.to_string())
                            .unwrap_or_default();
                    }
                    if !address.unique_owner.is_empty() {
                        if let Ok(mut observed) = observed_names.lock() {
                            observed.insert(address.unique_owner.clone());
                        }
                        if dbus
                            .get_name_owner(
                                snapshot
                                    .watcher_name
                                    .as_str()
                                    .try_into()
                                    .expect("selected watcher name"),
                            )
                            .await
                            .ok()
                            .as_ref()
                            .map(ToString::to_string)
                            .as_deref()
                            != Some(watcher_owner.as_str())
                        {
                            continue;
                        }
                        let key = address.key();
                        if let Some(previous) = addresses.insert(key.clone(), address.clone())
                            && previous.unique_owner != address.unique_owner
                        {
                            post_worker_event(
                                &qt_thread,
                                generation,
                                WorkerEvent::ItemOwnerVanished(key.clone(), previous.unique_owner),
                            );
                            post_worker_event(
                                &qt_thread,
                                generation,
                                WorkerEvent::ItemUnregistered(key.clone()),
                            );
                        }
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemRegistered(address),
                        );
                    }
                }
            }
            BusEvent::ItemUnregistered {
                watcher_owner,
                registration,
            } => {
                if snapshot.watcher_owner != watcher_owner {
                    continue;
                }
                let keys = matching_unregistration_keys(&addresses, &registration);
                for key in keys {
                    if addresses.remove(&key).is_some() {
                        post_worker_event(
                            &qt_thread,
                            generation,
                            WorkerEvent::ItemUnregistered(key),
                        );
                    }
                }
            }
        }
    }
    if let Some(cancel) = watcher_listener_cancel {
        let _ = cancel.try_send(());
    }
    release_local_aliases(&connection).await;
    unexport_local_interfaces(&connection).await;
    if host_service_owned {
        let _ = connection.release_name(host_service_name.as_str()).await;
    }
}

impl qobject::RustStatusNotifierWatcherBridge {
    fn mode(&self) -> i32 {
        self.rust().mode
    }
    fn watcher_name(&self) -> QString {
        QString::from(self.rust().watcher_name.clone())
    }
    fn watcher_owner(&self) -> QString {
        QString::from(self.rust().watcher_owner.clone())
    }
    fn host_service_name(&self) -> QString {
        QString::from(self.rust().host_service_name.clone())
    }
    fn host_registered(&self) -> bool {
        self.rust().host_registered
    }
    fn protocol_version(&self) -> i32 {
        0
    }
    fn last_error(&self) -> QString {
        QString::from(self.rust().last_error.clone())
    }

    fn start(mut self: Pin<&mut Self>) {
        if self.rust().worker.is_some() {
            return;
        }
        let generation = self.rust().generation.saturating_add(1);
        self.as_mut().rust_mut().generation = generation;
        self.as_mut().rust_mut().last_error.clear();
        let worker = WatcherWorker::spawn(self.qt_thread(), generation);
        self.as_mut().rust_mut().worker = Some(worker);
        self.as_mut().state_changed();
    }

    fn stop(mut self: Pin<&mut Self>) {
        self.as_mut().rust_mut().generation = self.rust().generation.saturating_add(1);
        if let Some(worker) = self.as_mut().rust_mut().worker.take() {
            worker.stop();
        }
        self.as_mut().reset_public_state();
    }

    fn register_test_address(
        mut self: Pin<&mut Self>,
        service: &QString,
        object_path: &QString,
        unique_owner: &QString,
    ) {
        let address = ItemAddress {
            service: String::from(service),
            object_path: String::from(object_path),
            unique_owner: String::from(unique_owner),
        };
        if !valid_service_name(&address.service)
            || !valid_object_path(&address.object_path)
            || address.object_path == "/"
        {
            return;
        }
        self.as_mut().add_address(address);
    }

    fn unregister_test_key(mut self: Pin<&mut Self>, key: &QString) {
        self.as_mut().remove_address(&String::from(key), None);
    }

    fn select_authority_for_test(
        &self,
        freedesktop_owner: &QString,
        kde_owner: &QString,
    ) -> QStringList {
        let local_owner = self.rust().watcher_owner.as_str();
        let authority = select_authority(
            Some(&String::from(freedesktop_owner)),
            Some(&String::from(kde_owner)),
            local_owner,
        );
        authority.as_qstring_list()
    }

    fn reset_public_state(mut self: Pin<&mut Self>) {
        self.as_mut().rust_mut().mode = 0;
        self.as_mut().rust_mut().watcher_name.clear();
        self.as_mut().rust_mut().watcher_owner.clear();
        self.as_mut().rust_mut().host_service_name.clear();
        self.as_mut().rust_mut().host_registered = false;
        self.as_mut().rust_mut().last_error.clear();
        let keys: Vec<_> = self.rust().addresses.keys().cloned().collect();
        self.as_mut().rust_mut().addresses.clear();
        for key in keys {
            self.as_mut().item_unregistered(&QString::from(key));
        }
        self.as_mut().state_changed();
    }

    fn add_address(mut self: Pin<&mut Self>, address: ItemAddress) {
        let key = address.key();
        if self
            .rust()
            .addresses
            .get(&key)
            .is_some_and(|existing| existing.unique_owner == address.unique_owner)
        {
            return;
        }
        if let Some(old) = self.as_mut().rust_mut().addresses.remove(&key) {
            self.as_mut().item_owner_vanished(
                &QString::from(key.clone()),
                &QString::from(old.unique_owner),
            );
            self.as_mut().item_unregistered(&QString::from(key.clone()));
        }
        self.as_mut()
            .rust_mut()
            .addresses
            .insert(key, address.clone());
        self.as_mut().item_registered(
            &QString::from(address.service),
            &QString::from(address.object_path),
            &QString::from(address.unique_owner),
        );
        self.as_mut().state_changed();
    }

    fn remove_address(mut self: Pin<&mut Self>, key: &str, owner: Option<&str>) {
        if let Some(existing) = self.rust().addresses.get(key)
            && owner.is_some_and(|owner| existing.unique_owner != owner)
        {
            return;
        }
        if let Some(existing) = self.as_mut().rust_mut().addresses.remove(key) {
            self.as_mut()
                .item_owner_vanished(&QString::from(key), &QString::from(existing.unique_owner));
            self.as_mut().item_unregistered(&QString::from(key));
            self.as_mut().state_changed();
        }
    }

    fn apply_worker_event(mut self: Pin<&mut Self>, generation: u64, event: WorkerEvent) {
        if self.rust().generation != generation || self.rust().worker.is_none() {
            return;
        }
        match event {
            WorkerEvent::Snapshot(snapshot) => {
                self.as_mut().rust_mut().mode = snapshot.mode;
                self.as_mut().rust_mut().watcher_name = snapshot.watcher_name;
                self.as_mut().rust_mut().watcher_owner = snapshot.watcher_owner;
                self.as_mut().rust_mut().host_service_name = snapshot.host_service_name;
                self.as_mut().rust_mut().host_registered = snapshot.host_registered;
                self.as_mut().rust_mut().last_error = snapshot.last_error;
                self.as_mut().state_changed();
            }
            WorkerEvent::ItemRegistered(address) => self.as_mut().add_address(address),
            WorkerEvent::ItemUnregistered(key) => self.as_mut().remove_address(&key, None),
            WorkerEvent::ItemOwnerVanished(key, owner) => {
                self.as_mut()
                    .item_owner_vanished(&QString::from(key), &QString::from(owner));
            }
            WorkerEvent::HealthWarning(warning) => {
                self.as_mut().health_warning(&QString::from(warning));
            }
        }
    }
}
