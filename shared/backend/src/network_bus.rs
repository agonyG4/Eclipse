//! Async NetworkManager method transport. Qt only receives projected read values.
use std::{
    collections::{BTreeMap, HashMap},
    pin::Pin,
    sync::Arc,
    time::Duration,
};

use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::{
    QByteArray, QList, QMap, QMapPair_QString_QVariant, QString, QStringList, QVariant,
};
use futures::{FutureExt, StreamExt, pin_mut, select};
use zbus::{
    Connection, MatchRule, Message, MessageStream,
    zvariant::{OwnedObjectPath, OwnedValue, Value},
};

const SERVICE: &str = "org.freedesktop.NetworkManager";
const ROOT: &str = "/org/freedesktop/NetworkManager";
const DBUS: &str = "org.freedesktop.DBus";
const DBUS_PATH: &str = "/org/freedesktop/DBus";
const PROPERTIES: &str = "org.freedesktop.DBus.Properties";
const TIMEOUT: Duration = Duration::from_secs(25);
type Properties = HashMap<String, OwnedValue>;
type QtMap = QMap<QMapPair_QString_QVariant>;
type Settings = HashMap<String, Properties>;
const MAX_BASELINES: usize = 16;

struct Baseline {
    settings: Settings,
    owner: String,
    path: String,
    applied_version: Option<u64>,
}

struct Write {
    baseline: Baseline,
    version: u64,
    mode: i32,
    ipv4: Vec<String>,
    ipv6: Vec<String>,
}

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
            retain: bool,
            token: u64,
            version: u64,
            mode: i32,
            ipv4: &QStringList,
            ipv6: &QStringList,
        );
        #[qsignal]
        fn completed(
            self: Pin<&mut RustNetworkBus>,
            id: u64,
            error_name: &QString,
            error_message: &QString,
            arguments: &QList_QVariant,
        );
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
    baselines: BTreeMap<u64, Baseline>,
}

enum Reply {
    Properties(Properties),
    Paths(Vec<OwnedObjectPath>),
    Settings(Baseline),
    Coherent(Baseline, u64),
    Inventory(Vec<(String, Properties, Option<Properties>)>),
    Empty,
}

async fn connection(slot: &smol::lock::Mutex<Option<Connection>>) -> zbus::Result<Connection> {
    let mut guard = slot.lock().await;
    if let Some(conn) = guard.as_ref() {
        return Ok(conn.clone());
    }
    let conn = zbus::connection::Builder::system()?.build().await?;
    *guard = Some(conn.clone());
    Ok(conn)
}

const DEVICE: &str = "org.freedesktop.NetworkManager.Device";
const WIRELESS: &str = "org.freedesktop.NetworkManager.Device.Wireless";
const AP: &str = "org.freedesktop.NetworkManager.AccessPoint";
const PROFILE: &str = "org.freedesktop.NetworkManager.Settings.Connection";
const MAX_CONCURRENT_READS: usize = 16;
const VERSION_CONFLICT: &str =
    "org.freedesktop.NetworkManager.Settings.Connection.Error.VersionIdMismatch";

async fn get_properties(
    conn: &Connection,
    owner: &str,
    path: &str,
    interface: &str,
) -> zbus::Result<Properties> {
    let reply = conn
        .call_method(Some(owner), path, Some(PROPERTIES), "GetAll", &(interface,))
        .await?;
    Ok(reply.body().deserialize()?)
}

async fn profile_version(conn: &Connection, owner: &str, path: &str) -> zbus::Result<u64> {
    let props = get_properties(conn, owner, path, PROFILE).await?;
    props
        .get("VersionId")
        .and_then(|v| u64::try_from(v).ok())
        .filter(|v| *v != 0)
        .ok_or_else(|| {
            zbus::Error::Failure("Could not read the current DNS profile version".into())
        })
}

