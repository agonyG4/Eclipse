use std::collections::HashMap;
use std::pin::Pin;
use std::sync::{Arc, Mutex};

use async_channel::{Receiver, Sender};
use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::{QByteArray, QMap, QMapPair_QString_QVariant, QString, QVariant};
use futures::{FutureExt, StreamExt};
use zbus::zvariant::{OwnedObjectPath, OwnedValue, Structure};
use zbus::{Connection, Proxy};

const FREEDESKTOP_ITEM: &str = "org.freedesktop.StatusNotifierItem";
const KDE_ITEM: &str = "org.kde.StatusNotifierItem";
const PROPERTIES_INTERFACE: &str = "org.freedesktop.DBus.Properties";

#[derive(Clone, Debug, Default)]
struct Pixmap {
    width: i32,
    height: i32,
    argb32_network: Vec<u8>,
}

#[derive(Clone, Debug)]
struct ItemSnapshot {
    service: String,
    object_path: String,
    unique_owner: String,
    generation: u64,
    id: String,
    title: String,
    category: String,
    status: String,
    icon_name: String,
    attention_icon_name: String,
    overlay_icon_name: String,
    icon_theme_path: String,
    pixmaps: Vec<Pixmap>,
    attention_pixmaps: Vec<Pixmap>,
    overlay_pixmaps: Vec<Pixmap>,
    tooltip_title: String,
    tooltip_description: String,
    menu_path: String,
    item_is_menu: bool,
    ready: bool,
}

impl ItemSnapshot {
    fn new(service: String, object_path: String, unique_owner: String, generation: u64) -> Self {
        Self {
            service,
            object_path,
            unique_owner,
            generation,
            id: String::new(),
            title: String::new(),
            category: "ApplicationStatus".to_owned(),
            status: "Unknown".to_owned(),
            icon_name: String::new(),
            attention_icon_name: String::new(),
            overlay_icon_name: String::new(),
            icon_theme_path: String::new(),
            pixmaps: Vec::new(),
            attention_pixmaps: Vec::new(),
            overlay_pixmaps: Vec::new(),
            tooltip_title: String::new(),
            tooltip_description: String::new(),
            menu_path: String::new(),
            item_is_menu: false,
            ready: false,
        }
    }

    fn to_qmap(&self) -> QMap<QMapPair_QString_QVariant> {
        let mut values = QMap::default();
        insert_string(&mut values, "service", &self.service);
        insert_string(&mut values, "objectPath", &self.object_path);
        insert_string(&mut values, "uniqueOwner", &self.unique_owner);
        insert_string(&mut values, "id", &self.id);
        insert_string(&mut values, "title", &self.title);
        insert_string(&mut values, "category", &self.category);
        insert_string(&mut values, "status", &self.status);
        insert_string(&mut values, "iconName", &self.icon_name);
        insert_string(&mut values, "attentionIconName", &self.attention_icon_name);
        insert_string(&mut values, "overlayIconName", &self.overlay_icon_name);
        insert_string(&mut values, "iconThemePath", &self.icon_theme_path);
        insert_string(&mut values, "tooltipTitle", &self.tooltip_title);
        insert_string(&mut values, "tooltipDescription", &self.tooltip_description);
        insert_string(&mut values, "menuPath", &self.menu_path);
        values.insert(
            QString::from("itemIsMenu"),
            QVariant::from(&self.item_is_menu),
        );
        values.insert(QString::from("ready"), QVariant::from(&self.ready));
        values.insert(
            QString::from("generation"),
            QVariant::from(&(self.generation as i64)),
        );
        insert_pixmaps(&mut values, "iconPixmap", &self.pixmaps);
        insert_pixmaps(&mut values, "attentionIconPixmap", &self.attention_pixmaps);
        insert_pixmaps(&mut values, "overlayIconPixmap", &self.overlay_pixmaps);
        values
    }
}

fn insert_string(values: &mut QMap<QMapPair_QString_QVariant>, key: &str, value: &str) {
    values.insert(QString::from(key), QVariant::from(&QString::from(value)));
}

