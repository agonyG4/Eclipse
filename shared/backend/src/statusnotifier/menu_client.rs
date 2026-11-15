//! Async D-Bus client for the canonical DBusMenu protocol.
//!
//! The client deliberately does not own a background task. The caller drives the
//! returned signal stream and awaits operations, which makes shutdown and item
//! generation changes explicit at the integration boundary.

use std::{
    future::Future,
    sync::{
        Arc,
        atomic::{AtomicBool, AtomicU64, Ordering},
    },
};

use zbus::zvariant::{OwnedValue, Str, StructureBuilder};
use zbus::{Connection, MatchRule, Message, MessageStream, Proxy, message::Type};

use super::menu::{LayoutReply, MenuError, MenuLimits, MenuValue, parse_layout_reply};

const MENU_INTERFACE: &str = "com.canonical.dbusmenu";
const SIGNAL_QUEUE_CAPACITY: usize = 64;

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct MenuClientIdentity {
    pub destination: String,
    pub object_path: String,
    pub item_generation: u64,
}

#[derive(Clone, Debug)]
pub enum MenuClientEvent {
    Layout(LayoutReply),
    LayoutUpdated {
        revision: u32,
        parent_id: i32,
    },
    PropertiesUpdated {
        updated: Vec<(i32, Vec<(String, MenuValue)>)>,
        removed: Vec<(i32, Vec<String>)>,
    },
    Idle,
    ActionRequested {
        node_id: i32,
        event_name: &'static str,
    },
}

#[derive(Debug)]
pub enum MenuClientError {
    Dbus(zbus::Error),
    MalformedReply,
    InvalidLayout(MenuError),
    Stopped,
}

impl std::fmt::Display for MenuClientError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Dbus(error) => write!(f, "DBusMenu D-Bus error: {error}"),
            Self::MalformedReply => f.write_str("DBusMenu returned a malformed reply"),
            Self::InvalidLayout(error) => {
                write!(f, "DBusMenu returned an invalid layout: {error:?}")
            }
            Self::Stopped => f.write_str("DBusMenu client is stopped"),
        }
    }
}

impl std::error::Error for MenuClientError {}

impl From<zbus::Error> for MenuClientError {
    fn from(value: zbus::Error) -> Self {
        Self::Dbus(value)
    }
}

pub type MenuSignalStream = MessageStream;

/// A generation-aware DBusMenu client. `stop` invalidates any outstanding
/// request; its eventual reply is ignored by that request's generation check.
pub struct DBusMenuClient {
    connection: Connection,
    identity: MenuClientIdentity,
    limits: MenuLimits,
    revision: u32,
    generation: Arc<AtomicU64>,
    stopped: Arc<AtomicBool>,
    cancel_sender: async_channel::Sender<()>,
    cancel_receiver: async_channel::Receiver<()>,
}

impl DBusMenuClient {
    pub fn new(connection: Connection, identity: MenuClientIdentity, limits: MenuLimits) -> Self {
        let (cancel_sender, cancel_receiver) = async_channel::bounded(1);
        Self {
            connection,
            identity,
            limits,
            revision: 0,
            generation: Arc::new(AtomicU64::new(0)),
            stopped: Arc::new(AtomicBool::new(false)),
            cancel_sender,
            cancel_receiver,
        }
    }

    pub fn identity(&self) -> &MenuClientIdentity {
        &self.identity
    }
    pub fn revision(&self) -> u32 {
        self.revision
    }
    pub fn is_stopped(&self) -> bool {
        self.stopped.load(Ordering::Acquire)
    }

    /// Subscribe to protocol signals. The caller owns and drops this stream;
    /// dropping it removes the D-Bus match and cancels signal delivery.
    pub async fn subscribe(&self) -> Result<MenuSignalStream, MenuClientError> {
        self.ensure_running()?;
        let rule = MatchRule::builder()
            .msg_type(Type::Signal)
            .sender(self.identity.destination.as_str())?
            .interface(MENU_INTERFACE)?
            .path(self.identity.object_path.as_str())?
            .build();
        Ok(
            MessageStream::for_match_rule(rule, &self.connection, Some(SIGNAL_QUEUE_CAPACITY))
                .await?,
        )
    }

