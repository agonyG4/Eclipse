//! Client of the Waywallen daemon's local control WebSocket (the protocol
//! its own UI uses), for changing settings live without a restart.
//!
//! The daemon publishes its loopback port as the `WsPort` D-Bus property.
//! Each binary message is a `Request`; the server answers with
//! `ServerFrame`s, interleaving events that are skipped here.

#![allow(clippy::all, dead_code)]

pub mod pb {
    include!(concat!(env!("OUT_DIR"), "/waywallen.control.v1.rs"));
}

use prost::Message;
use std::net::{Ipv4Addr, SocketAddr, TcpStream};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};
use tungstenite::{Message as Frame, WebSocket};

const DEADLINE: Duration = Duration::from_secs(5);

/// The daemon's control port, from its D-Bus property.
fn port() -> Result<u16, String> {
    let output = Command::new("busctl")
        .args([
            "--user",
            "get-property",
            "org.waywallen.waywallen.Daemon",
            "/org/waywallen/waywallen/Daemon",
            "org.waywallen.waywallen.Daemon1",
            "WsPort",
        ])
        .stdin(Stdio::null())
        .stderr(Stdio::null())
        .output()
        .map_err(|_| String::from("Could not reach the wallpaper engine."))?;
    // Output: "q 35421"
    String::from_utf8_lossy(&output.stdout)
        .split_whitespace()
        .nth(1)
        .and_then(|port| port.parse().ok())
        .filter(|port| *port != 0)
        .ok_or_else(|| String::from("The wallpaper engine is not running."))
}

pub struct Connection {
    socket: WebSocket<TcpStream>,
    next_id: u64,
}

impl Connection {
    pub fn open() -> Result<Self, String> {
        let failure = || String::from("Could not connect to the wallpaper engine.");
        let address = SocketAddr::from((Ipv4Addr::LOCALHOST, port()?));
        let stream = TcpStream::connect_timeout(&address, DEADLINE).map_err(|_| failure())?;
        stream.set_read_timeout(Some(DEADLINE)).ok();
        stream.set_write_timeout(Some(DEADLINE)).ok();
        let url = format!("ws://127.0.0.1:{}/", address.port());
        let (socket, _) = tungstenite::client::client(url, stream).map_err(|_| failure())?;
        Ok(Self { socket, next_id: 1 })
    }

    fn call(&mut self, payload: pb::request::Payload) -> Result<pb::response::Payload, String> {
        let failure = || String::from("The wallpaper engine did not answer.");
        let request_id = self.next_id;
        self.next_id += 1;
        let request = pb::Request { request_id, payload: Some(payload) };
        self.socket.send(Frame::binary(request.encode_to_vec())).map_err(|_| failure())?;
        let started = Instant::now();
        while started.elapsed() < DEADLINE {
            let bytes = match self.socket.read().map_err(|_| failure())? {
                Frame::Binary(bytes) => bytes,
                Frame::Close(_) => return Err(failure()),
                _ => continue,
            };
            let Ok(frame) = pb::ServerFrame::decode(&bytes[..]) else { continue };
            let Some(pb::server_frame::Kind::Response(response)) = frame.kind else { continue };
            if response.request_id != request_id {
                continue;
            }
            if response.status != pb::Status::Ok as i32 {
                return Err(if response.message.is_empty() {
                    String::from("The wallpaper engine rejected the settings.")
                } else {
                    response.message
                });
            }
            return response.payload.ok_or_else(failure);
        }
        Err(failure())
    }

    pub fn reset_wallpaper_property(&mut self, id: &str, key: &str) -> Result<(), String> {
        let request = pb::WallpaperPropertySetRequest {
            wallpaper_id: id.to_owned(),
            key: key.to_owned(),
            operation: Some(pb::wallpaper_property_set_request::Operation::Reset(true)),
        };
        match self.call(pb::request::Payload::WallpaperPropertySet(request))? {
            pb::response::Payload::WallpaperPropertySet(_) => Ok(()),
            _ => Err("The wallpaper engine returned unexpected data.".into()),
        }
    }

    pub fn settings(&mut self) -> Result<pb::SettingsGetResponse, String> {
        match self.call(pb::request::Payload::SettingsGet(pb::SettingsGetRequest {}))? {
            pb::response::Payload::SettingsGet(settings) => Ok(settings),
            _ => Err(String::from("The wallpaper engine returned unexpected data.")),
        }
    }

    /// Replaces the daemon's settings (the request is a full replace).
    pub fn set_settings(&mut self, settings: pb::SettingsGetResponse) -> Result<(), String> {
        let request = pb::SettingsSetRequest { global: settings.global, plugins: settings.plugins };
        self.call(pb::request::Payload::SettingsSet(request)).map(|_| ())
    }
}

impl Drop for Connection {
    fn drop(&mut self) {
        let _ = self.socket.close(None);
        let _ = self.socket.flush();
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Against the user's running daemon: an unchanged round trip.
    #[test]
    #[ignore]
    fn live_settings_round_trip() {
        let started = Instant::now();
        let mut connection = Connection::open().unwrap();
        let settings = connection.settings().unwrap();
        let global = settings.global.clone().unwrap();
        eprintln!(
            "plugins={:?} maximized={} fps={:?}",
            settings.plugins.keys().collect::<Vec<_>>(),
            global.auto_replay.as_ref().unwrap().maximized,
            settings.plugins.get("wescene-renderer").and_then(|p| p.values.get("fps"))
        );
        connection.set_settings(settings).unwrap();
        eprintln!("round trip {:?}", started.elapsed());
    }
}