fn insert_pixmaps(values: &mut QMap<QMapPair_QString_QVariant>, prefix: &str, pixmaps: &[Pixmap]) {
    let count = pixmaps.len() as i32;
    values.insert(
        QString::from(format!("{prefix}Count")),
        QVariant::from(&count),
    );
    for (index, pixmap) in pixmaps.iter().enumerate() {
        let index = index.to_string();
        values.insert(
            QString::from(format!("{prefix}Width{index}")),
            QVariant::from(&pixmap.width),
        );
        values.insert(
            QString::from(format!("{prefix}Height{index}")),
            QVariant::from(&pixmap.height),
        );
        values.insert(
            QString::from(format!("{prefix}Bytes{index}")),
            QVariant::from(&QByteArray::from(pixmap.argb32_network.as_slice())),
        );
    }
}

fn owned_value<T>(value: &OwnedValue) -> Option<T>
where
    T: TryFrom<OwnedValue>,
{
    T::try_from(value.try_clone().ok()?).ok()
}

fn property_string(properties: &HashMap<String, OwnedValue>, key: &str) -> String {
    let Some(value) = properties.get(key) else {
        return String::new();
    };
    owned_value::<String>(value)
        .or_else(|| owned_value::<OwnedObjectPath>(value).map(|path| path.as_str().to_owned()))
        .unwrap_or_default()
}

fn parse_pixmaps(value: Option<&OwnedValue>) -> Vec<Pixmap> {
    let Some(value) = value.and_then(owned_value::<Vec<OwnedValue>>) else {
        return Vec::new();
    };
    value
        .into_iter()
        .filter_map(|entry| {
            let structure = Structure::try_from(entry).ok()?;
            let fields = structure.fields();
            if fields.len() != 3 {
                return None;
            }
            let width = i32::try_from(fields[0].try_clone().ok()?).ok()?;
            let height = i32::try_from(fields[1].try_clone().ok()?).ok()?;
            let argb32_network = Vec::<u8>::try_from(fields[2].try_clone().ok()?).ok()?;
            Some(Pixmap {
                width,
                height,
                argb32_network,
            })
        })
        .collect()
}

fn parse_tooltip(value: Option<&OwnedValue>) -> (String, String) {
    let Some(value) = value else {
        return (String::new(), String::new());
    };
    if let Some(title) = owned_value::<String>(value) {
        return (title, String::new());
    }
    let Some(structure) = owned_value::<Structure>(value) else {
        return (String::new(), String::new());
    };
    let fields = structure.fields();
    if fields.len() < 4 {
        return (String::new(), String::new());
    }
    let title = fields[2]
        .try_clone()
        .ok()
        .and_then(|value| String::try_from(value).ok())
        .unwrap_or_default();
    let description = fields[3]
        .try_clone()
        .ok()
        .and_then(|value| String::try_from(value).ok())
        .unwrap_or_default();
    (title, description)
}

fn parse_item_properties(properties: &HashMap<String, OwnedValue>) -> Result<ItemSnapshot, String> {
    if properties.is_empty() {
        return Err("StatusNotifierItem has no properties".to_owned());
    }
    let mut snapshot = ItemSnapshot::new(String::new(), String::new(), String::new(), 0);
    snapshot.id = property_string(properties, "Id");
    snapshot.title = property_string(properties, "Title");
    snapshot.category = property_string(properties, "Category");
    if snapshot.category.is_empty() {
        snapshot.category = "ApplicationStatus".to_owned();
    }
    snapshot.status = match property_string(properties, "Status").as_str() {
        "Passive" => "Passive",
        "Active" => "Active",
        "NeedsAttention" => "NeedsAttention",
        _ => "Unknown",
    }
    .to_owned();
    snapshot.icon_name = property_string(properties, "IconName");
    snapshot.attention_icon_name = property_string(properties, "AttentionIconName");
    snapshot.overlay_icon_name = property_string(properties, "OverlayIconName");
    snapshot.icon_theme_path = property_string(properties, "IconThemePath");
    snapshot.pixmaps = parse_pixmaps(properties.get("IconPixmap"));
    snapshot.attention_pixmaps = parse_pixmaps(properties.get("AttentionIconPixmap"));
    snapshot.overlay_pixmaps = parse_pixmaps(properties.get("OverlayIconPixmap"));
    (snapshot.tooltip_title, snapshot.tooltip_description) =
        parse_tooltip(properties.get("ToolTip"));
    snapshot.menu_path = property_string(properties, "Menu");
    if snapshot.menu_path == "/" {
        snapshot.menu_path.clear();
    }
    snapshot.item_is_menu = properties
        .get("ItemIsMenu")
        .and_then(owned_value::<bool>)
        .unwrap_or(false);
    snapshot.ready = true;
    Ok(snapshot)
}

