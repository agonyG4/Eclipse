//! Bounded, deterministic device and access-point discovery.
use super::{
    AP, Connection, DEVICE, MAX_CONCURRENT_READS, Reply, SERVICE, WIRELESS, get_properties,
};
use futures::StreamExt;
use zbus::zvariant::OwnedObjectPath;

pub(super) async fn inventory(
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
