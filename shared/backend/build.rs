fn main() {
    cxx_qt_build::CxxQtBuilder::new()
        .qt_module("Core")
        .qt_module("Gui")
        .crate_include_root(Some("include".to_owned()))
        .files([
            "src/bluetooth/bridge.rs",
            "src/statusnotifier.rs",
            "src/statusnotifier/menu_model.rs",
            "src/statusnotifier/menu_controller.rs",
            "src/statusnotifier_icon_store.rs",
            "src/statusnotifier_item_proxy.rs",
            "src/statusnotifier_watcher.rs",
            "src/statusnotifier_types.rs",
        ])
        .build()
        .export();
}