enum ProxyCommand {
    Activate(i32, i32),
    SecondaryActivate(i32, i32),
    ContextMenu(i32, i32),
    Scroll(i32, String),
}

enum ProxyEvent {
    Refresh(String),
    Status { interface: String, status: String },
}

fn run_is_current(started: bool, current_generation: u64, request_generation: u64) -> bool {
    started && current_generation == request_generation
}

fn apply_status_signal(snapshot: &mut ItemSnapshot, status: &str) {
    snapshot.status = match status {
        "Passive" => "Passive",
        "Active" => "Active",
        "NeedsAttention" => "NeedsAttention",
        _ => "Unknown",
    }
    .to_owned();
}

#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        type QStringList = cxx_qt_lib::QStringList;
        include!("cxx-qt-lib/qvariant.h");
        type QVariant = cxx_qt_lib::QVariant;
        include!("cxx-qt-lib/core/qmap/qmap_QString_QVariant.h");
        type QMap_QString_QVariant = cxx_qt_lib::QMap<cxx_qt_lib::QMapPair_QString_QVariant>;
    }

    extern "RustQt" {
        #[qobject]
        type RustStatusNotifierItemProxy = super::RustStatusNotifierItemProxyRust;
    }

    unsafe extern "RustQt" {
        #[qinvokable]
        fn configure(
            self: Pin<&mut RustStatusNotifierItemProxy>,
            service: &QString,
            object_path: &QString,
            unique_owner: &QString,
            generation: u64,
        );
        #[qinvokable]
        fn start(self: Pin<&mut RustStatusNotifierItemProxy>);
        #[qinvokable]
        fn stop(self: Pin<&mut RustStatusNotifierItemProxy>);
        #[qinvokable]
        fn activate(self: Pin<&mut RustStatusNotifierItemProxy>, x: i32, y: i32);
        #[qinvokable]
        #[cxx_name = "secondaryActivate"]
        fn secondary_activate(self: Pin<&mut RustStatusNotifierItemProxy>, x: i32, y: i32);
        #[qinvokable]
        #[cxx_name = "contextMenu"]
        fn context_menu(self: Pin<&mut RustStatusNotifierItemProxy>, x: i32, y: i32);
        #[qinvokable]
        fn scroll(self: Pin<&mut RustStatusNotifierItemProxy>, delta: i32, orientation: &QString);

        #[qsignal]
        #[cxx_name = "snapshotChanged"]
        fn snapshot_changed(
            self: Pin<&mut RustStatusNotifierItemProxy>,
            snapshot: &QMap_QString_QVariant,
        );
        #[qsignal]
        #[cxx_name = "actionFailed"]
        fn action_failed(
            self: Pin<&mut RustStatusNotifierItemProxy>,
            key: &QString,
            error: &QString,
        );
    }

    impl cxx_qt::Threading for RustStatusNotifierItemProxy {}
}

pub struct RustStatusNotifierItemProxyRust {
    service: String,
    object_path: String,
    unique_owner: String,
    generation: u64,
    run_generation: u64,
    started: bool,
    commands: Option<Sender<ProxyCommand>>,
    listener_cancellations: Arc<Mutex<Vec<Sender<()>>>>,
}

impl Default for RustStatusNotifierItemProxyRust {
    fn default() -> Self {
        Self {
            service: String::new(),
            object_path: String::new(),
            unique_owner: String::new(),
            generation: 0,
            run_generation: 0,
            started: false,
            commands: None,
            listener_cancellations: Arc::new(Mutex::new(Vec::new())),
        }
    }
}

