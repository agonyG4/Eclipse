//! QObject adapter that drives the asynchronous DBusMenu client from Qt.

use std::{collections::HashSet, pin::Pin};

use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::{QString, QVariant};
use futures::{FutureExt, StreamExt};
use zbus::Connection;

use super::menu::{MenuLimits, MenuNode, MenuValue};
use super::menu_client::{DBusMenuClient, MenuClientEvent, MenuClientIdentity};

#[derive(Clone)]
enum Command {
    Present(i32),
    Refresh(i32),
    Activate(i32),
}

#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qvariant.h");
        type QVariant = cxx_qt_lib::QVariant;
    }

    extern "RustQt" {
        #[qobject]
        #[qproperty(QString, menu_path, cxx_name = "menuPath", READ = menu_path, NOTIFY = changed)]
        #[qproperty(u64, item_generation, cxx_name = "itemGeneration", READ = item_generation, NOTIFY = changed)]
        #[qproperty(u32, revision, READ = revision, NOTIFY = changed)]
        #[qproperty(bool, loading, READ = loading, NOTIFY = changed)]
        #[qproperty(i32, state, READ = state, NOTIFY = changed)]
        type RustDBusMenuController = super::RustDBusMenuControllerRust;
    }

    unsafe extern "RustQt" {
        #[cxx_name = "menuPath"]
        fn menu_path(self: &RustDBusMenuController) -> QString;
        #[cxx_name = "itemGeneration"]
        fn item_generation(self: &RustDBusMenuController) -> u64;
        fn revision(self: &RustDBusMenuController) -> u32;
        fn loading(self: &RustDBusMenuController) -> bool;
        fn state(self: &RustDBusMenuController) -> i32;

        #[qinvokable]
        fn configure(
            self: Pin<&mut RustDBusMenuController>,
            destination: &QString,
            menu_path: &QString,
            item_generation: u64,
        );
        #[qinvokable]
        fn load(self: Pin<&mut RustDBusMenuController>);
        #[qinvokable]
        #[cxx_name = "prepareForPresentation"]
        fn prepare_for_presentation(self: Pin<&mut RustDBusMenuController>, node_id: i32);
        #[qinvokable]
        #[cxx_name = "aboutToShow"]
        fn about_to_show(self: Pin<&mut RustDBusMenuController>, node_id: i32);
        #[qinvokable]
        fn activate(self: Pin<&mut RustDBusMenuController>, node_id: i32);
        #[qinvokable]
        #[cxx_name = "requestLayout"]
        fn request_layout(self: Pin<&mut RustDBusMenuController>, node_id: i32);
        #[qinvokable]
        fn stop(self: Pin<&mut RustDBusMenuController>);

        #[qsignal]
        fn changed(self: Pin<&mut RustDBusMenuController>);
        #[qsignal]
        #[cxx_name = "menuContentChanged"]
        fn menu_content_changed(self: Pin<&mut RustDBusMenuController>);
        #[qsignal]
        #[cxx_name = "layoutReady"]
        fn layout_ready(
            self: Pin<&mut RustDBusMenuController>,
            revision: u32,
            requested_parent_id: i32,
            root: &QVariant,
        );
        #[qsignal]
        #[cxx_name = "propertiesReady"]
        fn properties_ready(self: Pin<&mut RustDBusMenuController>, payload: &QVariant);
        #[qsignal]
        #[cxx_name = "actionRequested"]
        fn action_requested(
            self: Pin<&mut RustDBusMenuController>,
            node_id: i32,
            event_name: &QString,
        );
        #[qsignal]
        fn failed(self: Pin<&mut RustDBusMenuController>, message: &QString);
    }

    impl cxx_qt::Threading for RustDBusMenuController {}
}

#[derive(Default)]
pub struct RustDBusMenuControllerRust {
    destination: String,
    menu_path: String,
    item_generation: u64,
    run_generation: u64,
    revision: u32,
    state: i32,
    root_state: i32,
    loading: bool,
    pending_presentations: HashSet<i32>,
    commands: Option<async_channel::Sender<Command>>,
    cancel_sender: Option<async_channel::Sender<()>>,
}

impl qobject::RustDBusMenuController {
    fn menu_path(&self) -> QString {
        QString::from(&self.rust().menu_path)
    }

    fn item_generation(&self) -> u64 {
        self.rust().item_generation
    }

    fn revision(&self) -> u32 {
        self.rust().revision
    }

    fn loading(&self) -> bool {
        self.rust().loading
    }

