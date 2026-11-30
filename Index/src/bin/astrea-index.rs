//! astrea-index: the file index from the command line (mdfind, mdls and
//! mdutil in one).
//!
//!   astrea-index find [-n N] [-l] QUERY...   search (see query syntax below)
//!   astrea-index info PATH                   every attribute of one item
//!   astrea-index status                      index state and counts
//!   astrea-index reindex [PATH]              re-read config and re-crawl
//!
//! find and info read the database directly with --database PATH instead of
//! asking the daemon.
use std::collections::BTreeMap;
use std::path::PathBuf;
use std::process::ExitCode;

use astrea_index::dbus::{self, Attributes};
use astrea_index::store::Store;
use astrea_index::{config, query};
use zbus::zvariant::{OwnedValue, Value};

const USAGE: &str = "usage:
  astrea-index find [-n N] [-l] [--database PATH] QUERY...
  astrea-index info [--database PATH] PATH
  astrea-index status
  astrea-index reindex [PATH]

query: words, \"phrases\", kind:pdf|image|document|folder|music|movie|code|...,
       ext:png, name:word, in:~/Folder, tag:red, date:today|yesterday|week|month|year,
       modified:>2026-01-01, created:<2025, size:>10mb (kinds and dates also in Portuguese)";

fn fail(message: impl std::fmt::Display) -> ExitCode {
    eprintln!("astrea-index: {message}");
    ExitCode::FAILURE
}

fn proxy() -> zbus::Result<zbus::blocking::Proxy<'static>> {
    let connection = zbus::blocking::Connection::session()?;
    zbus::blocking::Proxy::new_owned(
        connection,
        dbus::BUS_NAME,
        dbus::OBJECT_PATH,
        dbus::INTERFACE,
    )
}

fn show(value: &OwnedValue) -> String {
    match &**value {
        Value::Str(text) => text.to_string(),
        Value::I64(number) => number.to_string(),
        Value::U64(number) => number.to_string(),
        Value::F64(number) => format!("{number:.2}"),
        Value::Bool(flag) => flag.to_string(),
        other => other.to_string(),
    }
}

fn get<'a>(map: &'a Attributes, key: &str) -> Option<&'a OwnedValue> {
    map.get(key)
}

fn date(seconds: i64) -> String {
    let time = seconds as libc::time_t;
    let mut parts: libc::tm = unsafe { std::mem::zeroed() };
    // SAFETY: localtime_r only writes the tm we pass.
    unsafe { libc::localtime_r(&time, &mut parts) };
    format!(
        "{:04}-{:02}-{:02} {:02}:{:02}",
        parts.tm_year + 1900,
        parts.tm_mon + 1,
        parts.tm_mday,
        parts.tm_hour,
        parts.tm_min
    )
}

fn human_size(bytes: i64) -> String {
    let units = ["B", "K", "M", "G", "T"];
    let mut value = bytes as f64;
    let mut unit = 0;
    while value >= 1024.0 && unit + 1 < units.len() {
        value /= 1024.0;
        unit += 1;
    }
    if unit == 0 {
        format!("{bytes}B")
    } else {
        format!("{value:.1}{}", units[unit])
    }
}

fn print_hits(hits: &[Attributes], long: bool) {
    for hit in hits {
        let path = get(hit, "path").map(show).unwrap_or_default();
        if !long {
            println!("{path}");
            continue;
        }
        let number = |key: &str| {
            get(hit, key)
                .and_then(|value| i64::try_from(&**value).ok())
                .unwrap_or(0)
        };
        println!(
            "{:<12} {:>7} {} {:<7} {path}",
            get(hit, "kind").map(show).unwrap_or_default(),
            human_size(number("size")),
            date(number("modified")),
            get(hit, "match").map(show).unwrap_or_default(),
        );
    }
}

