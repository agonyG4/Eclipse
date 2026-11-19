qt_add_executable(astrea-settings
    main.cpp
    SettingsApplication.cpp
    SettingsApplication.hpp
    SettingsFontPolicy.hpp
)

target_include_directories(astrea-settings PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../shared"
)

target_link_libraries(astrea-settings PRIVATE
    astrea-settings-core
    astrea-settings-ui
    astrea-settings-uiplugin
    astrea-shared-core
    astrea-shared-coreplugin
    astrea-shared-app-tiles
    astrea-shared-wayland-effects
    astrea-shared-wayland-effectsplugin
    Qt6::Core
    Qt6::Core5Compat
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

qt_import_qml_plugins(astrea-settings)
add_dependencies(astrea-settings astrea-gaming astrea-settings-profile-helper)
# The static System QML plugin can introduce bridge references after the
# Settings core link interface. Rescan the existing Settings backend re-export
# with that bridge instead of linking a second Rust backend/runtime.
target_link_libraries(astrea-settings PRIVATE
    "$<LINK_GROUP:RESCAN,astrea-shared-system-qt,astrea-shared-statusnotifier,${CMAKE_BINARY_DIR}/Settings/libastrea_settings_backend.a>"
)

settings_enable_warnings(astrea-settings)
settings_enable_sanitizers(astrea-settings)

install(TARGETS astrea-settings RUNTIME DESTINATION bin)
install(FILES ../packaging/applications/astrea-settings.desktop
    DESTINATION share/applications)
