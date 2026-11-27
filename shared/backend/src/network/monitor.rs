//! Daemon authority tracking and signal subscription.
use super::{
    Connection, DBUS, DBUS_PATH, PROPERTIES, Properties, ROOT, Reply, SERVICE, arguments,
    connection, qobject,
};
use cxx_qt::CxxQtType;
use cxx_qt_lib::{QList, QString, QStringList, QVariant};
use futures::{FutureExt, StreamExt, select};
use std::{sync::Arc, time::Duration};
use zbus::{MatchRule, Message, MessageStream, zvariant::OwnedObjectPath};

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

pub(super) type QtThread = cxx_qt::CxxQtThread<qobject::RustNetworkBus>;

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
            state.tracked_paths.clear();
            state.dns_permission.take();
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
        if event.path != ROOT && !bus.rust().tracked_paths.contains(&event.path) {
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

pub(super) async fn monitor_forever(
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