impl qobject::RustStatusNotifierItemProxy {
    fn configure(
        mut self: Pin<&mut Self>,
        service: &QString,
        object_path: &QString,
        unique_owner: &QString,
        generation: u64,
    ) {
        self.as_mut().stop();
        let mut rust = self.as_mut().rust_mut();
        rust.service = String::from(service);
        rust.object_path = String::from(object_path);
        rust.unique_owner = String::from(unique_owner);
        rust.generation = generation;
    }

    fn start(mut self: Pin<&mut Self>) {
        if self.rust().started
            || self.rust().service.is_empty()
            || self.rust().object_path.is_empty()
        {
            return;
        }
        let run_generation = self.rust().run_generation.saturating_add(1);
        let (command_sender, command_receiver) = async_channel::unbounded();
        if let Ok(mut cancellations) = self.rust().listener_cancellations.lock() {
            cancellations.clear();
        }
        let qt_thread = self.qt_thread();
        let (key, service, object_path, unique_owner, generation) = {
            let mut rust = self.as_mut().rust_mut();
            rust.run_generation = run_generation;
            rust.started = true;
            rust.commands = Some(command_sender);
            (
                format!("{}|{}", rust.service, rust.object_path),
                rust.service.clone(),
                rust.object_path.clone(),
                rust.unique_owner.clone(),
                rust.generation,
            )
        };
        let listener_cancellations = self.rust().listener_cancellations.clone();
        smol::spawn(async move {
            run_item_proxy(
                qt_thread,
                run_generation,
                ItemProxyIdentity {
                    key,
                    service,
                    object_path,
                    unique_owner,
                    generation,
                },
                command_receiver,
                listener_cancellations,
            )
            .await;
        })
        .detach();
    }

    fn stop(mut self: Pin<&mut Self>) {
        let mut rust = self.as_mut().rust_mut();
        rust.started = false;
        rust.run_generation = rust.run_generation.saturating_add(1);
        rust.commands = None;
        if let Ok(mut cancellations) = rust.listener_cancellations.lock() {
            cancel_signal_listeners(&mut cancellations);
        }
    }

    fn activate(self: Pin<&mut Self>, x: i32, y: i32) {
        enqueue_command(self.as_ref().get_ref(), ProxyCommand::Activate(x, y));
    }

    fn secondary_activate(self: Pin<&mut Self>, x: i32, y: i32) {
        enqueue_command(
            self.as_ref().get_ref(),
            ProxyCommand::SecondaryActivate(x, y),
        );
    }

    fn context_menu(self: Pin<&mut Self>, x: i32, y: i32) {
        enqueue_command(self.as_ref().get_ref(), ProxyCommand::ContextMenu(x, y));
    }

    fn scroll(self: Pin<&mut Self>, delta: i32, orientation: &QString) {
        enqueue_command(
            self.as_ref().get_ref(),
            ProxyCommand::Scroll(delta, String::from(orientation)),
        );
    }
}

fn enqueue_command(proxy: &qobject::RustStatusNotifierItemProxy, command: ProxyCommand) {
    if let Some(sender) = &proxy.rust().commands {
        let _ = sender.try_send(command);
    }
}

fn post_snapshot(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustStatusNotifierItemProxy>,
    run_generation: u64,
    snapshot: ItemSnapshot,
) {
    let _ = qt_thread.queue(move |mut object| {
        if run_is_current(
            object.rust().started,
            object.rust().run_generation,
            run_generation,
        ) {
            object.as_mut().snapshot_changed(&snapshot.to_qmap());
        }
    });
}

fn post_action_error(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustStatusNotifierItemProxy>,
    run_generation: u64,
    key: String,
    error: String,
) {
    let _ = qt_thread.queue(move |mut object| {
        if run_is_current(
            object.rust().started,
            object.rust().run_generation,
            run_generation,
        ) {
            object
                .as_mut()
                .action_failed(&QString::from(key), &QString::from(error));
        }
    });
}