    /// Load a subtree using the protocol's AboutToShow/GetLayout sequence.
    /// The root is always fetched on an initial presentation, matching the
    /// existing Qt client; submenu layouts are fetched only when requested.
    pub async fn prepare_for_presentation(
        &mut self,
        node_id: i32,
        initial_root: bool,
    ) -> Result<MenuClientEvent, MenuClientError> {
        self.ensure_running()?;
        let generation = self.generation.load(Ordering::Acquire);
        let connection = self.connection.clone();
        let identity = self.identity.clone();
        let proxy = Self::proxy(&connection, &identity).await?;
        let about_to_show = self
            .await_or_stopped(proxy.call("AboutToShow", &(node_id,)))
            .await;
        self.ensure_generation(generation)?;
        // The legacy client still loads the initial root when AboutToShow is
        // unsupported or fails. For an already loaded submenu, keep the
        // cached rows and treat an AboutToShow failure as no update.
        let needs_update = match about_to_show {
            Ok(needs_update) => needs_update,
            Err(_) if initial_root => true,
            Err(_) => false,
        };
        if initial_root || needs_update {
            self.get_layout_with_proxy(&proxy, node_id, generation)
                .await
        } else {
            Ok(MenuClientEvent::Idle)
        }
    }

    pub async fn get_layout(&mut self, parent_id: i32) -> Result<MenuClientEvent, MenuClientError> {
        self.ensure_running()?;
        let generation = self.generation.load(Ordering::Acquire);
        let connection = self.connection.clone();
        let identity = self.identity.clone();
        let proxy = Self::proxy(&connection, &identity).await?;
        self.get_layout_with_proxy(&proxy, parent_id, generation)
            .await
    }

    pub async fn activate(&self, node_id: i32) -> Result<MenuClientEvent, MenuClientError> {
        self.ensure_running()?;
        let generation = self.generation.load(Ordering::Acquire);
        let connection = self.connection.clone();
        let identity = self.identity.clone();
        let proxy = Self::proxy(&connection, &identity).await?;
        let data = OwnedValue::from(Str::from(""));
        let timestamp = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .unwrap_or_default()
            .as_secs() as u32;
        self.await_or_stopped(
            proxy.call::<_, _, ()>("Event", &(node_id, "clicked", data, timestamp)),
        )
        .await?;
        self.ensure_generation(generation)?;
        Ok(MenuClientEvent::ActionRequested {
            node_id,
            event_name: "clicked",
        })
    }

    /// Convert one signal message into an integration event. Unknown or
    /// malformed messages are rejected so the owner can log/drop them safely.
    pub fn decode_signal(
        &self,
        message: &Message,
    ) -> Result<Option<MenuClientEvent>, MenuClientError> {
        self.ensure_running()?;
        let header = message.header();
        if header.interface().map(|interface| interface.as_str()) != Some(MENU_INTERFACE) {
            return Ok(None);
        }
        match header.member().map(|member| member.as_str()) {
            Some("LayoutUpdated") => {
                let (revision, parent_id) = message
                    .body()
                    .deserialize::<(u32, i32)>()
                    .map_err(|_| MenuClientError::MalformedReply)?;
                if revision < self.revision {
                    return Ok(None);
                }
                Ok(Some(MenuClientEvent::LayoutUpdated {
                    revision,
                    parent_id,
                }))
            }
            Some("ItemsPropertiesUpdated") => {
                let (updated, removed) = message
                    .body()
                    .deserialize::<(
                        Vec<(i32, std::collections::HashMap<String, OwnedValue>)>,
                        Vec<(i32, Vec<String>)>,
                    )>()
                    .map_err(|_| MenuClientError::MalformedReply)?;
                let updated = updated
                    .into_iter()
                    .map(|(id, properties)| {
                        let properties = properties
                            .into_iter()
                            .filter_map(|(name, value)| {
                                decode_property(&value).map(|value| (name, value))
                            })
                            .collect();
                        (id, properties)
                    })
                    .collect();
                Ok(Some(MenuClientEvent::PropertiesUpdated {
                    updated,
                    removed,
                }))
            }
            _ => Ok(None),
        }
    }

    /// Called by the owner after applying a valid layout; older revisions are
    /// ignored, preserving the DBusMenu revision monotonicity contract.
    pub fn accept_layout_revision(&mut self, revision: u32) -> bool {
        if revision < self.revision {
            return false;
        }
        self.revision = revision;
        true
    }

    pub fn stop(&self) {
        if !self.stopped.swap(true, Ordering::AcqRel) {
            self.generation.fetch_add(1, Ordering::AcqRel);
            // Closing the channel broadcasts cancellation to every pending
            // recv future. Sending one token wakes only one concurrent call.
            self.cancel_sender.close();
        }
    }

