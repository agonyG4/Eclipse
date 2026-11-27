//! Shared system-bus connection and asynchronous method dispatch.
use super::{Connection, PROPERTIES, Properties, Reply};
use super::{coherent_profile, inventory};
use zbus::zvariant::Value;

pub(super) async fn connection(
    slot: &smol::lock::Mutex<Option<Connection>>,
) -> zbus::Result<Connection> {
    let mut guard = slot.lock().await;
    if let Some(conn) = guard.as_ref() {
        return Ok(conn.clone());
    }
    let conn = zbus::connection::Builder::system()?.build().await?;
    *guard = Some(conn.clone());
    Ok(conn)
}

pub(super) async fn get_properties(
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

pub(super) async fn execute(
    slot: &smol::lock::Mutex<Option<Connection>>,
    destination: &str,
    path: &str,
    interface: &str,
    member: &str,
    argument: &str,
    enabled: bool,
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
        _ => Err(zbus::Error::Unsupported),
    }
}