async fn get_properties(
    connection: &Connection,
    service: &str,
    object_path: &str,
    interface: &str,
) -> zbus::Result<HashMap<String, OwnedValue>> {
    let proxy = Proxy::new_owned(
        connection.clone(),
        service.to_owned(),
        object_path.to_owned(),
        PROPERTIES_INTERFACE,
    )
    .await?;
    proxy.call("GetAll", &(interface,)).await
}

async fn watch_signal(
    connection: Connection,
    service: String,
    object_path: String,
    interface: String,
    signal_name: &'static str,
    event_sender: Sender<ProxyEvent>,
) -> Result<Sender<()>, String> {
    let (cancel_sender, cancellation) = async_channel::bounded::<()>(1);
    let (ready_sender, ready_receiver) = async_channel::bounded::<Result<(), String>>(1);
    smol::spawn(async move {
        let proxy = match Proxy::new_owned(connection, service, object_path, interface.clone()).await {
            Ok(proxy) => proxy,
            Err(error) => {
                let _ = ready_sender.send(Err(error.to_string())).await;
                return;
            }
        };
        let mut stream = match proxy.receive_signal(signal_name).await {
            Ok(stream) => stream,
            Err(error) => {
                let _ = ready_sender.send(Err(error.to_string())).await;
                return;
            }
        };
        if ready_sender.send(Ok(())).await.is_err() {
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
            let event = if signal_name == "NewStatus" {
                message
                    .body()
                    .deserialize::<(String,)>()
                    .ok()
                    .map(|(status,)| ProxyEvent::Status {
                        interface: interface.clone(),
                        status,
                    })
            } else {
                Some(ProxyEvent::Refresh(interface.clone()))
            };
            if let Some(event) = event
                && event_sender.send(event).await.is_err()
            {
                return;
            }
        }
    })
    .detach();
    match ready_receiver.recv().await {
        Ok(Ok(())) => Ok(cancel_sender),
        Ok(Err(error)) => Err(error),
        Err(_) => Err("signal listener stopped before it was ready".to_owned()),
    }
}

async fn watch_properties_changed(
    connection: Connection,
    service: String,
    object_path: String,
    item_interface: String,
    event_sender: Sender<ProxyEvent>,
) -> Result<Sender<()>, String> {
    let (cancel_sender, cancellation) = async_channel::bounded::<()>(1);
    let (ready_sender, ready_receiver) = async_channel::bounded::<Result<(), String>>(1);
    smol::spawn(async move {
        let proxy = match Proxy::new_owned(
            connection,
            service,
            object_path,
            PROPERTIES_INTERFACE,
        )
        .await
        {
            Ok(proxy) => proxy,
            Err(error) => {
                let _ = ready_sender.send(Err(error.to_string())).await;
                return;
            }
        };
        let mut stream = match proxy.receive_signal("PropertiesChanged").await {
            Ok(stream) => stream,
            Err(error) => {
                let _ = ready_sender.send(Err(error.to_string())).await;
                return;
            }
        };
        if ready_sender.send(Ok(())).await.is_err() {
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
            let interface = message
                .body()
                .deserialize::<(String, HashMap<String, OwnedValue>, Vec<String>)>()
                .ok()
                .map(|(interface, _, _)| interface);
            if interface.as_deref() == Some(item_interface.as_str())
                && event_sender
                    .send(ProxyEvent::Refresh(item_interface.clone()))
                    .await
                    .is_err()
            {
                return;
            }
        }
    })
    .detach();
    match ready_receiver.recv().await {
        Ok(Ok(())) => Ok(cancel_sender),
        Ok(Err(error)) => Err(error),
        Err(_) => Err("property listener stopped before it was ready".to_owned()),
    }
}