async fn coherent_profile(conn: &Connection, owner: &str, path: &str) -> zbus::Result<Reply> {
    for _ in 0..3 {
        let first = profile_version(conn, owner, path).await?;
        let reply = conn
            .call_method(Some(owner), path, Some(PROFILE), "GetSettings", &())
            .await?;
        let settings: Settings = reply.body().deserialize()?;
        let second = profile_version(conn, owner, path).await?;
        if first == second {
            return Ok(Reply::Coherent(
                Baseline {
                    settings,
                    owner: owner.to_owned(),
                    path: path.to_owned(),
                    applied_version: None,
                },
                second,
            ));
        }
    }
    Err(zbus::Error::Failure(VERSION_CONFLICT.into()))
}

async fn inventory(
    conn: &Connection,
    owner: &str,
    path: &str,
    devices: bool,
) -> zbus::Result<Reply> {
    let (interface, member) = if devices {
        (SERVICE, "GetDevices")
    } else {
        (WIRELESS, "GetAllAccessPoints")
    };
    let reply = conn
        .call_method(Some(owner), path, Some(interface), member, &())
        .await?;
    let mut paths: Vec<OwnedObjectPath> = reply.body().deserialize()?;
    paths.sort_by(|a, b| a.as_str().cmp(b.as_str()));
    paths.dedup();
    let mut rows = futures::stream::iter(paths.into_iter().map(|path| async move {
        let path = path.as_str();
        let properties = get_properties(conn, owner, path, if devices { DEVICE } else { AP })
            .await
            .ok()?;
        let wifi = if devices
            && properties
                .get("DeviceType")
                .and_then(|v| u32::try_from(v).ok())
                == Some(2)
        {
            get_properties(conn, owner, path, WIRELESS).await.ok()
        } else {
            None
        };
        Some((path.to_owned(), properties, wifi))
    }))
    .buffer_unordered(MAX_CONCURRENT_READS)
    .filter_map(|row| async { row })
    .collect::<Vec<_>>()
    .await;
    rows.sort_by(|a, b| a.0.cmp(&b.0));
    Ok(Reply::Inventory(rows))
}

async fn execute(
    slot: &smol::lock::Mutex<Option<Connection>>,
    destination: &str,
    path: &str,
    interface: &str,
    member: &str,
    argument: &str,
    enabled: bool,
    write: Option<Write>,
) -> zbus::Result<Reply> {
    let conn = connection(slot).await?;
    match member {
        "ReadCoherentProfile" => coherent_profile(&conn, destination, path).await,
        "ReadDeviceInventory" | "ReadAccessPointInventory" => {
            inventory(&conn, destination, path, member == "ReadDeviceInventory").await
        }
        "GetAll" => {
            let response = conn
                .call_method(
                    Some(destination),
                    path,
                    Some(interface),
                    member,
                    &(argument,),
                )
                .await?;
            Ok(Reply::Properties(response.body().deserialize()?))
        }
        "GetDevices" | "GetAllAccessPoints" => {
            let response = conn
                .call_method(Some(destination), path, Some(interface), member, &())
                .await?;
            Ok(Reply::Paths(response.body().deserialize()?))
        }
        "RequestScan" => {
            conn.call_method(
                Some(destination),
                path,
                Some(interface),
                member,
                &(Properties::new(),),
            )
            .await?;
            Ok(Reply::Empty)
        }
        "Set" => {
            conn.call_method(
                Some(destination),
                path,
                Some(interface),
                member,
                &(argument, "WirelessEnabled", Value::Bool(enabled)),
            )
            .await?;
            Ok(Reply::Empty)
        }
        "GetSettings" | "GetAppliedConnection" => {
            let response = if member == "GetSettings" {
                conn.call_method(Some(destination), path, Some(interface), member, &())
                    .await?
            } else {
                conn.call_method(Some(destination), path, Some(interface), member, &(0u32,))
                    .await?
            };
            let owner = response
                .header()
                .sender()
                .ok_or(zbus::Error::InvalidReply)?
                .to_string();
            let (settings, applied_version) = if member == "GetSettings" {
                (response.body().deserialize()?, None)
            } else {
                let (settings, version): (Settings, u64) = response.body().deserialize()?;
                (settings, Some(version))
            };
            Ok(Reply::Settings(Baseline {
                settings,
                owner,
                path: path.to_owned(),
                applied_version,
            }))
        }
        "Update2" | "Reapply" => {
            let Write {
                baseline,
                version,
                mode,
                ipv4,
                ipv6,
            } = write.ok_or_else(|| zbus::Error::Failure("DNS baseline is unavailable".into()))?;
            if baseline.owner != destination
                || baseline.path != path
                || version == 0
                || (member == "Update2" && baseline.applied_version.is_some())
                || (member == "Reapply" && baseline.applied_version != Some(version))
            {
                return Err(zbus::Error::Failure(
                    "DNS baseline does not match the requested connection".into(),
                ));
            }
            let mut settings = baseline.settings;
            patch_settings(&mut settings, mode, &ipv4, &ipv6)?;
            // The baseline's unique sender pins writes to the same daemon instance.
            if member == "Update2" {
                let args = Properties::from([("version-id".into(), OwnedValue::from(version))]);
                conn.call_method(
                    Some(baseline.owner.as_str()),
                    path,
                    Some(interface),
                    member,
                    &(settings, 1u32, args),
                )
                .await?;
            } else {
                conn.call_method(
                    Some(baseline.owner.as_str()),
                    path,
                    Some(interface),
                    member,
                    &(settings, version, 0u32),
                )
                .await?;
            }
            Ok(Reply::Empty)
        }
        _ => Err(zbus::Error::Unsupported),
    }
}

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