    fn state(&self) -> i32 {
        self.rust().state
    }

    fn configure(
        mut self: Pin<&mut Self>,
        destination: &QString,
        menu_path: &QString,
        item_generation: u64,
    ) {
        self.as_mut().stop();
        let mut rust = self.as_mut().rust_mut();
        rust.destination = String::from(destination);
        rust.menu_path = String::from(menu_path);
        rust.item_generation = item_generation;
        rust.revision = 0;
        rust.state = 1; // Unloaded
        rust.root_state = 1;
    }

    fn load(mut self: Pin<&mut Self>) {
        self.as_mut().prepare_for_presentation(0);
    }

    fn prepare_for_presentation(mut self: Pin<&mut Self>, node_id: i32) {
        if self.rust().menu_path.is_empty() {
            return;
        }
        if self.rust().pending_presentations.contains(&node_id) {
            return;
        }
        if self.rust().commands.is_none() {
            self.as_mut().start_worker();
        }
        if let Some(commands) = &self.rust().commands {
            let _ = commands.try_send(Command::Present(node_id));
        }
        let mut rust = self.as_mut().rust_mut();
        rust.pending_presentations.insert(node_id);
        rust.loading = true;
        rust.state = 2; // Loading
        self.as_mut().changed();
    }

    fn about_to_show(self: Pin<&mut Self>, node_id: i32) {
        self.prepare_for_presentation(node_id);
    }

    fn activate(self: Pin<&mut Self>, node_id: i32) {
        if let Some(commands) = &self.rust().commands {
            let _ = commands.try_send(Command::Activate(node_id));
        }
    }

    fn request_layout(mut self: Pin<&mut Self>, node_id: i32) {
        if self.rust().menu_path.is_empty() || self.rust().pending_presentations.contains(&node_id)
        {
            return;
        }
        if self.rust().commands.is_none() {
            self.as_mut().start_worker();
        }
        if let Some(commands) = &self.rust().commands {
            let _ = commands.try_send(Command::Refresh(node_id));
        }
        let mut rust = self.as_mut().rust_mut();
        rust.pending_presentations.insert(node_id);
        rust.loading = true;
        rust.state = 2; // Loading
        self.as_mut().changed();
    }

    fn stop(mut self: Pin<&mut Self>) {
        let mut rust = self.as_mut().rust_mut();
        rust.run_generation = rust.run_generation.saturating_add(1);
        rust.commands = None;
        if let Some(cancel) = rust.cancel_sender.take() {
            cancel.close();
        }
        rust.loading = false;
        rust.state = 6; // Stopped
        rust.pending_presentations.clear();
        self.as_mut().changed();
    }

    fn start_worker(mut self: Pin<&mut Self>) {
        let (commands, receiver) = async_channel::unbounded();
        let (cancel_sender, cancel_receiver) = async_channel::bounded(1);
        let generation = {
            let mut rust = self.as_mut().rust_mut();
            rust.run_generation = rust.run_generation.saturating_add(1);
            rust.commands = Some(commands);
            rust.cancel_sender = Some(cancel_sender);
            rust.run_generation
        };
        let (qt_thread, destination, menu_path, item_generation) = (
            self.qt_thread(),
            self.rust().destination.clone(),
            self.rust().menu_path.clone(),
            self.rust().item_generation,
        );
        smol::spawn(async move {
            let result = cancel_on_stop(
                run_controller(
                    qt_thread.clone(),
                    generation,
                    destination,
                    menu_path,
                    item_generation,
                    receiver,
                ),
                cancel_receiver,
            )
            .await;
            if let Some(result) = result {
                post_worker_finished(&qt_thread, generation, result);
            }
        })
        .detach();
    }
}