    async fn proxy<'a>(
        connection: &'a Connection,
        identity: &'a MenuClientIdentity,
    ) -> Result<Proxy<'a>, MenuClientError> {
        Ok(Proxy::new(
            connection,
            identity.destination.as_str(),
            identity.object_path.as_str(),
            MENU_INTERFACE,
        )
        .await?)
    }

    async fn get_layout_with_proxy(
        &mut self,
        proxy: &Proxy<'_>,
        parent_id: i32,
        generation: u64,
    ) -> Result<MenuClientEvent, MenuClientError> {
        let reply = self
            .await_or_stopped(
                proxy.call_method("GetLayout", &(parent_id, -1i32, Vec::<String>::new())),
            )
            .await?;
        let (revision, wire_root): (
            u32,
            (
                i32,
                std::collections::HashMap<String, OwnedValue>,
                Vec<OwnedValue>,
            ),
        ) = reply
            .body()
            .deserialize_unchecked()
            .map_err(MenuClientError::Dbus)?;
        self.ensure_generation(generation)?;
        if revision < self.revision {
            return Ok(MenuClientEvent::Idle);
        }
        let outer = StructureBuilder::new()
            .add_field(revision)
            .add_field(wire_root)
            .build()
            .map_err(|_| MenuClientError::MalformedReply)?;
        let value = OwnedValue::try_from(outer).map_err(|_| MenuClientError::MalformedReply)?;
        let layout =
            parse_layout_reply(value, &self.limits).map_err(MenuClientError::InvalidLayout)?;
        self.accept_layout_revision(layout.revision);
        Ok(MenuClientEvent::Layout(layout))
    }

    fn ensure_running(&self) -> Result<(), MenuClientError> {
        if self.is_stopped() {
            Err(MenuClientError::Stopped)
        } else {
            Ok(())
        }
    }

    fn ensure_generation(&self, generation: u64) -> Result<(), MenuClientError> {
        self.ensure_running()?;
        if self.generation.load(Ordering::Acquire) != generation {
            Err(MenuClientError::Stopped)
        } else {
            Ok(())
        }
    }

    async fn await_or_stopped<T>(
        &self,
        operation: impl Future<Output = Result<T, zbus::Error>>,
    ) -> Result<T, MenuClientError> {
        use futures::FutureExt;
        let operation = operation.fuse();
        let cancelled = self.cancel_receiver.recv().fuse();
        futures::pin_mut!(operation, cancelled);
        match futures::future::select(operation, cancelled).await {
            futures::future::Either::Left((result, _)) => result.map_err(MenuClientError::Dbus),
            futures::future::Either::Right(_) => Err(MenuClientError::Stopped),
        }
    }
}

#[cfg(test)]
mod cancellation_tests {
    #[test]
    fn closing_cancellation_channel_wakes_all_concurrent_requests() {
        smol::block_on(async {
            let (sender, receiver) = async_channel::bounded::<()>(1);
            let (ready_sender, ready_receiver) = async_channel::bounded::<()>(2);
            let first_receiver = receiver.clone();
            let second_receiver = receiver;
            let first_ready = ready_sender.clone();
            let one = {
                smol::spawn(async move {
                    first_ready.send(()).await.expect("test receiver is alive");
                    first_receiver.recv().await
                })
            };
            let two = {
                smol::spawn(async move {
                    ready_sender.send(()).await.expect("test receiver is alive");
                    second_receiver.recv().await
                })
            };
            ready_receiver.recv().await.expect("first request started");
            ready_receiver.recv().await.expect("second request started");
            sender.close();
            assert_eq!(one.await, Err(async_channel::RecvError));
            assert_eq!(two.await, Err(async_channel::RecvError));
        });
    }
}

fn decode_property(value: &OwnedValue) -> Option<MenuValue> {
    if let Ok(value) = String::try_from(value.try_clone().ok()?) {
        return Some(MenuValue::Text(value));
    }
    if let Ok(value) = bool::try_from(value.try_clone().ok()?) {
        return Some(MenuValue::Boolean(value));
    }
    if let Ok(value) = i32::try_from(value.try_clone().ok()?) {
        return Some(MenuValue::Integer(value));
    }
    Vec::<u8>::try_from(value.try_clone().ok()?)
        .ok()
        .map(MenuValue::Bytes)
}
