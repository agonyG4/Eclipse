use cxx_qt_build::{CxxQtBuilder, QmlModule};
use std::path::PathBuf;

const QML_FILES: &[&str] = &[
    "qml/Main.qml",
    "qml/Sidebar.qml",
    "qml/WallpaperGrid.qml",
    "qml/StableModel.qml",
    "qml/ColorAdjustment.qml",
    "qml/WallpaperTile.qml",
    "qml/GroupHeader.qml",
    "qml/EngineBar.qml",
    "qml/PropertiesPanel.qml",
    "qml/NameDialog.qml",
    "qml/IconButton.qml",
    "qml/EngineSettingsPage.qml",
    "qml/SettingsSection.qml",
];

fn main() {
    // The app links the installed (or in-tree) AstreaSDK::Core shared
    // library for Astrea.Shared, icons and the live theme.
    let sdk_dir = std::env::var_os("ASTREA_SDK_LIB_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../build/release/SDK")
        });
    println!("cargo:rerun-if-env-changed=ASTREA_SDK_LIB_DIR");
    println!("cargo:rustc-link-search=native={}", sdk_dir.display());
    println!("cargo:rustc-link-lib=dylib=AstreaSDKCore");
    if std::env::var_os("ASTREA_SDK_NO_RPATH").is_none() {
        println!("cargo:rustc-link-arg-bins=-Wl,-rpath,{}", sdk_dir.display());
    }
    for file in QML_FILES {
        println!("cargo:rerun-if-changed={file}");
    }

    // Waywallen's control protocol, for live settings changes.
    prost_build::compile_protos(&["proto/waywallen/control.proto"], &["proto/waywallen"])
        .expect("compile the Waywallen control protocol (needs protoc)");

    CxxQtBuilder::new_qml_module(QmlModule::new("Astrea.Wallpapers").qml_files(QML_FILES))
        .qt_module("Quick")
        .files(["src/bridge.rs"])
        .build();
}