fn settings_projection(
    settings: &Settings,
    token: u64,
    applied_version: Option<u64>,
) -> QList<QVariant> {
    let mut sections = QtMap::default();
    for family in ["ipv4", "ipv6"] {
        let mut projection = QtMap::default();
        if let Some(properties) = settings.get(family) {
            for key in ["method", "ignore-auto-dns", "dns-data", "dns"] {
                if let Some(value) = properties.get(key) {
                    let converted = match (key, &**value) {
                        ("dns-data", Value::Array(array))
                            if array.element_signature() == &zbus::zvariant::Signature::Str =>
                        {
                            project(value, 0)
                        }
                        ("dns-data", _) => None,
                        _ => project(value, 0),
                    };
                    // Presence matters for malformed and legacy values, even when
                    // the type cannot be projected into Qt.
                    projection.insert(QString::from(key), converted.unwrap_or_default());
                }
            }
        }
        sections.insert(QString::from(family), QVariant::from(&projection));
    }
    let mut envelope = QtMap::default();
    envelope.insert(QString::from("sections"), QVariant::from(&sections));
    envelope.insert(QString::from("token"), QVariant::from(&token));
    let mut result = QList::default();
    result.append(QVariant::from(&envelope));
    if let Some(version) = applied_version {
        result.append(QVariant::from(&version));
    }
    result
}

fn project(value: &Value<'_>, depth: usize) -> Option<QVariant> {
    if depth > 8 {
        return None;
    }
    let result = match value {
        Value::Bool(v) => QVariant::from(v),
        Value::U8(v) => QVariant::from(&u32::from(*v)),
        Value::I16(v) => QVariant::from(&i32::from(*v)),
        Value::U16(v) => QVariant::from(&u32::from(*v)),
        Value::I32(v) => QVariant::from(v),
        Value::U32(v) => QVariant::from(v),
        Value::I64(v) => QVariant::from(v),
        Value::U64(v) => QVariant::from(v),
        Value::F64(v) => QVariant::from(v),
        Value::Str(v) => QVariant::from(&QString::from(v.as_str())),
        Value::ObjectPath(v) => QVariant::from(&QString::from(v.as_str())),
        Value::Value(v) => return project(v, depth + 1),
        Value::Array(v) => {
            if v.element_signature() == &zbus::zvariant::Signature::U8 {
                let data: Option<Vec<u8>> = v
                    .inner()
                    .iter()
                    .map(|v| match v {
                        Value::U8(n) => Some(*n),
                        _ => None,
                    })
                    .collect();
                QVariant::from(&QByteArray::from(data?.as_slice()))
            } else {
                let mut list = QList::<QVariant>::default();
                for item in v.inner() {
                    list.append(project(item, depth + 1)?);
                }
                QVariant::from(&list)
            }
        }
        Value::Dict(v) => {
            let mut map = QtMap::default();
            for (key, value) in v.iter() {
                let Value::Str(key) = key else {
                    return None;
                };
                map.insert(QString::from(key.as_str()), project(value, depth + 1)?);
            }
            QVariant::from(&map)
        }
        _ => return None,
    };
    Some(result)
}

