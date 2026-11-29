use cxx_qt_build::{CxxQtBuilder, QmlModule};
use std::path::PathBuf;

const QML_FILES: &[&str] = &[
    "qml/Main.qml",
    "qml/WallpaperHome.qml",
    "qml/WallpaperCollections.qml",
    "qml/WallpaperGrid.qml",
    "qml/StableModel.qml",
    "qml/ColorAdjustment.qml",
    "qml/WallpaperTile.qml",
    "qml/WallpaperPreview.qml",
    "qml/GroupHeader.qml",
    "qml/EngineBar.qml",
    "qml/PropertiesPanel.qml",
    "qml/NameDialog.qml",
    "qml/IconButton.qml",
    "qml/EngineSettingsPage.qml",
    "qml/SettingsSection.qml",
];

fn preview_shader_resource() -> PathBuf {
    use std::process::Command;
    let source = "qml/shaders/rounded_preview.frag";
    println!("cargo:rerun-if-changed={source}");
    println!("cargo:rerun-if-env-changed=QSB");
    println!("cargo:rerun-if-env-changed=QMAKE");
    let qsb = std::env::var_os("QSB").map(PathBuf::from).unwrap_or_else(|| {
        let qmake = std::env::var_os("QMAKE").into_iter()
            .chain(["qmake6".into(), "qmake-qt6".into(), "qmake".into()]);
        for executable in qmake {
            let Ok(output) = Command::new(executable).args(["-query", "QT_HOST_BINS"]).output() else { continue };
            if output.status.success() {
                let path = PathBuf::from(String::from_utf8_lossy(&output.stdout).trim()).join("qsb");
                if path.is_file() { return path; }
            }
        }
        PathBuf::from("qsb")
    });
    let out = PathBuf::from(std::env::var_os("OUT_DIR").expect("Cargo OUT_DIR"));
    let baked = out.join("rounded_preview.frag.qsb");
    let status = Command::new(qsb).args(["--glsl", "100 es,120,150,300 es,330", "--hlsl", "50", "--msl", "12", "-o"])
        .arg(&baked).arg(source).status().expect("run Qt shader baker (qsb)");
    assert!(status.success(), "bake wallpaper preview shader");
    let qrc = out.join("wallpaper_preview.qrc");
    std::fs::write(&qrc, r#"<RCC><qresource prefix="/astrea/wallpapers"><file>rounded_preview.frag.qsb</file></qresource></RCC>"#).expect("write preview shader resources");
    qrc
}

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
        .qrc(preview_shader_resource())
        .qt_module("Quick")
        .files(["src/bridge.rs"])
        .build();
}
