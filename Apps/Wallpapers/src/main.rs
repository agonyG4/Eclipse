//! Astrea Wallpapers: browse static and animated wallpapers, build groups
//! that rotate, and tune animated wallpaper properties. Rust owns the
//! application; QML is presentation; AstreaSDK::Core supplies Astrea.Shared,
//! icons and the live theme through its C ABI.

mod bridge;
mod control;
mod engine;
mod scene_metadata;
mod groups;
mod instance;
mod paper;
mod settings;
mod worker;

use cxx_qt_lib::{QGuiApplication, QQmlApplicationEngine, QString, QUrl};
use std::ffi::{CStr, c_char, c_int, c_uint, c_ulong, c_void};
use std::sync::OnceLock;

pub static START_HIDDEN: OnceLock<bool> = OnceLock::new();

const SDK_ICONS: c_uint = 1 << 0;
const SDK_THEME: c_uint = 1 << 1;

unsafe extern "C" {
    fn astrea_sdk_initialize_qml_engine(
        engine: *mut c_void,
        flags: c_uint,
        error: *mut c_char,
        error_size: c_ulong,
    ) -> c_int;
    fn astrea_sdk_set_keep_running_without_windows(keep_running: c_int);
}

fn main() {
    let background = std::env::args().skip(1).any(|arg| arg == "--background");
    if std::env::args().skip(1).any(|arg| arg == "--help" || arg == "-h") {
        println!("Usage: astrea-wallpapers [--background]\n\n  --background  start without a window (group rotation only)");
        return;
    }
    match instance::claim() {
        Ok(true) => {}
        Ok(false) => return,
        Err(error) => eprintln!("astrea-wallpapers: single-instance socket unavailable: {error}"),
    }
    let _ = START_HIDDEN.set(background);
    if std::env::var_os("QT_QUICK_CONTROLS_STYLE").is_none() {
        // Astrea draws its own controls on the Basic style, as Settings does.
        unsafe { std::env::set_var("QT_QUICK_CONTROLS_STYLE", "Basic") };
    }

    let mut app = QGuiApplication::new();
    if let Some(mut app) = app.as_mut() {
        app.as_mut().set_application_name(&QString::from("Astrea Wallpapers"));
        app.set_organization_name(&QString::from("Astrea"));
    }
    QGuiApplication::set_desktop_file_name(&QString::from("astrea-wallpapers"));
    // A closed window may keep a group rotating; QML quits explicitly.
    unsafe { astrea_sdk_set_keep_running_without_windows(1) };

    let mut engine = QQmlApplicationEngine::new();
    let Some(mut qml) = engine.as_mut() else {
        eprintln!("astrea-wallpapers: could not create the QML engine");
        std::process::exit(1);
    };
    let mut error = [0 as c_char; 512];
    let pointer = unsafe { qml.as_mut().get_unchecked_mut() } as *mut QQmlApplicationEngine;
    let initialized = unsafe {
        astrea_sdk_initialize_qml_engine(
            pointer.cast(),
            SDK_ICONS | SDK_THEME,
            error.as_mut_ptr(),
            error.len() as c_ulong,
        )
    };
    if initialized == 0 {
        let message = unsafe { CStr::from_ptr(error.as_ptr()) }.to_string_lossy();
        eprintln!("astrea-wallpapers: Astrea SDK initialization failed: {message}");
        std::process::exit(1);
    }
    qml.load(&QUrl::from("qrc:/qt/qml/Astrea/Wallpapers/qml/Main.qml"));

    let code = app.as_mut().map_or(1, |app| app.exec());
    instance::release();
    std::process::exit(code);
}