fn arguments(reply: Reply) -> QList<QVariant> {
    let mut result = QList::default();
    match reply {
        Reply::Properties(props) => {
            let mut map = QtMap::default();
            for (key, value) in props {
                if let Some(value) = project(&value, 0) {
                    map.insert(QString::from(key.as_str()), value);
                }
            }
            result.append(QVariant::from(&map));
        }
        Reply::Paths(paths) => {
            let mut list = QList::<QVariant>::default();
            for path in paths {
                list.append(QVariant::from(&QString::from(path.as_str())));
            }
            result.append(QVariant::from(&list));
        }
        Reply::Inventory(rows) => {
            let mut list = QList::<QVariant>::default();
            for (path, properties, wifi) in rows {
                let mut row = QtMap::default();
                row.insert(
                    QString::from("path"),
                    QVariant::from(&QString::from(path.as_str())),
                );
                let props = arguments(Reply::Properties(properties));
                if let Some(value) = props.get(0) {
                    row.insert_clone(&QString::from("properties"), value);
                }
                if let Some(wifi) = wifi {
                    let props = arguments(Reply::Properties(wifi));
                    if let Some(value) = props.get(0) {
                        row.insert_clone(&QString::from("wireless"), value);
                    }
                }
                list.append(QVariant::from(&row));
            }
            result.append(QVariant::from(&list));
        }
        Reply::Coherent(_, _) | Reply::Settings(_) => {
            unreachable!("settings require a retained baseline projection")
        }
        Reply::Empty => {}
    }
    result
}

fn error_details(error: zbus::Error) -> (String, String) {
    match error {
        zbus::Error::Failure(message) if message == VERSION_CONFLICT => (
            VERSION_CONFLICT.into(),
            "DNS profile changed during read".into(),
        ),
        zbus::Error::MethodError(name, description, _) => {
            let name = name.to_string();
            let description = description.unwrap_or_else(|| name.clone());
            (name, description)
        }
        zbus::Error::InputOutput(error) => (
            "org.freedesktop.DBus.Error.Disconnected".into(),
            error.to_string(),
        ),
        zbus::Error::Connection(error, _) => (
            "org.freedesktop.DBus.Error.Disconnected".into(),
            error.to_string(),
        ),
        zbus::Error::FDO(error) => (
            zbus::DBusError::name(error.as_ref()).to_string(),
            error.to_string(),
        ),
        error => (
            "org.freedesktop.DBus.Error.Failed".into(),
            error.to_string(),
        ),
    }
}

enum Signal {
    Properties(String, Properties, Vec<String>),
    Path(OwnedObjectPath),
    State(u32, u32),
    Empty,
}

struct Event {
    path: String,
    interface: String,
    member: String,
    signal: Signal,
}

