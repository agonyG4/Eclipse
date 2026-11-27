//! Optimistic version-checked NetworkManager profile reads.
use super::{Connection, PROFILE, Reply, Settings, VERSION_CONFLICT, get_properties};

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

pub(super) async fn coherent_profile(
    conn: &Connection,
    owner: &str,
    path: &str,
) -> zbus::Result<Reply> {
    for _ in 0..3 {
        let first = profile_version(conn, owner, path).await?;
        let reply = conn
            .call_method(Some(owner), path, Some(PROFILE), "GetSettings", &())
            .await?;
        let settings: Settings = reply.body().deserialize()?;
        let second = profile_version(conn, owner, path).await?;
        if first == second {
            return Ok(Reply::Coherent(settings, second));
        }
    }
    Err(zbus::Error::Failure(VERSION_CONFLICT.into()))
}
