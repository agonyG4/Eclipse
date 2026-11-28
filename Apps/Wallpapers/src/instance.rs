//! Single instance: the first launch listens on a per-user socket; a later
//! launch asks it to show its window and exits. This also lets a closed
//! window keep a group rotating in the background.

use crate::worker::Command;
use std::io::{Read, Write};
use std::os::unix::net::{UnixListener, UnixStream};
use std::path::PathBuf;
use std::sync::Mutex;
use std::sync::mpsc::Sender;
use std::time::Duration;

static LISTENER: Mutex<Option<UnixListener>> = Mutex::new(None);

fn socket_path() -> Option<PathBuf> {
    crate::paper::runtime_dir()
        .map(|dir| dir.join(format!("{}.sock", crate::paper::session_scoped("astrea-wallpapers"))))
}

/// Ok(true): this process is the instance. Ok(false): another instance was
/// told to show itself.
pub fn claim() -> std::io::Result<bool> {
    let Some(path) = socket_path() else { return Ok(true) };
    if let Ok(mut stream) = UnixStream::connect(&path) {
        stream.set_write_timeout(Some(Duration::from_secs(1))).ok();
        if stream.write_all(b"show\n").is_ok() {
            return Ok(false);
        }
    }
    // Nobody answered: the socket, if any, is stale.
    let _ = std::fs::remove_file(&path);
    let listener = UnixListener::bind(&path)?;
    *LISTENER.lock().unwrap_or_else(|e| e.into_inner()) = Some(listener);
    Ok(true)
}

/// Forwards show requests to the worker, which relays them to QML.
pub fn serve(sender: Sender<Command>) {
    let Some(listener) = LISTENER.lock().unwrap_or_else(|e| e.into_inner()).take() else { return };
    let _ = std::thread::Builder::new().name(String::from("wallpapers-instance")).spawn(move || {
        for stream in listener.incoming().flatten() {
            let mut buffer = [0u8; 16];
            let mut stream = stream;
            stream.set_read_timeout(Some(Duration::from_secs(1))).ok();
            let read = stream.read(&mut buffer).unwrap_or(0);
            if buffer[..read].starts_with(b"show") && sender.send(Command::Show).is_err() {
                break;
            }
        }
    });
}

pub fn release() {
    if let Some(path) = socket_path() {
        let _ = std::fs::remove_file(path);
    }
}