async fn run_controller(
    qt_thread: cxx_qt::CxxQtThread<qobject::RustDBusMenuController>,
    run_generation: u64,
    destination: String,
    menu_path: String,
    item_generation: u64,
    commands: async_channel::Receiver<Command>,
) -> Result<(), String> {
    let connection = match Connection::session().await {
        Ok(connection) => connection,
        Err(error) => return Err(error.to_string()),
    };
    let identity = MenuClientIdentity {
        destination,
        object_path: menu_path,
        item_generation,
    };
    let mut client = DBusMenuClient::new(connection, identity, MenuLimits::default());
    let mut signals = match client.subscribe().await {
        Ok(stream) => stream,
        Err(error) => return Err(error.to_string()),
    };

    let mut root_loaded = false;
    loop {
        futures::select! {
            command = commands.recv().fuse() => match command {
                Ok(Command::Present(node_id)) => {
                    let initial_root = node_id == 0 && !root_loaded;
                    match client.prepare_for_presentation(node_id, initial_root).await {
                        Ok(event) => {
                            if node_id == 0 && matches!(event, MenuClientEvent::Layout(_)) {
                                root_loaded = true;
                            }
                            post_event(&qt_thread, run_generation, node_id, event)
                        }
                        Err(error) => post_failure(&qt_thread, run_generation, error.to_string()),
                    }
                }
                Ok(Command::Activate(node_id)) => match client.activate(node_id).await {
                    Ok(event) => post_event(&qt_thread, run_generation, node_id, event),
                    Err(error) => post_action_failure(&qt_thread, run_generation, error.to_string()),
                },
                Ok(Command::Refresh(node_id)) => match client.get_layout(node_id).await {
                    Ok(event) => {
                        if node_id == 0 && matches!(event, MenuClientEvent::Layout(_)) {
                            root_loaded = true;
                        }
                        post_event(&qt_thread, run_generation, node_id, event);
                    }
                    Err(error) => post_failure(&qt_thread, run_generation, error.to_string()),
                },
                Err(_) => return Ok(()),
            },
            message = signals.next().fuse() => {
                let message = match message {
                    Some(Ok(message)) => message,
                    Some(Err(error)) => return Err(error.to_string()),
                    None => return Err("DBusMenu signal stream ended".to_owned()),
                };
                match client.decode_signal(&message) {
                    Ok(Some(MenuClientEvent::LayoutUpdated { revision, parent_id })) => {
                        if revision >= client.revision() {
                            match client.get_layout(parent_id).await {
                                Ok(event) => {
                                    if parent_id == 0 && matches!(event, MenuClientEvent::Layout(_)) {
                                        root_loaded = true;
                                    }
                                    post_event(&qt_thread, run_generation, parent_id, event)
                                }
                                Err(error) => post_failure(&qt_thread, run_generation, error.to_string()),
                            }
                        }
                    }
                    Ok(Some(MenuClientEvent::PropertiesUpdated { updated, removed })) => {
                        post_properties(&qt_thread, run_generation, updated, removed);
                    }
                    _ => {}
                }
            }
        }
    }
}

async fn cancel_on_stop<F>(
    operation: F,
    cancellation: async_channel::Receiver<()>,
) -> Option<F::Output>
where
    F: std::future::Future,
{
    use futures::FutureExt;
    let operation = operation.fuse();
    let cancellation = cancellation.recv().fuse();
    futures::pin_mut!(operation, cancellation);
    match futures::future::select(operation, cancellation).await {
        futures::future::Either::Left((result, _)) => Some(result),
        futures::future::Either::Right(_) => None,
    }
}

fn finish_worker(state: &mut RustDBusMenuControllerRust, generation: u64, error: Option<String>) {
    if state.run_generation != generation {
        return;
    }
    state.commands = None;
    if let Some(cancel) = state.cancel_sender.take() {
        cancel.close();
    }
    state.pending_presentations.clear();
    state.loading = false;
    if error.is_some() {
        state.state = 5; // Error
        state.root_state = 5;
    }
}

fn complete_presentation(
    state: &mut RustDBusMenuControllerRust,
    node_id: i32,
    root_state_update: Option<i32>,
) {
    state.pending_presentations.remove(&node_id);
    if let Some(root_state) = root_state_update {
        state.root_state = root_state;
    }
    state.loading = !state.pending_presentations.is_empty();
    state.state = if state.loading { 2 } else { state.root_state };
}

fn post_worker_finished(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustDBusMenuController>,
    generation: u64,
    result: Result<(), String>,
) {
    let error = result.err();
    let error_signal = error.clone().map(QString::from);
    let _ = qt_thread.queue(move |mut controller| {
        if controller.rust().run_generation != generation {
            return;
        }
        finish_worker(controller.as_mut().rust_mut().get_mut(), generation, error);
        if let Some(message) = error_signal {
            controller.as_mut().failed(&message);
        }
        controller.as_mut().changed();
    });
}

#[cfg(test)]
mod lifecycle_tests {
    use super::*;