async fn install_signal_listeners(
    connection: &Connection,
    service: &str,
    object_path: &str,
    interface: &str,
    event_sender: &Sender<ProxyEvent>,
    shared_cancellations: &Arc<Mutex<Vec<Sender<()>>>>,
    commands: &Receiver<ProxyCommand>,
) -> Vec<Sender<()>> {
    let mut cancellations = Vec::new();
    for signal in [
        "NewTitle",
        "NewIcon",
        "NewAttentionIcon",
        "NewOverlayIcon",
        "NewToolTip",
        "NewStatus",
    ] {
        if let Ok(cancel) = watch_signal(
            connection.clone(),
            service.to_owned(),
            object_path.to_owned(),
            interface.to_owned(),
            signal,
            event_sender.clone(),
        )
        .await
        {
            if commands.is_closed() {
                let _ = cancel.try_send(());
            } else {
                if let Ok(mut shared) = shared_cancellations.lock() {
                    shared.push(cancel.clone());
                }
                cancellations.push(cancel);
            }
        }
    }
    if let Ok(cancel) = watch_properties_changed(
        connection.clone(),
        service.to_owned(),
        object_path.to_owned(),
        interface.to_owned(),
        event_sender.clone(),
    )
    .await
    {
        if commands.is_closed() {
            let _ = cancel.try_send(());
        } else {
            if let Ok(mut shared) = shared_cancellations.lock() {
                shared.push(cancel.clone());
            }
            cancellations.push(cancel);
        }
    }
    cancellations
}

fn cancel_signal_listeners(cancellations: &mut Vec<Sender<()>>) {
    for cancellation in cancellations.drain(..) {
        let _ = cancellation.try_send(());
    }
}

async fn call_action(proxy: &Proxy<'_>, command: ProxyCommand) -> Result<(), zbus::Error> {
    match command {
        ProxyCommand::Activate(x, y) => proxy.call_method("Activate", &(x, y)).await.map(|_| ()),
        ProxyCommand::SecondaryActivate(x, y) => proxy
            .call_method("SecondaryActivate", &(x, y))
            .await
            .map(|_| ()),
        ProxyCommand::ContextMenu(x, y) => {
            proxy.call_method("ContextMenu", &(x, y)).await.map(|_| ())
        }
        ProxyCommand::Scroll(delta, orientation) => proxy
            .call_method("Scroll", &(delta, orientation))
            .await
            .map(|_| ()),
    }
}

struct ItemProxyIdentity {
    key: String,
    service: String,
    object_path: String,
    unique_owner: String,
    generation: u64,
}

