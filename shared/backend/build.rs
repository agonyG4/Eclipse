fn main() {
    cxx_qt_build::CxxQtBuilder::new()
        .qt_module("Core")
        .files([
            "src/bluetooth/bridge.rs",
            "src/statusnotifier.rs",
            "src/statusnotifier_item_proxy.rs",
            "src/statusnotifier_watcher.rs",
        ])
        .build()
        .export();
}