    #[test]
    fn stop_cancels_a_pending_request_and_connection_failure_can_retry() {
        smol::block_on(async {
            let (cancel_sender, cancel_receiver) = async_channel::bounded(1);
            let (started_sender, started_receiver) = async_channel::bounded(1);
            let pending_request = async move {
                started_sender
                    .send(())
                    .await
                    .expect("test receiver is alive");
                futures::future::pending::<()>().await;
            };
            let worker = smol::spawn(cancel_on_stop(pending_request, cancel_receiver));
            started_receiver
                .recv()
                .await
                .expect("pending D-Bus request has started");
            cancel_sender.close();
            assert_eq!(worker.await, None);

            let (command_sender, _command_receiver) = async_channel::unbounded();
            let (cancel_sender, _cancel_receiver) = async_channel::bounded(1);
            let mut state = RustDBusMenuControllerRust {
                run_generation: 3,
                state: 2,
                loading: true,
                commands: Some(command_sender),
                cancel_sender: Some(cancel_sender),
                pending_presentations: HashSet::from([0]),
                ..Default::default()
            };
            finish_worker(&mut state, 3, Some("session bus unavailable".to_owned()));
            assert!(state.commands.is_none());
            assert!(!state.loading);
            assert_eq!(state.state, 5);
            assert!(state.pending_presentations.is_empty());
            assert!(
                state.commands.is_none(),
                "the next request starts a fresh worker"
            );
        });
    }

    #[test]
    fn submenu_empty_layout_does_not_override_root_state_or_finish_pending_root() {
        let mut state = RustDBusMenuControllerRust {
            state: 2,
            root_state: 3,
            loading: true,
            pending_presentations: HashSet::from([0, 10]),
            ..Default::default()
        };

        // The empty submenu response completes only its own request.
        complete_presentation(&mut state, 10, None);
        assert!(state.loading);
        assert_eq!(state.state, 2);
        assert_eq!(state.root_state, 3);

        // Even if the root returns empty, another in-flight request keeps Loading.
        state.pending_presentations.insert(10);
        complete_presentation(&mut state, 0, Some(4));
        assert!(state.loading);
        assert_eq!(state.state, 2);
        assert_eq!(state.root_state, 4);

        complete_presentation(&mut state, 10, None);
        assert!(!state.loading);
        assert_eq!(state.state, 4);
        assert_eq!(state.root_state, 4);
    }

    #[test]
    fn about_to_show_false_keeps_an_empty_root_empty() {
        let mut state = RustDBusMenuControllerRust {
            state: 2,
            root_state: 4,
            loading: true,
            pending_presentations: HashSet::from([0]),
            ..Default::default()
        };
        complete_presentation(&mut state, 0, None);
        assert!(!state.loading);
        assert_eq!(state.state, 4);
        assert_eq!(state.root_state, 4);
    }
}

fn post_event(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustDBusMenuController>,
    generation: u64,
    requested_parent_id: i32,
    event: MenuClientEvent,
) {
    match event {
        MenuClientEvent::Layout(layout) => {
            let root = node_to_variant(&layout.root);
            let revision = layout.revision;
            let _ = qt_thread.queue(move |mut controller| {
                if controller.rust().run_generation != generation {
                    return;
                }
                controller.as_mut().rust_mut().revision = revision;
                {
                    let rust = controller.as_mut().rust_mut();
                    let root_state =
                        (requested_parent_id == 0).then_some(if layout.root.children.is_empty() {
                            4
                        } else {
                            3
                        });
                    complete_presentation(rust.get_mut(), requested_parent_id, root_state);
                }
                controller
                    .as_mut()
                    .layout_ready(revision, requested_parent_id, &root);
                controller.as_mut().menu_content_changed();
                controller.as_mut().changed();
            });
        }
        MenuClientEvent::ActionRequested {
            node_id,
            event_name,
        } => {
            let event_name = QString::from(event_name);
            let _ = qt_thread.queue(move |mut controller| {
                if controller.rust().run_generation == generation {
                    controller.as_mut().action_requested(node_id, &event_name);
                }
            });
        }
        MenuClientEvent::Idle => {
            let _ = qt_thread.queue(move |mut controller| {
                if controller.rust().run_generation == generation {
                    let rust = controller.as_mut().rust_mut();
                    complete_presentation(rust.get_mut(), requested_parent_id, None);
                    controller.as_mut().changed();
                }
            });
        }
        _ => {}
    }
}

