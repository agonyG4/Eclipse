include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/AstreaCxxQtBackend.cmake")
astrea_add_cxx_qt_crate(
    NAME ASTREA_SYSTEM_BACKEND
    MANIFEST_PATH "${CMAKE_CURRENT_SOURCE_DIR}/backend/Cargo.toml"
    EXPORT_DIR "${CMAKE_CURRENT_BINARY_DIR}/cxxqt"
    CRATE_NAME astrea_system_backend
    QMAKE_VARIABLE ASTREA_SYSTEM_QMAKE
    QT_MODULES Qt6::Core Qt6::Gui
    CXXQT_HEADERS src/bluetooth/bridge.cxxqt.h src/statusnotifier.cxxqt.h src/statusnotifier_icon_store.cxxqt.h src/statusnotifier_watcher.cxxqt.h src/statusnotifier/menu_controller.cxxqt.h src/statusnotifier_types.cxx.h src/network_state.cxx.h src/network_dns.cxx.h src/network_bus.cxxqt.h src/network_projection.cxx.h src/file_index.cxx.h src/session_actions.cxx.h
)
