//! astrea-indexd: keeps the file index and serves it on the session bus.
//!
//! Options: --config PATH, --database PATH, --root PATH (repeatable; replaces
//! the configured roots, for testing).
use std::os::fd::AsRawFd;
use std::path::PathBuf;
use std::process::ExitCode;

use astrea_index::config::{self, Config};
use astrea_index::{dbus, engine};
use zbus::fdo::{RequestNameFlags, RequestNameReply};

fn usage() -> ExitCode {
    eprintln!("usage: astrea-indexd [--config PATH] [--database PATH] [--root PATH]...");
    ExitCode::from(2)
}

/// Holds an exclusive lock next to the database for the process lifetime,
/// so two daemons never write one index.
fn lock(database: &std::path::Path) -> Option<std::fs::File> {
    let path = database.with_extension("lock");
    if let Some(parent) = path.parent() {
        let _ = std::fs::create_dir_all(parent);
    }
    let file = std::fs::OpenOptions::new()
        .create(true)
        .truncate(false)
        .write(true)
        .open(path)
        .ok()?;
    // SAFETY: flock on a descriptor we own.
    let locked = unsafe { libc::flock(file.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) } == 0;
    locked.then_some(file)
}

/// Blocks SIGTERM/SIGINT in every thread (spawned ones inherit the mask)
/// so the main thread can wait for them and shut down cleanly.
fn block_signals() -> libc::sigset_t {
    // SAFETY: plain signal-mask calls on a local set.
    unsafe {
        let mut set: libc::sigset_t = std::mem::zeroed();
        libc::sigemptyset(&mut set);
        libc::sigaddset(&mut set, libc::SIGTERM);
        libc::sigaddset(&mut set, libc::SIGINT);
        libc::pthread_sigmask(libc::SIG_BLOCK, &set, std::ptr::null_mut());
        set
    }
}

fn main() -> ExitCode {
    let mut config_path = config::default_config_path();
    let mut database = config::default_database_path();
    let mut roots = Vec::new();
    let mut arguments = std::env::args().skip(1);
    while let Some(argument) = arguments.next() {
        match (argument.as_str(), arguments.next()) {
            ("--config", Some(value)) => config_path = PathBuf::from(value),
            ("--database", Some(value)) => database = PathBuf::from(value),
            ("--root", Some(value)) => roots.push(PathBuf::from(value)),
            _ => return usage(),
        }
    }
    let mut config = match Config::load(&config_path) {
        Ok(config) => config,
        Err(error) => {
            eprintln!("astrea-indexd: {error}; using the defaults");
            Config::default()
        }
    };
    if !roots.is_empty() {
        config.roots = roots;
    }

    let Some(_lock) = lock(&database) else {
        eprintln!(
            "astrea-indexd: another instance owns {}",
            database.display()
        );
        return ExitCode::SUCCESS;
    };
    let signals = block_signals();

    let connection = match zbus::blocking::Connection::session() {
        Ok(connection) => connection,
        Err(error) => {
            eprintln!("astrea-indexd: session bus: {error}");
            return ExitCode::FAILURE;
        }
    };
    let emitter = connection.clone();
    let handle = match engine::start(engine::Options {
        config: config.clone(),
        config_path: Some(config_path),
        database: database.clone(),
        on_change: Box::new(move |revision| {
            let _ = emitter.emit_signal(
                None::<&str>,
                dbus::OBJECT_PATH,
                dbus::INTERFACE,
                "Changed",
                &(revision,),
            );
        }),
    }) {
        Ok(handle) => handle,
        Err(error) => {
            eprintln!("astrea-indexd: {}: {error}", database.display());
            return ExitCode::FAILURE;
        }
    };
    let roots = config
        .roots
        .iter()
        .map(|root| root.to_string_lossy().into_owned())
        .collect();
    let service = dbus::Service::new(database, handle.clone(), roots, config::home_dir());
    if let Err(error) = connection.object_server().at(dbus::OBJECT_PATH, service) {
        eprintln!("astrea-indexd: serving {}: {error}", dbus::OBJECT_PATH);
        return ExitCode::FAILURE;
    }
    match connection.request_name_with_flags(dbus::BUS_NAME, RequestNameFlags::DoNotQueue.into()) {
        Ok(RequestNameReply::PrimaryOwner | RequestNameReply::AlreadyOwner) => {}
        Ok(_) => {
            eprintln!(
                "astrea-indexd: {} is owned by another process",
                dbus::BUS_NAME
            );
            handle.shutdown();
            return ExitCode::SUCCESS;
        }
        Err(error) => {
            eprintln!("astrea-indexd: requesting {}: {error}", dbus::BUS_NAME);
            handle.shutdown();
            return ExitCode::FAILURE;
        }
    }

    let mut signal = 0;
    // SAFETY: waits on the set blocked above.
    unsafe { libc::sigwait(&signals, &mut signal) };
    handle.shutdown();
    ExitCode::SUCCESS
}