fn post_properties(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustDBusMenuController>,
    generation: u64,
    updated: Vec<(i32, Vec<(String, MenuValue)>)>,
    removed: Vec<(i32, Vec<String>)>,
) {
    let payload = QVariant::from(&QString::from(properties_to_json(&updated, &removed)));
    let _ = qt_thread.queue(move |mut controller| {
        if controller.rust().run_generation == generation {
            controller.as_mut().properties_ready(&payload);
            controller.as_mut().menu_content_changed();
        }
    });
}

fn properties_to_json(
    updated: &[(i32, Vec<(String, MenuValue)>)],
    removed: &[(i32, Vec<String>)],
) -> String {
    let updated = updated
        .iter()
        .map(|(id, values)| {
            let values = values
                .iter()
                .map(|(key, value)| {
                    let (kind, value) = match value {
                        MenuValue::Text(value) => ("text", format!("\"{}\"", json_escape(value))),
                        MenuValue::Bytes(value) => ("bytes", format!("\"{}\"", hex(value))),
                        MenuValue::Integer(value) => ("integer", value.to_string()),
                        MenuValue::Boolean(value) => ("boolean", value.to_string()),
                    };
                    format!("\"{}\":{{\"{}\":{value}}}", json_escape(key), kind)
                })
                .collect::<Vec<_>>()
                .join(",");
            format!("{{\"id\":{id},\"properties\":{{{values}}}}}")
        })
        .collect::<Vec<_>>()
        .join(",");
    let removed = removed
        .iter()
        .map(|(id, keys)| {
            let keys = keys
                .iter()
                .map(|key| format!("\"{}\"", json_escape(key)))
                .collect::<Vec<_>>()
                .join(",");
            format!("{{\"id\":{id},\"properties\":[{keys}]}}")
        })
        .collect::<Vec<_>>()
        .join(",");
    format!("{{\"updated\":[{updated}],\"removed\":[{removed}]}}")
}

fn json_escape(value: &str) -> String {
    let mut output = String::with_capacity(value.len() + 2);
    for ch in value.chars() {
        match ch {
            '"' => output.push_str("\\\""),
            '\\' => output.push_str("\\\\"),
            '\n' => output.push_str("\\n"),
            '\r' => output.push_str("\\r"),
            '\t' => output.push_str("\\t"),
            ch if ch < ' ' => output.push_str(&format!("\\u{:04x}", ch as u32)),
            ch => output.push(ch),
        }
    }
    output
}

fn post_failure(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustDBusMenuController>,
    generation: u64,
    error: String,
) {
    let error = QString::from(error);
    let _ = qt_thread.queue(move |mut controller| {
        if controller.rust().run_generation == generation {
            controller.as_mut().rust_mut().loading = false;
            controller.as_mut().rust_mut().state = 5; // Error
            controller.as_mut().rust_mut().root_state = 5;
            controller.as_mut().rust_mut().pending_presentations.clear();
            controller.as_mut().failed(&error);
            controller.as_mut().changed();
        }
    });
}

fn post_action_failure(
    qt_thread: &cxx_qt::CxxQtThread<qobject::RustDBusMenuController>,
    generation: u64,
    error: String,
) {
    let error = QString::from(error);
    let _ = qt_thread.queue(move |mut controller| {
        if controller.rust().run_generation == generation {
            controller.as_mut().failed(&error);
        }
    });
}

fn node_to_variant(node: &MenuNode) -> QVariant {
    // The tree is sent as JSON text so the Qt-side adapter can convert it to
    // the existing DBusMenuNode without reproducing DBus wire parsing.
    QVariant::from(&QString::from(node_to_json(node)))
}

fn node_to_json(node: &MenuNode) -> String {
    let children = node
        .children
        .iter()
        .map(node_to_json)
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"id\":{},\"label\":\"{}\",\"iconName\":\"{}\",\"iconData\":\"{}\",\"type\":\"{}\",\"toggleType\":\"{}\",\"state\":{},\"childrenDisplay\":\"{}\",\"enabled\":{},\"visible\":{},\"children\":[{}]}}",
        node.id,
        json_escape(&node.label),
        json_escape(&node.icon_name),
        hex(&node.icon_data),
        json_escape(&node.item_type),
        json_escape(&node.toggle_type),
        node.toggle_state,
        json_escape(&node.children_display),
        node.enabled,
        node.visible,
        children,
    )
}

fn hex(bytes: &[u8]) -> String {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    let mut out = String::with_capacity(bytes.len() * 2);
    for &byte in bytes {
        out.push(DIGITS[(byte >> 4) as usize] as char);
        out.push(DIGITS[(byte & 0x0f) as usize] as char);
    }
    out
}