fn parse_event(message: &Message, owner: &str) -> Option<Event> {
    let header = message.header();
    if header.sender()?.as_str() != owner {
        return None;
    }
    let path = header.path()?.as_str();
    let interface = header.interface()?.as_str();
    let member = header.member()?.as_str();
    let signal = match (interface, member) {
        (PROPERTIES, "PropertiesChanged") => {
            let (interface, changed, invalidated) = message.body().deserialize().ok()?;
            Signal::Properties(interface, changed, invalidated)
        }
        (SERVICE, "DeviceAdded" | "DeviceRemoved") if path == ROOT => {
            Signal::Path(message.body().deserialize().ok()?)
        }
        (
            "org.freedesktop.NetworkManager.Device.Wireless",
            "AccessPointAdded" | "AccessPointRemoved",
        ) => Signal::Path(message.body().deserialize().ok()?),
        ("org.freedesktop.NetworkManager.Connection.Active", "StateChanged") => {
            let (state, reason) = message.body().deserialize().ok()?;
            Signal::State(state, reason)
        }
        ("org.freedesktop.NetworkManager.Settings.Connection", "Updated" | "Removed") => {
            Signal::Empty
        }
        _ => return None,
    };
    Some(Event {
        path: path.into(),
        interface: interface.into(),
        member: member.into(),
        signal,
    })
}

fn event_arguments(signal: Signal) -> QList<QVariant> {
    let mut args = QList::default();
    match signal {
        Signal::Properties(interface, changed, invalidated) => {
            args.append(QVariant::from(&QString::from(interface.as_str())));
            let properties = arguments(Reply::Properties(changed));
            if let Some(value) = properties.get(0) {
                args.append_clone(value);
            }
            let keys: QStringList = invalidated
                .iter()
                .map(|key| QString::from(key.as_str()))
                .collect();
            args.append(QVariant::from(&keys));
        }
        Signal::Path(path) => args.append(QVariant::from(&QString::from(path.as_str()))),
        Signal::State(state, reason) => {
            args.append(QVariant::from(&state));
            args.append(QVariant::from(&reason));
        }
        Signal::Empty => {}
    }
    args
}

type QtThread = cxx_qt::CxxQtThread<qobject::RustNetworkBus>;

fn post_owner(thread: &QtThread, generation: u64, owner: Option<String>, error: String) {
    let _ = thread.queue(move |mut bus| {
        if bus.rust().generation != generation {
            return;
        }
        let available = owner.is_some();
        {
            let mut state = bus.as_mut().rust_mut();
            state.owner = owner;
            state.request_generation = state.request_generation.wrapping_add(1);
            state.baselines.clear();
        }
        bus.as_mut()
            .owner_changed(available, &QString::from(error.as_str()));
    });
}

fn post_event(thread: &QtThread, generation: u64, owner: String, event: Event) {
    let _ = thread.queue(move |mut bus| {
        if bus.rust().generation != generation
            || bus.rust().owner.as_deref() != Some(owner.as_str())
        {
            return;
        }
        let args = event_arguments(event.signal);
        bus.as_mut().network_signal(
            &QString::from(event.path.as_str()),
            &QString::from(event.interface.as_str()),
            &QString::from(event.member.as_str()),
            &args,
        );
    });
}

async fn lookup_owner(conn: &Connection) -> zbus::Result<Option<String>> {
    match conn
        .call_method(
            Some(DBUS),
            DBUS_PATH,
            Some(DBUS),
            "GetNameOwner",
            &(SERVICE,),
        )
        .await
    {
        Ok(reply) => Ok(Some(reply.body().deserialize()?)),
        Err(error) => {
            let name = match &error {
                zbus::Error::MethodError(name, _, _) => name.as_str(),
                _ => "",
            };
            if name == "org.freedesktop.DBus.Error.NameHasNoOwner" {
                Ok(None)
            } else {
                Err(error)
            }
        }
    }
}