async fn run_item_proxy(
    qt_thread: cxx_qt::CxxQtThread<qobject::RustStatusNotifierItemProxy>,
    run_generation: u64,
    identity: ItemProxyIdentity,
    commands: Receiver<ProxyCommand>,
    shared_cancellations: Arc<Mutex<Vec<Sender<()>>>>,
) {
    let ItemProxyIdentity {
        key,
        service,
        object_path,
        unique_owner,
        generation,
    } = identity;
    let connection = match Connection::session().await {
        Ok(connection) => connection,
        Err(error) => {
            post_action_error(&qt_thread, run_generation, key, error.to_string());
            return;
        }
    };
    let (event_sender, event_receiver) = async_channel::unbounded();
    let mut cancellations = install_signal_listeners(
        &connection,
        &service,
        &object_path,
        FREEDESKTOP_ITEM,
        &event_sender,
        &shared_cancellations,
        &commands,
    )
    .await;
    let mut snapshot = ItemSnapshot::new(
        service.clone(),
        object_path.clone(),
        unique_owner.clone(),
        generation,
    );
    let (interface, initial_properties) =
        match get_properties(&connection, &service, &object_path, FREEDESKTOP_ITEM).await {
            Ok(properties) => (FREEDESKTOP_ITEM, Ok(properties)),
            Err(_) => {
                let mut kde_cancellations = install_signal_listeners(
                    &connection,
                    &service,
                    &object_path,
                    KDE_ITEM,
                    &event_sender,
                    &shared_cancellations,
                    &commands,
                )
                .await;
                cancel_signal_listeners(&mut cancellations);
                cancellations.append(&mut kde_cancellations);
                match get_properties(&connection, &service, &object_path, KDE_ITEM).await {
                    Ok(properties) => (KDE_ITEM, Ok(properties)),
                    Err(error) => {
                        post_action_error(
                            &qt_thread,
                            run_generation,
                            key.clone(),
                            error.to_string(),
                        );
                        (KDE_ITEM, Err(()))
                    }
                }
            }
        };
    if let Ok(properties) = initial_properties {
        match parse_item_properties(&properties) {
            Ok(mut next) => {
                next.service = service.clone();
                next.object_path = object_path.clone();
                next.unique_owner = unique_owner.clone();
                next.generation = generation;
                snapshot = next;
                post_snapshot(&qt_thread, run_generation, snapshot.clone());
            }
            Err(error) => post_action_error(&qt_thread, run_generation, key.clone(), error),
        }
    }

    let item_proxy = match Proxy::new_owned(
        connection.clone(),
        service.clone(),
        object_path.clone(),
        interface,
    )
    .await
    {
        Ok(proxy) => proxy,
        Err(error) => {
            cancel_signal_listeners(&mut cancellations);
            post_action_error(&qt_thread, run_generation, key, error.to_string());
            return;
        }
    };
    'event_loop: loop {
        let command = commands.recv().fuse();
        let event = event_receiver.recv().fuse();
        futures::pin_mut!(command, event);
        futures::select! {
            command = command => match command {
                Ok(command) => {
                    if let Err(error) = call_action(&item_proxy, command).await {
                        post_action_error(&qt_thread, run_generation, key.clone(), error.to_string());
                    }
                }
                Err(_) => break 'event_loop,
            },
            event = event => match event {
                Ok(ProxyEvent::Status { interface: event_interface, status })
                    if event_interface == interface => {
                    apply_status_signal(&mut snapshot, &status);
                    post_snapshot(&qt_thread, run_generation, snapshot.clone());
                }
                Ok(ProxyEvent::Refresh(event_interface)) if event_interface == interface => match get_properties(
                    &connection,
                    &service,
                    &object_path,
                    interface,
                ).await {
                    Ok(properties) => match parse_item_properties(&properties) {
                        Ok(mut next) => {
                            next.service = service.clone();
                            next.object_path = object_path.clone();
                            next.unique_owner = snapshot.unique_owner.clone();
                            next.generation = generation;
                            snapshot = next;
                            post_snapshot(&qt_thread, run_generation, snapshot.clone());
                        }
                        Err(error) => post_action_error(&qt_thread, run_generation, key.clone(), error),
                    },
                    Err(error) => post_action_error(&qt_thread, run_generation, key.clone(), error.to_string()),
                },
                Ok(_) => {}
                Err(_) => break 'event_loop,
            },
            complete => break 'event_loop,
        }
    }
    cancel_signal_listeners(&mut cancellations);
}

#[cfg(test)]
mod tests {
    use super::{
        ItemSnapshot, apply_status_signal, parse_item_properties, parse_tooltip, run_is_current,
    };
    use std::collections::HashMap;
    use zbus::zvariant::{OwnedValue, Str};

    #[test]
    fn item_properties_use_protocol_defaults_when_optional_fields_are_missing() {
        let properties =
            HashMap::from([("Title".to_owned(), OwnedValue::from(Str::from("Tray item")))]);

        let snapshot = parse_item_properties(&properties).expect("nonempty properties are valid");

        assert_eq!(snapshot.title, "Tray item");
        assert_eq!(snapshot.category, "ApplicationStatus");
        assert_eq!(snapshot.status, "Unknown");
        assert!(snapshot.ready);
    }

    #[test]
    fn queued_updates_are_rejected_after_stop_changes_the_run_generation() {
        assert!(!run_is_current(false, 2, 1));
    }

    #[test]
    fn string_tooltips_are_used_as_the_title() {
        let title = OwnedValue::from(Str::from("Simple tooltip"));

        assert_eq!(
            parse_tooltip(Some(&title)),
            ("Simple tooltip".to_owned(), String::new())
        );
    }

    #[test]
    fn status_signal_does_not_mark_missing_initial_properties_ready() {
        let mut snapshot = ItemSnapshot::new(
            "org.example.Tray".to_owned(),
            "/StatusNotifierItem".to_owned(),
            ":1.22".to_owned(),
            1,
        );

        apply_status_signal(&mut snapshot, "NeedsAttention");

        assert_eq!(snapshot.status, "NeedsAttention");
        assert!(!snapshot.ready);
    }
}
