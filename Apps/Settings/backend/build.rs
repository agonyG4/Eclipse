fn main() {
    cxx_qt_build::CxxQtBuilder::new()
        .qt_module("Network")
        .files([
            "src/animation/qobject.rs",
            "src/appearance/qobject.rs",
            "src/display/qobject.rs",
            "src/icons/qobject.rs",
            "src/gaming/qobject.rs",
            "src/night_shift/qobject.rs",
            "src/performance/qobject.rs",
            "src/visual_effects/qobject.rs",
        ])
        .build()
        .reexport_dependency("astrea_system_backend")
        .export();
}