fn main() -> ExitCode {
    let arguments: Vec<String> = std::env::args().skip(1).collect();
    let Some(command) = arguments.first() else {
        eprintln!("{USAGE}");
        return ExitCode::from(2);
    };
    let mut limit = 50u32;
    let mut long = false;
    let mut database: Option<PathBuf> = None;
    let mut rest = Vec::new();
    let mut iter = arguments[1..].iter();
    while let Some(argument) = iter.next() {
        match argument.as_str() {
            "-n" => match iter.next().and_then(|value| value.parse().ok()) {
                Some(value) => limit = value,
                None => return fail("-n needs a number"),
            },
            "-l" | "--long" => long = true,
            "--database" => match iter.next() {
                Some(value) => database = Some(PathBuf::from(value)),
                None => return fail("--database needs a path"),
            },
            "-h" | "--help" => {
                println!("{USAGE}");
                return ExitCode::SUCCESS;
            }
            _ => rest.push(argument.clone()),
        }
    }

    match command.as_str() {
        "find" => {
            let text = rest.join(" ");
            if text.trim().is_empty() {
                return fail("find needs a query");
            }
            let hits: Vec<Attributes> = match database {
                Some(database) => {
                    let store = match Store::open_reader(&database) {
                        Ok(store) => store,
                        Err(error) => return fail(error),
                    };
                    let now = astrea_index::now();
                    let home = config::home_dir();
                    match store.search(&query::parse(&text, now, &home), limit as usize, now) {
                        Ok(hits) => hits
                            .iter()
                            .map(|hit| dbus::hit_attributes(hit, &home.to_string_lossy()))
                            .collect(),
                        Err(error) => return fail(error),
                    }
                }
                None => {
                    match proxy().and_then(|proxy| proxy.call("Search", &(text.as_str(), limit))) {
                        Ok(hits) => hits,
                        Err(error) => return fail(error),
                    }
                }
            };
            print_hits(&hits, long);
            ExitCode::SUCCESS
        }
        "info" => {
            let Some(path) = rest.first() else {
                return fail("info needs a path");
            };
            let path = std::fs::canonicalize(path)
                .unwrap_or_else(|_| PathBuf::from(path))
                .to_string_lossy()
                .into_owned();
            let attributes: BTreeMap<String, String> = match database {
                Some(database) => {
                    match Store::open_reader(&database).and_then(|store| store.info(&path)) {
                        Ok(rows) => rows
                            .into_iter()
                            .map(|(name, value)| (name, format!("{value:?}")))
                            .collect(),
                        Err(error) => return fail(error),
                    }
                }
                None => match proxy()
                    .and_then(|proxy| proxy.call::<_, _, Attributes>("Info", &(path.as_str(),)))
                {
                    Ok(map) => map
                        .iter()
                        .map(|(name, value)| (name.clone(), show(value)))
                        .collect(),
                    Err(error) => return fail(error),
                },
            };
            if attributes.is_empty() {
                return fail(format!("{path} is not indexed"));
            }
            for (name, value) in attributes {
                println!("{name:<16} = {value}");
            }
            ExitCode::SUCCESS
        }
        "status" => match proxy().and_then(|proxy| proxy.call::<_, _, Attributes>("Status", &())) {
            Ok(map) => {
                let sorted: BTreeMap<_, _> = map.iter().collect();
                for (name, value) in sorted {
                    println!("{name:<15} {}", show(value));
                }
                ExitCode::SUCCESS
            }
            Err(error) => fail(error),
        },
        "reindex" => {
            let path = rest.first().map(|path| {
                std::fs::canonicalize(path)
                    .unwrap_or_else(|_| PathBuf::from(path))
                    .to_string_lossy()
                    .into_owned()
            });
            match proxy()
                .and_then(|proxy| proxy.call::<_, _, ()>("Reindex", &(path.unwrap_or_default(),)))
            {
                Ok(()) => ExitCode::SUCCESS,
                Err(error) => fail(error),
            }
        }
        _ => {
            eprintln!("{USAGE}");
            ExitCode::from(2)
        }
    }
}