async fn monitor_connection(
    conn: &Connection,
    thread: &QtThread,
    generation: u64,
) -> zbus::Result<()> {
    // Register both matches before querying authority, so startup cannot miss
    // a NetworkManager replacement between the initial probe and subscription.
    let owner_rule = MatchRule::builder()
        .msg_type(zbus::message::Type::Signal)
        .sender(DBUS)?
        .interface(DBUS)?
        .member("NameOwnerChanged")?
        .path(DBUS_PATH)?
        .arg(0, SERVICE)?
        .build();
    let event_rule = MatchRule::builder()
        .msg_type(zbus::message::Type::Signal)
        .sender(SERVICE)?
        .path_namespace(ROOT)?
        .build();
    let mut owners = MessageStream::for_match_rule(owner_rule, conn, Some(32)).await?;
    let mut events = MessageStream::for_match_rule(event_rule, conn, Some(256)).await?;
    let mut owner = lookup_owner(conn).await?;
    post_owner(thread, generation, owner.clone(), String::new());
    loop {
        select! {
            message = owners.next().fuse() => {
                let message = message.ok_or(zbus::Error::Failure("D-Bus owner stream closed".into()))??;
                let (_, old, new): (String, String, String) = message.body().deserialize()?;
                let next = if new.is_empty() { None } else { Some(new) };
                // Ignore transitions already reflected by the initial owner query.
                if owner == next || owner.as_deref().unwrap_or("") != old { continue; }
                owner = next;
                post_owner(thread, generation, owner.clone(), String::new());
            }
            message = events.next().fuse() => {
                let message = message.ok_or(zbus::Error::Failure("NetworkManager signal stream closed".into()))??;
                if let Some(current) = &owner {
                    if let Some(event) = parse_event(&message, current) {
                        post_event(thread, generation, current.clone(), event);
                    }
                }
            }
        }
    }
}

async fn monitor_forever(
    slot: Arc<smol::lock::Mutex<Option<Connection>>>,
    thread: QtThread,
    generation: u64,
) {
    loop {
        let result = match connection(&slot).await {
            Ok(conn) => monitor_connection(&conn, &thread, generation).await,
            Err(error) => Err(error),
        };
        slot.lock().await.take();
        let error = result
            .err()
            .map(|error| error.to_string())
            .unwrap_or_default();
        post_owner(&thread, generation, None, error);
        smol::Timer::after(Duration::from_secs(1)).await;
    }
}

impl qobject::RustNetworkBus {
    fn request(
        mut self: Pin<&mut Self>,
        id: u64,
        path: &QString,
        interface: &QString,
        member: &QString,
        argument: &QString,
        enabled: bool,
        retain: bool,
        token: u64,
        version: u64,
        mode: i32,
        ipv4: &QStringList,
        ipv6: &QStringList,
    ) {
        let write = if token == 0 {
            None
        } else {
            self.as_mut()
                .rust_mut()
                .baselines
                .remove(&token)
                .map(|baseline| Write {
                    baseline,
                    version,
                    mode,
                    ipv4: ipv4.iter().map(String::from).collect(),
                    ipv6: ipv6.iter().map(String::from).collect(),
                })
        };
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
                execute(&slot, &destination, &path, &interface, &member, &argument, enabled, write).await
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
                    Ok(Reply::Coherent(baseline, version)) => {
                        let mut args = settings_projection(&baseline.settings, if retain { id } else { 0 }, None);
                        args.append(QVariant::from(&version));
                        if retain {
                            let mut state = bus.as_mut().rust_mut();
                            while state.baselines.len() >= MAX_BASELINES { state.baselines.pop_first(); }
                            state.baselines.insert(id, baseline);
                        }
                        (QString::default(), QString::default(), args)
                    }
                    Ok(Reply::Settings(baseline)) => {
                        let args = settings_projection(&baseline.settings, if retain { id } else { 0 }, baseline.applied_version);
                        if retain {
                            let mut state = bus.as_mut().rust_mut();
                            while state.baselines.len() >= MAX_BASELINES {
                                state.baselines.pop_first();
                            }
                            state.baselines.insert(id, baseline);
                        }
                        (QString::default(), QString::default(), args)
                    }
                    Ok(reply) => (QString::default(), QString::default(), arguments(reply)),
                    Err((name, message)) => (QString::from(name.as_str()), QString::from(message.as_str()), QList::default()),
                };
                bus.as_mut().completed(id, &name, &message, &args);
            });
        }).detach();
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
        state.baselines.clear();
    }
}

#[cfg(test)]
mod tests {
    use super::*;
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
