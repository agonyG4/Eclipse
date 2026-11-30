if(NOT DEFINED SETTINGS_SOURCE_DIR)
    message(FATAL_ERROR "SETTINGS_SOURCE_DIR is required")
endif()
if(NOT DEFINED SETTINGS_QML_FILES)
    message(FATAL_ERROR "SETTINGS_QML_FILES is required")
endif()
if(NOT DEFINED WAYLAND_EFFECTS_SOURCE_FILES)
    message(FATAL_ERROR "WAYLAND_EFFECTS_SOURCE_FILES is required")
endif()

string(REPLACE "|" ";" registered_qml_files "${SETTINGS_QML_FILES}")
# The module also registers JavaScript helpers (e.g. pages/system/DisplayLogic.js).
file(STRINGS "${SETTINGS_SOURCE_DIR}/qml/CMakeLists.txt" authoritative_qml_entries
    REGEX "^[ \t]+[^ \t()]+\\.(qml|js)[ \t]*$")
list(LENGTH registered_qml_files registered_qml_count)
list(LENGTH authoritative_qml_entries authoritative_qml_count)
if(NOT registered_qml_count EQUAL authoritative_qml_count)
    message(FATAL_ERROR
        "Registered QML count ${registered_qml_count} does not match authoritative list count ${authoritative_qml_count}")
endif()
list(FIND registered_qml_files "pages/appearance/Animations.qml" animations_qml_index)
if(animations_qml_index EQUAL -1)
    message(FATAL_ERROR "Animations.qml is not registered in the Settings QML module")
endif()
file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/Animations.qml" animations_page_source)
string(FIND "${animations_page_source}"
    "WINDOWS" animations_windows_section)
string(FIND "${animations_page_source}"
    "objectName: \"animateMaximizedWindowOpenToggle\"" maximized_open_toggle)
string(FIND "${animations_page_source}"
    "apps.settings.pages.animations.window_management" animations_window_management_section)
string(FIND "${animations_page_source}"
    "checked: root.controller.animateMaximizedWindowOpen" maximized_open_binding)
string(FIND "${animations_page_source}"
    "onToggled: targetChecked => root.controller.setAnimateMaximizedWindowOpen(targetChecked)"
    maximized_open_writer)
string(FIND "${animations_page_source}"
    "Animate maximized window opening" maximized_open_label)
string(FIND "${animations_page_source}"
    "When disabled, windows that open maximized appear immediately at their final size instead of playing the Window Open effect."
    maximized_open_description)
if(animations_windows_section LESS 0 OR maximized_open_toggle LESS animations_windows_section
   OR animations_window_management_section LESS maximized_open_toggle
   OR maximized_open_binding LESS 0 OR maximized_open_writer LESS 0
   OR maximized_open_label LESS 0 OR maximized_open_description LESS 0)
    message(FATAL_ERROR
        "The maximized Window Open policy must be snapshot-bound inside the Animations Windows section")
endif()
file(GLOB_RECURSE settings_qml_sources "${SETTINGS_SOURCE_DIR}/qml/*.qml")
set(maximized_open_toggle_count 0)
foreach(qml_source IN LISTS settings_qml_sources)
    file(READ "${qml_source}" qml_source_text)
    string(REGEX MATCHALL "objectName: \"animateMaximizedWindowOpenToggle\""
        page_policy_toggles "${qml_source_text}")
    list(LENGTH page_policy_toggles page_policy_toggle_count)
    math(EXPR maximized_open_toggle_count
        "${maximized_open_toggle_count} + ${page_policy_toggle_count}")
endforeach()
if(NOT maximized_open_toggle_count EQUAL 1)
    message(FATAL_ERROR "The maximized Window Open control must appear exactly once in QML")
endif()
foreach(new_appearance_page IN ITEMS
    "pages/appearance/VisualEffects.qml"
    "pages/appearance/MaterialProgramParameterEditor.qml"
    "pages/appearance/Icons.qml"
)
    list(FIND registered_qml_files "${new_appearance_page}" appearance_page_index)
    if(appearance_page_index EQUAL -1)
        message(FATAL_ERROR "${new_appearance_page} is not registered in the Settings QML module")
    endif()
endforeach()
list(FIND registered_qml_files "pages/system/Bluetooth.qml" bluetooth_qml_index)
if(bluetooth_qml_index EQUAL -1)
    message(FATAL_ERROR "Bluetooth.qml is not registered in the Settings QML module")
endif()
list(FIND registered_qml_files "pages/system/Audio.qml" audio_qml_index)
if(audio_qml_index EQUAL -1)
    message(FATAL_ERROR "Audio.qml is not registered in the Settings QML module")
endif()
list(FIND registered_qml_files "pages/appearance/Themes.qml" old_themes_qml_index)
if(NOT old_themes_qml_index EQUAL -1)
    message(FATAL_ERROR "The old Themes.qml route remains registered")
endif()

set(settings_desktop_file "${SETTINGS_SOURCE_DIR}/packaging/applications/astrea-settings.desktop")
if(NOT EXISTS "${settings_desktop_file}")
    message(FATAL_ERROR "Settings desktop entry is missing: ${settings_desktop_file}")
endif()
file(READ "${settings_desktop_file}" settings_desktop_source)
string(FIND "${settings_desktop_source}" "Exec=astrea-settings\n" settings_exec_position)
if(settings_exec_position EQUAL -1)
    message(FATAL_ERROR "Settings desktop entry must launch astrea-settings")
endif()

foreach(relative_path IN LISTS registered_qml_files)
    if(NOT EXISTS "${SETTINGS_SOURCE_DIR}/qml/${relative_path}")
        message(FATAL_ERROR "Registered QML file is missing: ${relative_path}")
    endif()
endforeach()

set(deleted_legacy_paths
    qml/components/AppShell.qml
    qml/components/EmptyContent.qml
    qml/components/ProfileAvatar.qml
    qml/components/ProfileHeader.qml
    qml/components/SettingsSidebar.qml
    qml/components/SidebarCollapseButton.qml
    qml/components/SidebarItem.qml
    qml/components/WindowTitleBar.qml
    qml/theme/Palette.qml
    qml/theme/Theme.qml
    qml/ui/DisplayLabel.qml
    qml/ui/Divider.qml
    qml/ui/FormCard.qml
    qml/ui/PrimaryButton.qml
    qml/ui/ScrollPage.qml
    qml/ui/SearchField.qml
    qml/ui/SectionHeader.qml
    qml/ui/SettingRow.qml
    qml/ui/TextLabel.qml
    qml/ui/ToggleSwitch.qml
)
foreach(relative_path IN LISTS deleted_legacy_paths)
    list(FIND registered_qml_files "${relative_path}" registered_index)
    if(NOT registered_index EQUAL -1)
        message(FATAL_ERROR "Deleted legacy-redesign QML file is registered: ${relative_path}")
    endif()
endforeach()

set(deleted_migration_paths
    core/SettingsNavigationModel.cpp
    core/SettingsNavigationModel.hpp
    core/SettingsTranslationController.cpp
    core/SettingsTranslationController.hpp
    core/ThemeController.cpp
    core/ThemeController.hpp
    core/SettingsGroupMembership.cpp
    core/SettingsGroupMembership.hpp
    tests/SettingsControllerTest.cpp
    tests/SettingsGroupMembershipTest.cpp
    tests/SettingsQmlSmokeTest.cpp
    tests/ThemeControllerTest.cpp
    tests/CompositorPageSourceTest.cmake
)
foreach(relative_path IN LISTS deleted_migration_paths)
    if(EXISTS "${SETTINGS_SOURCE_DIR}/${relative_path}")
        message(FATAL_ERROR "Deleted migration-era path has reappeared: ${relative_path}")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/core/CMakeLists.txt" settings_core_cmake)
file(READ "${SETTINGS_SOURCE_DIR}/CMakeLists.txt" settings_root_cmake)
file(READ "${SETTINGS_SOURCE_DIR}/app/CMakeLists.txt" settings_app_cmake)
file(READ "${SETTINGS_SOURCE_DIR}/qml/CMakeLists.txt" settings_qml_cmake)
file(READ "${SETTINGS_SOURCE_DIR}/cmake/RustBackend.cmake" settings_rust_backend_cmake)
set(shared_cxxqt_backend_cmake "")
if(EXISTS "${SETTINGS_SOURCE_DIR}/../../cmake/AstreaCxxQtBackend.cmake")
    file(READ "${SETTINGS_SOURCE_DIR}/../../cmake/AstreaCxxQtBackend.cmake" shared_cxxqt_backend_cmake)
endif()
file(READ "${SETTINGS_SOURCE_DIR}/tests/CMakeLists.txt" settings_tests_cmake)
file(READ "${SETTINGS_SOURCE_DIR}/app/SettingsApplication.cpp" settings_application_source)
file(READ "${SETTINGS_SOURCE_DIR}/app/SettingsApplication.hpp" settings_application_header)
file(READ "${SETTINGS_SOURCE_DIR}/core/navigation/SettingsNavigationCatalog.cpp"
    settings_navigation_catalog_source)
file(READ "${SETTINGS_SOURCE_DIR}/tests/integration/SettingsBluetoothQmlTest.cpp"
    settings_bluetooth_qml_test_source)
file(READ "${SETTINGS_SOURCE_DIR}/tests/integration/SettingsAudioQmlTest.cpp"
    settings_audio_qml_test_source)
file(READ "${SETTINGS_SOURCE_DIR}/../../shared/system/Targets.cmake" shared_system_cmake)
string(REGEX REPLACE "[ \t\r\n]+" " " shared_system_cmake "${shared_system_cmake}")
file(READ "${SETTINGS_SOURCE_DIR}/../../shared/system/SystemServiceState.hpp"
    shared_system_service_state_header)
file(READ "${SETTINGS_SOURCE_DIR}/backend/Cargo.toml" settings_backend_manifest)
file(READ "${SETTINGS_SOURCE_DIR}/backend/build.rs" settings_backend_build_source)
file(READ "${SETTINGS_SOURCE_DIR}/../../shared/backend/build.rs" shared_backend_build_source)

set(settings_production_link_configuration
    "${settings_root_cmake}\n${settings_core_cmake}\n${settings_app_cmake}\n${settings_qml_cmake}")
if(settings_production_link_configuration MATCHES "--allow-multiple-definition|(^|[ \t])-z[ \t]+muldefs")
    message(FATAL_ERROR
        "Settings production link configuration must not suppress duplicate-symbol diagnostics")
endif()

file(READ "${SETTINGS_SOURCE_DIR}/../../shared/theme/ThemeController.hpp" theme_controller_header)
string(REGEX REPLACE "[ \t\r\n]+" " " normalized_theme_controller_header "${theme_controller_header}")
if(normalized_theme_controller_header MATCHES "Q_INVOKABLE void applyConfig\\(")
    message(FATAL_ERROR "ThemeController::applyConfig must remain a C++-only method")
endif()
if(settings_tests_cmake MATCHES "qt_add_qml_module")
    message(FATAL_ERROR "Settings tests must consume astrea-settings-ui, not declare a QML module")
endif()
foreach(core_boundary_token IN ITEMS
    "target_link_libraries(astrea-settings-core PUBLIC"
    "Qt6::Core"
    "astrea-shared-core"
    "astrea-shared-dock"
    "astrea-shared-system-qt"
    "target_link_libraries(astrea-settings-core PRIVATE"
    "Qt6::Network"
    "../../../shared"
)
    string(FIND "${settings_core_cmake}" "${core_boundary_token}" core_boundary_position)
    if(core_boundary_position EQUAL -1)
        message(FATAL_ERROR "Settings core dependency boundary is missing '${core_boundary_token}'")
    endif()
endforeach()
if(settings_core_cmake MATCHES "system/bluetooth/[^ \t\r\n]*\\.cpp")
    message(FATAL_ERROR "Settings must consume Bluetooth production sources through astrea-shared-system")
endif()
if(settings_production_link_configuration MATCHES "system/audio/PipeWireAudio(Backend|State)\\.cpp")
    message(FATAL_ERROR "Settings must consume shared audio production sources through astrea-shared-system")
endif()
foreach(rust_boundary_token IN ITEMS
    "find_package(CxxQt QUIET)"
    "cxx_qt_import_crate"
    "backend/Cargo.toml"
    "astrea_settings_backend"
    "LOCKED"
    "QMAKE"
    "Qt6Core_DIR"
    "QT_INSTALL_PREFIX"
)
    string(FIND "${settings_root_cmake}${settings_core_cmake}${settings_rust_backend_cmake}${shared_cxxqt_backend_cmake}" "${rust_boundary_token}" rust_boundary_position)
    if(rust_boundary_position EQUAL -1)
        message(FATAL_ERROR "Settings Rust/CXX-Qt boundary is missing '${rust_boundary_token}'")
    endif()
endforeach()
foreach(cxxqt_dependency_token IN ITEMS
    "astrea_system_backend = { path = \"../../../shared/backend\" }"
    ".reexport_dependency(\"astrea_system_backend\")"
    ".export()"
    "astrea-shared-system-qt"
)
    string(FIND "${settings_backend_manifest}${settings_backend_build_source}${shared_backend_build_source}${settings_core_cmake}"
        "${cxxqt_dependency_token}" cxxqt_dependency_position)
    if(cxxqt_dependency_position EQUAL -1)
        message(FATAL_ERROR "Settings CXX-Qt aggregate is missing '${cxxqt_dependency_token}'")
    endif()
endforeach()
string(FIND "${settings_rust_backend_cmake}" "CRATES astrea_settings_backend" direct_settings_crate_position)
if(direct_settings_crate_position EQUAL -1)
    foreach(settings_crate_token IN ITEMS
        "astrea_add_cxx_qt_crate("
        "CRATE_NAME astrea_settings_backend"
    )
        string(FIND "${settings_rust_backend_cmake}" "${settings_crate_token}" settings_crate_position)
        if(settings_crate_position EQUAL -1)
            message(FATAL_ERROR "Settings CXX-Qt crate registration is missing '${settings_crate_token}'")
        endif()
    endforeach()
    foreach(shared_crate_token IN ITEMS
        "cxx_qt_import_crate("
        "CRATES"
        "args_CRATE_NAME"
    )
        string(FIND "${shared_cxxqt_backend_cmake}" "${shared_crate_token}" shared_crate_position)
        if(shared_crate_position EQUAL -1)
            message(FATAL_ERROR "Shared CXX-Qt crate helper is missing '${shared_crate_token}'")
        endif()
    endforeach()
endif()
foreach(superseded_animation_path IN ITEMS
    services/animation/SettingsAnimationController.cpp
    services/animation/SettingsAnimationController.hpp
    services/animation/SettingsTyphonControlClient.cpp
    services/animation/SettingsTyphonControlClient.hpp
)
    if(EXISTS "${SETTINGS_SOURCE_DIR}/${superseded_animation_path}")
        message(FATAL_ERROR "Superseded C++ animation implementation remains: ${superseded_animation_path}")
    endif()
    if(settings_core_cmake MATCHES "${superseded_animation_path}")
        message(FATAL_ERROR "Superseded C++ animation implementation remains in the production target: ${superseded_animation_path}")
    endif()
endforeach()
if(settings_core_cmake MATCHES "target_link_libraries\\(astrea-settings-core PUBLIC[^)]*Qt6::Network")
    message(FATAL_ERROR "Qt6::Network must remain private to astrea-settings-core")
endif()
foreach(redundant_context_property IN ITEMS
    "setContextProperty(QStringLiteral(\"WallpaperController\")"
    "setContextProperty(QStringLiteral(\"BluetoothService\")"
    "setContextProperty(QStringLiteral(\"AudioService\")"
)
    string(FIND "${settings_application_source}" "${redundant_context_property}" context_property_position)
    if(NOT context_property_position EQUAL -1)
        message(FATAL_ERROR "Redundant Settings context property returned: ${redundant_context_property}")
    endif()
endforeach()
foreach(runtime_enum_registration_source IN ITEMS
    "${settings_application_source}"
    "${settings_bluetooth_qml_test_source}"
)
if(runtime_enum_registration_source MATCHES "qmlRegisterUncreatableMetaObject")
    message(FATAL_ERROR "Astrea.System enum registration must come from the generated QML module")
endif()
endforeach()
foreach(system_qml_module_token IN ITEMS
    "qt_add_qml_module(astrea-shared-system-qt"
    "URI Astrea.System"
    "VERSION 1.0"
    "SOURCES system/SystemServiceState.hpp"
)
    string(FIND "${shared_system_cmake}" "${system_qml_module_token}" system_qml_module_position)
    if(system_qml_module_position EQUAL -1)
        message(FATAL_ERROR "The shared Astrea.System QML module is missing '${system_qml_module_token}'")
    endif()
endforeach()
string(FIND "${shared_system_service_state_header}" "QML_NAMED_ELEMENT(System)"
    system_namespace_qml_type_position)
if(system_namespace_qml_type_position EQUAL -1)
    message(FATAL_ERROR "Astrea::System must be declared as the System QML namespace type")
endif()
string(FIND "${settings_application_source}" "m_controller->bluetooth()->start();"
    bluetooth_start_position)
string(FIND "${settings_application_source}" "m_controller->audio()->start();"
    audio_start_position)
string(FIND "${settings_application_source}" "if (!initializeQml())" qml_initialization_position)
string(FIND "${settings_application_source}" "m_engine->load(" qml_load_position)
if(bluetooth_start_position EQUAL -1 OR audio_start_position EQUAL -1
   OR qml_initialization_position EQUAL -1 OR qml_load_position EQUAL -1
   OR bluetooth_start_position GREATER_EQUAL audio_start_position
   OR audio_start_position GREATER_EQUAL qml_initialization_position
   OR qml_initialization_position GREATER_EQUAL qml_load_position)
    message(FATAL_ERROR "Settings must start Bluetooth and Audio after controller construction and before QML load")
endif()
string(FIND "${settings_navigation_catalog_source}"
    "qrc:/qt/qml/Astrea/Settings/qml/pages/system/Audio.qml" audio_route_position)
if(audio_route_position EQUAL -1)
    message(FATAL_ERROR "The Audio navigation entry must resolve through SettingsNavigationCatalog")
endif()
if(settings_application_source MATCHES "setContextProperty\\([^)]*AudioService")
    message(FATAL_ERROR "Settings must expose Audio through SettingsController.audio only")
endif()
string(FIND "${settings_application_header}" "m_controller;" controller_member_position)
string(FIND "${settings_application_header}" "m_engine;" engine_member_position)
if(controller_member_position EQUAL -1 OR engine_member_position EQUAL -1
   OR controller_member_position GREATER_EQUAL engine_member_position)
    message(FATAL_ERROR "The QML engine must be destroyed before SettingsController and its services")
endif()
foreach(audio_qml_test_token IN ITEMS
    "m_controller->selectedPageSource()"
    "AudioService::uiPercentToLinear(75.0)"
    "defaultOutputRequests"
    "virtualOutputRemainsVisibleAndSelectable"
)
    string(FIND "${settings_audio_qml_test_source}" "${audio_qml_test_token}" audio_test_position)
    if(audio_test_position EQUAL -1)
        message(FATAL_ERROR "Settings Audio QML integration coverage is missing '${audio_qml_test_token}'")
    endif()
endforeach()
foreach(required_icon_provider_binding IN ITEMS
    "addImageProvider(QStringLiteral(\"astrea-icon\"), m_iconProvider)"
    "setContextProperty(QStringLiteral(\"AstreaIconProvider\")"
)
    string(FIND "${settings_application_source}" "${required_icon_provider_binding}" binding_position)
    if(binding_position EQUAL -1)
        message(FATAL_ERROR "Settings must expose its existing AstreaIconProvider: ${required_icon_provider_binding}")
    endif()
endforeach()

set(core_production_cpp_files
    core/SettingsController.cpp
    services/wallpaper/SettingsWallpaperController.cpp
    core/navigation/SettingsNavigationCatalog.cpp
    core/navigation/SettingsNavigationModel.cpp
    platform/linux/AdminGroupDetector.cpp
    platform/linux/AdministrativeGroupPolicy.cpp
    services/assets/SettingsIconResolver.cpp
    services/i18n/SettingsTranslationController.cpp
    services/profile/SettingsUserProfileProvider.cpp
    services/dock/SettingsDockController.cpp
)
foreach(relative_path IN LISTS core_production_cpp_files)
    string(FIND "${settings_tests_cmake}" "${relative_path}" repeated_position)
    if(NOT repeated_position EQUAL -1)
        message(FATAL_ERROR "Test CMake repeats core production source: ${relative_path}")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/Main.qml" main_source)
foreach(main_forbidden_token IN ITEMS
    "selectedSection"
    "selectSection"
    "pages/system/Compositor.qml"
    "pages/appearance/Wallpaper.qml"
    "pages/appearance/Dock.qml"
)
    string(FIND "${main_source}" "${main_forbidden_token}" main_token_position)
    if(NOT main_token_position EQUAL -1)
        message(FATAL_ERROR "Main.qml contains forbidden navigation detail '${main_forbidden_token}'")
    endif()
endforeach()
foreach(main_required_token IN ITEMS
    "SettingsController.selectedSidebarId"
    "SettingsController.navigateTo"
    "SettingsController.canGoBack"
    "SettingsController.canGoForward"
    "SettingsController.goBack"
    "SettingsController.goForward"
    "settingsNavigationToolbar"
    "settingsBackForwardControl"
)
    string(FIND "${main_source}" "${main_required_token}" main_required_position)
    if(main_required_position EQUAL -1)
        message(FATAL_ERROR "Main.qml is missing native navigation contract '${main_required_token}'")
    endif()
endforeach()
foreach(window_invariant IN ITEMS
    "height: Math.min(760, Screen.desktopAvailableHeight - 32)"
    "minimumHeight: 650"
    "maximumHeight: Screen.desktopAvailableHeight - 16"
)
    string(FIND "${main_source}" "${window_invariant}" window_invariant_position)
    if(window_invariant_position EQUAL -1)
        message(FATAL_ERROR "Main.qml is missing window sizing invariant: ${window_invariant}")
    endif()
endforeach()

set(production_source_files
    backend/Cargo.toml
    backend/Cargo.lock
    backend/build.rs
    cmake/RustBackend.cmake
    backend/src/lib.rs
    backend/src/animation/mod.rs
    backend/src/animation/state.rs
    backend/src/animation/qobject.rs
    backend/src/theme_config/mod.rs
    backend/src/appearance/mod.rs
    backend/src/appearance/config.rs
    backend/src/appearance/worker.rs
    backend/src/appearance/qobject.rs
    backend/src/icons/mod.rs
    backend/src/icons/catalog.rs
    backend/src/icons/config.rs
    backend/src/icons/icon_lookup.rs
    backend/src/icons/state.rs
    backend/src/icons/worker.rs
    backend/src/icons/qobject.rs
    backend/src/typhon/mod.rs
    backend/src/typhon/protocol.rs
    backend/src/typhon/discovery.rs
    backend/src/typhon/client.rs
    core/SettingsController.cpp
    core/SettingsController.hpp
    services/wallpaper/SettingsWallpaperController.hpp
    core/navigation/SettingsNavigationCatalog.cpp
    core/navigation/SettingsNavigationCatalog.hpp
    core/navigation/SettingsNavigationEntry.hpp
    core/navigation/SettingsNavigationModel.cpp
    core/navigation/SettingsNavigationModel.hpp
    platform/linux/AdminGroupDetector.cpp
    platform/linux/AdminGroupDetector.hpp
    platform/linux/AdministrativeGroupPolicy.cpp
    platform/linux/AdministrativeGroupPolicy.hpp
    services/assets/SettingsIconResolver.cpp
    services/assets/SettingsIconResolver.hpp
    services/i18n/SettingsTranslationController.cpp
    services/i18n/SettingsTranslationController.hpp
    services/profile/SettingsUserProfile.hpp
    services/profile/SettingsUserProfileProvider.cpp
    services/profile/SettingsUserProfileProvider.hpp
    services/dock/SettingsDockController.cpp
    services/dock/SettingsDockController.hpp
    app/main.cpp
    app/SettingsApplication.cpp
    app/SettingsApplication.hpp
    qml/Main.qml
    qml/components/AppIcon.qml
    qml/components/navigation/NavItem.qml
    qml/components/navigation/HubNavigationRow.qml
    qml/components/navigation/Sidebar.qml
    qml/pages/navigation/Hub.qml
    qml/pages/appearance/Appearance.qml
    qml/pages/appearance/VisualEffects.qml
    qml/pages/appearance/Icons.qml
    qml/pages/appearance/MaterialPreview.qml
    qml/pages/appearance/MaterialShowcase.qml
    qml/pages/appearance/Animations.qml
    qml/pages/appearance/Wallpaper.qml
    qml/pages/system/Compositor.qml
    qml/pages/appearance/Dock.qml
    qml/pages/system/Bluetooth.qml
)

foreach(relative_path IN LISTS production_source_files)
    if(NOT EXISTS "${SETTINGS_SOURCE_DIR}/${relative_path}")
        message(FATAL_ERROR "Settings production source is missing: ${relative_path}")
    endif()
endforeach()

if(NOT EXISTS "${SETTINGS_SOURCE_DIR}/../../shared/theme/config/src/store.rs")
    message(FATAL_ERROR "Shared Rust theme configuration store is missing")
endif()

foreach(bar_bluetooth_source IN ITEMS
    "${SETTINGS_SOURCE_DIR}/../../Shell/Topbar/qml/popups/BluetoothPopup.qml"
    "${SETTINGS_SOURCE_DIR}/../../Shell/Topbar/qml/indicators/BluetoothIndicator.qml"
)
    if(NOT EXISTS "${bar_bluetooth_source}")
        message(FATAL_ERROR "The existing Bar Bluetooth QML source is missing: ${bar_bluetooth_source}")
    endif()
    file(READ "${bar_bluetooth_source}" bar_bluetooth_source_text)
    foreach(settings_only_bluetooth_action IN ITEMS
        "pairDevice(" "cancelPairing(" "setDeviceTrusted(" "forgetDevice(" "agentRequest"
    )
        string(FIND "${bar_bluetooth_source_text}" "${settings_only_bluetooth_action}"
            settings_only_action_position)
        if(NOT settings_only_action_position EQUAL -1)
            message(FATAL_ERROR "Bar Bluetooth QML must remain outside Settings pairing actions: ${bar_bluetooth_source}")
        endif()
    endforeach()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/core/navigation/SettingsNavigationEntry.hpp" navigation_entry_source)
file(READ "${SETTINGS_SOURCE_DIR}/core/navigation/SettingsNavigationCatalog.cpp" navigation_catalog_source)
file(READ "${SETTINGS_SOURCE_DIR}/core/navigation/SettingsNavigationModel.hpp" navigation_model_header)
file(READ "${SETTINGS_SOURCE_DIR}/core/navigation/SettingsNavigationModel.cpp" navigation_model_source)
file(READ "${SETTINGS_SOURCE_DIR}/core/SettingsController.hpp" controller_header)
file(READ "${SETTINGS_SOURCE_DIR}/core/SettingsController.cpp" controller_source)
foreach(navigation_forbidden_token IN ITEMS
    "Kind::Section"
    "Kind::Child"
    "toggleSection"
    "sectionKey"
    "parentSection"
    "expanded"
    "SelectedRole"
    "selectedSection"
    "selectSection"
)
    foreach(navigation_source IN ITEMS
        navigation_entry_source navigation_catalog_source navigation_model_header
        navigation_model_source controller_header controller_source
    )
        string(FIND "${${navigation_source}}" "${navigation_forbidden_token}" navigation_token_position)
        if(NOT navigation_token_position EQUAL -1)
            message(FATAL_ERROR "Obsolete navigation token '${navigation_forbidden_token}' found in ${navigation_source}")
        endif()
    endforeach()
endforeach()
foreach(navigation_required_token IN ITEMS
    "Kind::Hub"
    "sidebarVisible"
    "parentId"
    "appearance"
    "Appearance.qml"
    "bluetooth"
    "pages/system/Bluetooth.qml"
    "display"
    "pages/system/Display.qml"
    "settings.nav.display.subtitle"
    "Animations.qml"
    "visual-effects"
    "VisualEffects.qml"
    "icons"
    "Icons.qml"
    "wallpaper"
    "Wallpaper.qml"
    "dock"
    "Dock.qml"
    "animations"
    "settings.nav.appearance.subtitle"
    "childrenForId"
    "firstNavigableSidebarDestination"
    "sidebarAncestorForId"
)
    string(FIND "${navigation_entry_source}${navigation_catalog_source}${navigation_model_header}${navigation_model_source}"
        "${navigation_required_token}" navigation_required_position)
    if(navigation_required_position EQUAL -1)
        message(FATAL_ERROR "Native destination graph is missing '${navigation_required_token}'")
    endif()
endforeach()
file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/system/Display.qml" display_page_source)
foreach(display_required_token IN ITEMS
    "objectName: \"displayPage\""
    "objectName: \"displayPreviewSection\""
    "objectName: \"displayOutputPreview\""
    "objectName: \"displayOutputTitle\""
    "objectName: \"displayResolutionSectionHeader\""
    "objectName: \"displaySettingsCard\""
    "objectName: \"displayRefreshControl\""
    "objectName: \"displayScaleControl\""
    "objectName: \"displayVrrControl\""
    "objectName: \"displayConnector\""
    "objectName: \"displayPreferredBadge_\""
    "objectName: \"displayPreferredLabel_\""
    "objectName: \"displayOutputsTruncated\""
    "objectName: \"displayModesTruncated\""
    "objectName: \"displayRefreshError\""
    "objectName: \"displayRetryButton\""
    "SettingsController.wallpaper"
    "Components.WallpaperPreviewImage"
    "wallpaper: root.wallpaper"
    "objectName: \"displayNightShiftToggle\""
    "root.nightShiftController.apply(JSON.stringify(next))"
    "Text.PlainText"
    "modelData.preferred"
    "Additional displays are not shown."
    "Some available modes are not shown."
    "Preferred"
    "root.controller.refresh()"
    "RESOLUTION"
)
    string(FIND "${display_page_source}" "${display_required_token}" display_required_position)
    if(display_required_position EQUAL -1)
        message(FATAL_ERROR "Display page is missing '${display_required_token}'")
    endif()
endforeach()
file(READ "${SETTINGS_SOURCE_DIR}/qml/components/WallpaperPreviewImage.qml" wallpaper_preview_source)
foreach(wallpaper_preview_token IN ITEMS "effectivePreviewUrl" "effectiveFit")
    string(FIND "${wallpaper_preview_source}" "${wallpaper_preview_token}" wallpaper_preview_position)
    if(wallpaper_preview_position EQUAL -1)
        message(FATAL_ERROR "Wallpaper preview is missing '${wallpaper_preview_token}'")
    endif()
endforeach()
string(FIND "${display_page_source}" "Native" display_native_label_position)
if(NOT display_native_label_position EQUAL -1)
    message(FATAL_ERROR "Display preferred-mode evidence must not be labeled Native")
endif()
foreach(display_forbidden_token IN ITEMS
    "Process {"
    "hyprctl"
    "xrandr"
    "Keep Changes"
    "pointerShape: Qt.PointingHandCursor"
)
    string(FIND "${display_page_source}" "${display_forbidden_token}" display_forbidden_position)
    if(NOT display_forbidden_position EQUAL -1)
        message(FATAL_ERROR "Display page must go through the Typhon controller; found '${display_forbidden_token}'")
    endif()
endforeach()
file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/Icons.qml" icons_source)
foreach(icons_required_token IN ITEMS
    "objectName: \"iconsPage\""
    "SettingsController.icons"
    "root.controller.iconThemes"
    "Controls.SearchField"
    "selectedIconTheme"
    "setIconTheme"
    "useSystemDefault"
    "controller.busy"
    "controller.lastError"
    "Keys.onPressed"
    "system-default"
)
    string(FIND "${icons_source}" "${icons_required_token}" icons_required_position)
    if(icons_required_position EQUAL -1)
        message(FATAL_ERROR "Icons page is missing '${icons_required_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/Appearance.qml" appearance_source)
foreach(appearance_required_token IN ITEMS
    "objectName: \"appearancePage\""
    "objectName: \"appearanceScrollPage\""
    "objectName: \"systemTheme-astrea\""
    "objectName: \"appearanceOption-auto\""
    "objectName: \"appearanceOption-light\""
    "objectName: \"appearanceOption-dark\""
    "objectName: \"accentOption-blue\""
    "objectName: \"accentOption-purple\""
    "objectName: \"accentOption-red\""
    "objectName: \"accentOption-orange\""
    "objectName: \"accentOption-yellow\""
    "objectName: \"accentOption-green\""
    "objectName: \"accentOption-teal\""
    "objectName: \"iconAppearance-default\""
    "objectName: \"iconAppearance-monochrome\""
    "SettingsController.wallpaper"
    "wallpaperController.effectivePreviewUrl"
    "wallpaperController.effectiveFit"
    "wallpaperController.refresh()"
    "objectName: \"iconAppearance-tinted\""
    "apps.settings.pages.appearance.text.appearance"
    "SettingsController.appearance.setThemePreference"
    "SettingsController.appearance.setAccentHex"
    "SettingsController.appearance.setIconAppearance"
    "appearancePersistenceError"
    "SettingsController.appearance.lastError !== \"\""
    "apps.settings.pages.appearance.text.accent_color"
    "apps.settings.pages.appearance.text.app_icons"
    "apps.settings.pages.appearance.option.monochrome"
    "apps.settings.pages.appearance.option.tinted"
)
    string(FIND "${appearance_source}" "${appearance_required_token}" appearance_required_position)
    if(appearance_required_position EQUAL -1)
        message(FATAL_ERROR "Appearance page is missing '${appearance_required_token}'")
    endif()
endforeach()

string(FIND "${appearance_source}"
    "apps.settings.pages.appearance.text.appearance" appearance_mode_position)
string(FIND "${appearance_source}"
    "apps.settings.pages.appearance.text.accent_color" appearance_accent_position)
string(FIND "${appearance_source}"
    "apps.settings.pages.appearance.text.app_icons" appearance_icons_position)
if(appearance_mode_position LESS 0 OR
   appearance_accent_position LESS 0 OR appearance_icons_position LESS 0 OR
   NOT appearance_mode_position LESS appearance_accent_position OR
   NOT appearance_accent_position LESS appearance_icons_position)
    message(FATAL_ERROR "Appearance sections are not ordered Appearance, Accent Color, App Icons")
endif()

foreach(appearance_forbidden_token IN ITEMS
    "interfaceStyleOption-"
    "Components.Theme.setThemePreference"
    "Components.Theme.setAccentHex"
    "Components.Theme.setIconAppearance"
    "Components.Theme.save()"
    "apps.settings.pages.appearance.text.interface_style"
)
    string(FIND "${appearance_source}" "${appearance_forbidden_token}" appearance_forbidden_position)
    if(NOT appearance_forbidden_position EQUAL -1)
        message(FATAL_ERROR "Appearance.qml retains migrated mutation/control '${appearance_forbidden_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/VisualEffects.qml" visual_effects_source)
foreach(visual_effects_required_token IN ITEMS
    "objectName: \"visualEffectsPage\""
    "SettingsController.visualEffects"
    "text: I18n.tr(\"apps.settings.pages.visual_effects.material\", \"MATERIAL\")"
    "\"Glass\""
    "\"Frosted\""
    "from: 0.0"
    "to: 1.0"
    "stepSize: 0.01"
    "modelValueEnabled: root.available"
    "modelValue: root.controller ? root.controller.materialPosition : 0.5"
    "detentValue: root.controller"
    "onValueEdited"
    "root.controller.flush()"
    "property bool advancedExpanded: false"
    "visible: root.advancedExpanded"
    "materialBlurSlider"
    "materialSaturationSlider"
    "materialNoiseSlider"
    "root.controller.resetOverrides()"
    "objectName: \"materialProgramSelector\""
    "root.controller.selectMaterialProgram"
    "materialProgramFallbackStatus"
    "materialProgramRenderingStatus"
    "MaterialProgramParameterEditor"
    "trustedProgramBuiltInMaterialNote"
)
    string(FIND "${visual_effects_source}" "${visual_effects_required_token}" visual_effects_position)
    if(visual_effects_position EQUAL -1)
        message(FATAL_ERROR "Visual Effects material controller is missing '${visual_effects_required_token}'")
    endif()
endforeach()
file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/MaterialProgramParameterEditor.qml"
    material_program_editor_source)
foreach(material_program_editor_required_token IN ITEMS
    "parameterType === \"float\""
    "parameterType === \"int\""
    "parameterType === \"vec2\""
    "parameterType === \"vec3\""
    "parameterType === \"vec4\""
    "setMaterialProgramFloatParameter"
    "setMaterialProgramIntParameter"
    "setMaterialProgramVectorComponent"
    "clearMaterialProgramParameter"
    "flushMaterialProgramParameters"
)
    string(FIND "${material_program_editor_source}" "${material_program_editor_required_token}"
        material_program_editor_position)
    if(material_program_editor_position EQUAL -1)
        message(FATAL_ERROR "Material Program editor is missing '${material_program_editor_required_token}'")
    endif()
endforeach()
foreach(visual_effects_forbidden_token IN ITEMS
    "materialOption-default"
    "materialOption-transparent"
    "materialOption-frosted"
    "INTERFACE STYLE"
    "Components.Theme.setShellStyle"
    "Components.Theme.save()"
    "setShellStyle("
    "Theme.save()"
    "refraction"
    "distortion"
    "GLSL"
    "tint color"
    "downloadable"
)
    string(FIND "${visual_effects_source}" "${visual_effects_forbidden_token}" visual_effects_forbidden_position)
    if(NOT visual_effects_forbidden_position EQUAL -1)
        message(FATAL_ERROR "Visual Effects contains forbidden legacy/Phase 2 control '${visual_effects_forbidden_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/theme/State.qml" theme_state_source)
file(READ "${SETTINGS_SOURCE_DIR}/qml/components/Theme.qml" theme_component_source)
foreach(readonly_projection IN ITEMS
    "readonly property int themeMode"
    "readonly property string themePreference"
    "readonly property string accentHex"
    "readonly property string iconAppearance"
)
    foreach(projection_source IN ITEMS theme_state_source theme_component_source)
        string(FIND "${${projection_source}}" "${readonly_projection}"
            readonly_projection_position)
        if(readonly_projection_position EQUAL -1)
            message(FATAL_ERROR
                "Live theme projection ${projection_source} is missing read-only property '${readonly_projection}'")
        endif()
    endforeach()
endforeach()
foreach(migrated_theme_writer IN ITEMS
    "ThemeController.themeMode ="
    "ThemeController.themePreference ="
    "ThemeController.accentHex ="
    "ThemeController.iconAppearance ="
    "Borealis.State.themeMode ="
    "Borealis.State.themePreference ="
    "Borealis.State.accentHex ="
    "Borealis.State.iconAppearance ="
    "onThemeModeChanged:"
)
    string(FIND "${theme_state_source}${theme_component_source}" "${migrated_theme_writer}"
        migrated_theme_writer_position)
    if(NOT migrated_theme_writer_position EQUAL -1)
        message(FATAL_ERROR "Settings theme projection reintroduced migrated writer '${migrated_theme_writer}'")
    endif()
endforeach()
foreach(removed_theme_helper IN ITEMS
    "function setThemePreference"
    "function setAccentHex"
    "function setIconAppearance"
)
    string(FIND "${theme_state_source}${theme_component_source}" "${removed_theme_helper}"
        removed_theme_helper_position)
    if(NOT removed_theme_helper_position EQUAL -1)
        message(FATAL_ERROR "QML Theme retains migrated writer helper '${removed_theme_helper}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/../../shared/theme/ThemeController.cpp" theme_controller_source)
foreach(theme_controller_required_token IN ITEMS
    "object.insert(QStringLiteral(\"shell_style\")"
    "object.insert(QStringLiteral(\"icon_style\")"
    "object.insert(QStringLiteral(\"icon_theme\")"
    "object.insert(QStringLiteral(\"audio_osd_style\")"
    "ConfigFileLock lock(m_configPath)"
)
    string(FIND "${theme_controller_source}" "${theme_controller_required_token}"
        theme_controller_required_position)
    if(theme_controller_required_position EQUAL -1)
        message(FATAL_ERROR "ThemeController legacy writer is missing '${theme_controller_required_token}'")
    endif()
endforeach()
foreach(rust_owned_or_compat_key IN ITEMS
    "object.insert(QStringLiteral(\"theme_preference\")"
    "object.insert(QStringLiteral(\"accent\")"
    "object.insert(QStringLiteral(\"icon_appearance\")"
    "object.insert(QStringLiteral(\"system_icon_theme\")"
    "object.insert(QStringLiteral(\"theme\")"
    "object.insert(QStringLiteral(\"theme_mode\")"
)
    string(FIND "${theme_controller_source}" "${rust_owned_or_compat_key}"
        rust_owned_write_position)
    if(NOT rust_owned_write_position EQUAL -1)
        message(FATAL_ERROR "ThemeController still persists Rust-owned or compatibility key ${rust_owned_or_compat_key}")
    endif()
endforeach()

foreach(qml_path IN ITEMS
    qml/pages/appearance/Appearance.qml
    qml/pages/appearance/VisualEffects.qml
    qml/pages/appearance/MaterialProgramParameterEditor.qml
    qml/pages/appearance/Icons.qml
)
    file(READ "${SETTINGS_SOURCE_DIR}/${qml_path}" qml_page_source)
    foreach(filesystem_mutation_token IN ITEMS "theme.json" "QFile" "writeFile(" "readFile(")
        string(FIND "${qml_page_source}" "${filesystem_mutation_token}"
            filesystem_mutation_position)
        if(NOT filesystem_mutation_position EQUAL -1)
            message(FATAL_ERROR "QML page ${qml_path} owns config/filesystem logic '${filesystem_mutation_token}'")
        endif()
    endforeach()
endforeach()
foreach(qml_boundary_source IN ITEMS visual_effects_source material_program_editor_source)
    foreach(material_program_qml_forbidden_token IN ITEMS
        "schemaSignature" "schema_signature" "rendererId" "renderer_id"
        "shaderSource" "shaderPath" "GLSL" "theme.json" "QLocalSocket"
        "QLocalServer" "connectToServer" "ControlRequest" "material.program.state.get"
        "compositor.protocol" "WaylandConnection"
    )
        string(FIND "${${qml_boundary_source}}" "${material_program_qml_forbidden_token}"
            material_program_qml_forbidden_position)
        if(NOT material_program_qml_forbidden_position EQUAL -1)
            message(FATAL_ERROR
                "QML owns Material Program schema, rendering, persistence, or IPC token '${material_program_qml_forbidden_token}'")
        endif()
    endforeach()
endforeach()
foreach(phase2_visual_control IN ITEMS "refraction" "distortion" "noiseAmount" "GLSL" "specular")
    string(FIND "${visual_effects_source}" "${phase2_visual_control}" phase2_control_position)
    if(NOT phase2_control_position EQUAL -1)
        message(FATAL_ERROR "Phase 2 visual control '${phase2_visual_control}' is premature")
    endif()
endforeach()

foreach(appearance_forbidden_token IN ITEMS
    "interfaceBackdropOpacity"
    "previewWindow"
    "previewLightBackground"
    "previewDarkBackground"
    "#4d75a8"
    "#9a62ba"
    "#2ea4a4"
)
    string(FIND "${appearance_source}" "${appearance_forbidden_token}" appearance_forbidden_position)
    if(NOT appearance_forbidden_position EQUAL -1)
        message(FATAL_ERROR "Appearance.qml still owns preview rendering token '${appearance_forbidden_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/components/navigation/Sidebar.qml" sidebar_source)
foreach(sidebar_forbidden_token IN ITEMS
    "section"
    "child"
    "toggleSection"
    "leftInset"
    "compact"
    "sectionMouse"
    "expanded"
)
    string(FIND "${sidebar_source}" "${sidebar_forbidden_token}" sidebar_token_position)
    if(NOT sidebar_token_position EQUAL -1)
        message(FATAL_ERROR "Flat Sidebar contains obsolete expansion behavior '${sidebar_forbidden_token}'")
    endif()
endforeach()
foreach(sidebar_required_token IN ITEMS
    "root.model"
    "root.selectedId"
    "root.selectId(model.entryId)"
    "settingsSidebar"
)
    string(FIND "${sidebar_source}" "${sidebar_required_token}" sidebar_required_position)
    if(sidebar_required_position EQUAL -1)
        message(FATAL_ERROR "Flat Sidebar is missing '${sidebar_required_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/navigation/Hub.qml" hub_source)
foreach(hub_required_token IN ITEMS
    "settingsHubPage"
    "SettingsController.currentDestination"
    "SettingsController.currentDestinationChildren"
    "SettingsController.navigateTo(descriptor.entryId)"
    "Form.PageHeader"
    "function iconSourceFor"
    "SettingsController.iconUrlForWeight("
    "iconSource"
)
    string(FIND "${hub_source}" "${hub_required_token}" hub_required_position)
    if(hub_required_position EQUAL -1)
        message(FATAL_ERROR "Generic Hub is missing '${hub_required_token}'")
    endif()
endforeach()
foreach(hub_forbidden_token IN ITEMS
    "Wallpaper.qml"
    "Dock.qml"
    "currentDestinationId ==="
    "if (currentDestination"
)
    string(FIND "${hub_source}" "${hub_forbidden_token}" hub_forbidden_position)
    if(NOT hub_forbidden_position EQUAL -1)
        message(FATAL_ERROR "Generic Hub contains hardcoded destination behavior '${hub_forbidden_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/components/navigation/HubNavigationRow.qml" hub_row_source)
foreach(hub_row_required_token IN ITEMS "destinationId" "signal clicked" "chevron")
    string(FIND "${hub_row_source}" "${hub_row_required_token}" hub_row_required_position)
    if(hub_row_required_position EQUAL -1)
        message(FATAL_ERROR "Hub navigation row is missing '${hub_row_required_token}'")
    endif()
endforeach()

# SettingRow is a facade over the SDK row, which owns the geometry.
file(READ "${SETTINGS_SOURCE_DIR}/../../shared/qml/AppSettingRow.qml" setting_row_source)
foreach(setting_row_invariant IN ITEMS
    "spacing: sr.theme.spacingMicro"
    "implicitHeight: Math.max(sr.sublabel !== \"\" ? 64 : 52, rowLayout.implicitHeight + sr.theme.spacingMedium * 2)"
)
    string(FIND "${setting_row_source}" "${setting_row_invariant}" setting_row_invariant_position)
    if(setting_row_invariant_position EQUAL -1)
        message(FATAL_ERROR "SettingRow.qml is missing shared geometry invariant: ${setting_row_invariant}")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/components/AppIcon.qml" app_icon_source)
string(FIND "${app_icon_source}" "image://astrea-icon/" app_icon_provider_position)
if(app_icon_provider_position EQUAL -1)
    message(FATAL_ERROR "Settings AppIcon must use the registered astrea-icon provider")
endif()
string(FIND "${app_icon_source}" "image://icon/" wrong_app_icon_provider_position)
if(NOT wrong_app_icon_provider_position EQUAL -1)
    message(FATAL_ERROR "Settings AppIcon uses the unregistered icon provider")
endif()

file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/MaterialPreview.qml" material_preview_source)
foreach(material_preview_required_token IN ITEMS
    "objectName: \"materialPreview\""
    "objectName: \"materialPreviewWallpaper\""
    "objectName: \"materialPreviewFallback\""
    "property var controller"
    "property real effectiveBlur"
    "property real effectiveSaturation"
    "property real effectiveNoise"
    "import Astrea.Effects"
    "effectEnabled: root.visible && root.liveEffectEnabled && effectAvailable"
    "objectName: \"materialPreviewLiveEffect\""
    "liveMaterial.effectActive"
    "fallbackApproximation: true"
    "root.usingFallback"
)
    string(FIND "${material_preview_source}" "${material_preview_required_token}" material_preview_token_position)
    if(material_preview_token_position EQUAL -1)
        message(FATAL_ERROR "MaterialPreview.qml is missing '${material_preview_required_token}'")
    endif()
endforeach()
foreach(material_preview_forbidden_token IN ITEMS
    "rendererPreviewSource"
    "rendererPreviewReady"
    "rendererPreviewRequested"
    "rendererFrame"
    "materialId"
    "effectIntensity"
    "blurRadius"
    "setBlurRadius")
    string(FIND "${material_preview_source}" "${material_preview_forbidden_token}" material_preview_forbidden_position)
    if(NOT material_preview_forbidden_position EQUAL -1)
        message(FATAL_ERROR "MaterialPreview.qml retains dead or non-semantic state '${material_preview_forbidden_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/MaterialShowcase.qml" material_showcase_source)
foreach(material_showcase_required_token IN ITEMS
    "fallbackApproximation"
    "property real effectiveBlur"
    "property real effectiveSaturation"
    "property real effectiveNoise"
    "APPROXIMATION")
    string(FIND "${material_showcase_source}" "${material_showcase_required_token}" material_showcase_token_position)
    if(material_showcase_token_position EQUAL -1)
        message(FATAL_ERROR "MaterialShowcase.qml is missing '${material_showcase_required_token}'")
    endif()
endforeach()
string(FIND "${material_showcase_source}" "materialId" material_showcase_material_id_position)
if(NOT material_showcase_material_id_position EQUAL -1)
    message(FATAL_ERROR "MaterialShowcase.qml retains the obsolete three-option materialId contract")
endif()

file(READ "${SETTINGS_SOURCE_DIR}/../../shared/platform/wayland/effects/AstreaWaylandEffects.cpp"
    wayland_effects_source)
string(REGEX MATCHALL "return m_available;" wayland_effects_returns
    "${wayland_effects_source}")
list(LENGTH wayland_effects_returns wayland_effects_return_count)
if(wayland_effects_return_count LESS 2)
    message(FATAL_ERROR "Wayland effects initialization must return actual availability")
endif()
string(FIND "${wayland_effects_source}" "m_surfaces" global_surface_map_position)
if(NOT global_surface_map_position EQUAL -1)
    message(FATAL_ERROR "Per-surface effect proxies must not be owned by the application manager")
endif()

string(REPLACE "|" ";" wayland_effects_production_sources
    "${WAYLAND_EFFECTS_SOURCE_FILES}")
foreach(production_source IN LISTS wayland_effects_production_sources)
    if(NOT EXISTS "${production_source}")
        message(FATAL_ERROR "Public Wayland-effects production source is missing: ${production_source}")
    endif()
    file(READ "${production_source}" production_source_text)
    foreach(forbidden_wayland_operation IN ITEMS
        "wl_display_connect("
        "wl_surface_commit("
    )
        string(FIND "${production_source_text}" "${forbidden_wayland_operation}"
            forbidden_wayland_operation_position)
        if(NOT forbidden_wayland_operation_position EQUAL -1)
            message(FATAL_ERROR
                "Public Wayland-effects production source must not call '${forbidden_wayland_operation}'"
                ": ${production_source}")
        endif()
    endforeach()
endforeach()
foreach(wayland_effects_required_token IN ITEMS
    "wl_display_roundtrip(m_display)"
    "updateCapabilities(flags)"
    "updateAvailability()"
    "requestQtFrame(window)"
)
    string(FIND "${wayland_effects_source}" "${wayland_effects_required_token}"
        wayland_effects_token_position)
    if(wayland_effects_token_position EQUAL -1)
        message(FATAL_ERROR "Wayland effects manager is missing '${wayland_effects_required_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/../../shared/platform/wayland/effects/AstreaEffectSurfaceController.cpp"
    effect_surface_controller_source)
foreach(effect_surface_controller_required_token IN ITEMS
    "const bool initialized = effects && effects->initialize();"
    "m_available = initialized && effects->available();"
)
    string(FIND "${effect_surface_controller_source}" "${effect_surface_controller_required_token}"
        effect_surface_controller_token_position)
    if(effect_surface_controller_token_position EQUAL -1)
        message(FATAL_ERROR "Effect surface controller is missing '${effect_surface_controller_required_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/CMakeLists.txt" settings_cmake_source)
# Match the version floor, not the component list, which grows with the app.
if(NOT settings_cmake_source MATCHES "find_package\\(Qt6 6\\.([89]|[1-9][0-9])[ \t]+REQUIRED")
    message(FATAL_ERROR "Standalone Settings must require Qt 6.8 or newer")
endif()

file(READ "${SETTINGS_SOURCE_DIR}/../../shared/CMakeLists.txt" shared_cmake_source)
file(READ "${SETTINGS_SOURCE_DIR}/../../shared/platform/wayland/Effects.cmake"
    shared_effects_config_source)
string(FIND "${shared_effects_config_source}"
    "add_library(astrea-shared-wayland-effects STATIC" shared_effects_target_position)
if(shared_effects_target_position EQUAL -1)
    message(FATAL_ERROR "Shared Wayland-effects target declaration is missing")
endif()
string(REGEX MATCH
    "find_package\\([ \\t\\r\\n]*Qt6[ \\t\\r\\n]+([0-9]+\\.[0-9]+)[ \\t\\r\\n]+REQUIRED"
    shared_qt_floor_match "${shared_cmake_source}")
if(NOT shared_qt_floor_match)
    message(FATAL_ERROR "Shared Wayland effects must declare a versioned Qt requirement")
endif()
set(shared_qt_floor "${CMAKE_MATCH_1}")
if(shared_qt_floor VERSION_LESS "6.8")
    message(FATAL_ERROR "Shared Wayland effects must require Qt 6.8 or newer for WindowContainer")
endif()

file(READ "${SETTINGS_SOURCE_DIR}/../../shared/platform/wayland/effects/AstreaEffectChildWindow.cpp"
    effect_child_window_source)
foreach(effect_child_window_required_token IN ITEMS
    "format.setAlphaBufferSize(8)"
    "Qt::WindowTransparentForInput"
    "QPlatformSurfaceEvent::SurfaceCreated"
    "QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed"
)
    string(FIND "${effect_child_window_source}" "${effect_child_window_required_token}"
        effect_child_window_token_position)
    if(effect_child_window_token_position EQUAL -1)
        message(FATAL_ERROR "Effect child window is missing '${effect_child_window_required_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/Wallpaper.qml" wallpaper_source)
foreach(wallpaper_required_token IN ITEMS
    "objectName: \"allWorkspacesToggle\""
    "objectName: \"blurredWallpaperToggle\""
    "objectName: \"transitionSelector\""
    "objectName: \"wallpaperRemoveDialog\""
    "objectName: \"wallpaperRemoveConfirmButton\""
    "objectName: \"wallpaperTile-\""
    "objectName: \"wallpaperTileImage-\""
    "import \"../../components/menu\" as WallpaperMenu"
    "WallpaperMenu.ContextMenu"
    "objectName: \"wallpaperContextMenu\""
    "objectName: \"wallpaperContextRemoveAction\""
    "acceptedButtons: Qt.LeftButton | Qt.RightButton"
    "mouse.button === Qt.RightButton"
    "contextWallpaperId"
    "source: root.controller.effectivePreviewUrl"
    "source: modelData.previewUrl"
    "sourceSize.width"
    "sourceSize.height"
    "enabled: false"
)
    string(FIND "${wallpaper_source}" "${wallpaper_required_token}" wallpaper_position)
    if(wallpaper_position EQUAL -1)
        message(FATAL_ERROR "Wallpaper deferred-control contract is missing '${wallpaper_required_token}'")
    endif()
endforeach()

foreach(wallpaper_forbidden_token IN ITEMS
    "wallpaperTileRemoveButton"
    "objectName: \"wallpaperRemoveButton\""
    "source: root.controller.effectiveSource"
    "source: modelData.resolvedSource"
    "source: modelData.source"
)
    string(FIND "${wallpaper_source}" "${wallpaper_forbidden_token}" wallpaper_position)
    if(NOT wallpaper_position EQUAL -1)
        message(FATAL_ERROR "Wallpaper QML owns raw source semantics via '${wallpaper_forbidden_token}'")
    endif()
endforeach()

file(READ "${SETTINGS_SOURCE_DIR}/qml/pages/appearance/Dock.qml" dock_source)
foreach(dock_required_token IN ITEMS
    "import \"../../components/controls\" as Controls"
    "Controls.Slider"
    "Controls.ToggleSwitch"
    "Controls.SelectButton"
)
    string(FIND "${dock_source}" "${dock_required_token}" dock_required_position)
    if(dock_required_position EQUAL -1)
        message(FATAL_ERROR "Dock page is missing reusable control contract '${dock_required_token}'")
    endif()
endforeach()
if(dock_source MATCHES "(^|\\n)[ \\t]*Slider[ \\t]*\\{")
    message(FATAL_ERROR "Dock page contains a direct unqualified Slider instance")
endif()
if(dock_source MATCHES "(^|\\n)[ \\t]*import QtQuick\\.Controls([ \\t]*$|[ \\t]*\\n)")
    message(FATAL_ERROR "Dock page retains the unused unqualified Qt Quick Controls import")
endif()

set(settings_control_paths
    components/controls/Slider.qml
    components/controls/ToggleSwitch.qml
    components/controls/SelectButton.qml
    components/controls/SearchField.qml
)
foreach(relative_path IN LISTS settings_control_paths)
    list(FIND registered_qml_files "${relative_path}" registered_index)
    if(registered_index EQUAL -1)
        message(FATAL_ERROR "Reusable control is not registered: ${relative_path}")
    endif()
    if(NOT EXISTS "${SETTINGS_SOURCE_DIR}/qml/${relative_path}")
        message(FATAL_ERROR "Reusable control source is missing: ${relative_path}")
    endif()
endforeach()

set(legacy_form_control_paths
    components/form/ToggleSwitch.qml
    components/form/SelectButton.qml
    components/form/SearchField.qml
)
foreach(relative_path IN LISTS legacy_form_control_paths)
    list(FIND registered_qml_files "${relative_path}" registered_index)
    if(NOT registered_index EQUAL -1)
        message(FATAL_ERROR "Legacy form control remains registered: ${relative_path}")
    endif()
    if(EXISTS "${SETTINGS_SOURCE_DIR}/qml/${relative_path}")
        message(FATAL_ERROR "Legacy form control source remains present: ${relative_path}")
    endif()
endforeach()

set(forbidden_production_tokens
    "import Quickshell"
    "Quickshell.Io"
    "LayerShellQt"
    "LayerShellHelper"
    "hyprctl"
    "QProcess"
    "Process {"
    "system("
    "popen("
    "pageIndex"
)
foreach(relative_path IN LISTS production_source_files)
    file(READ "${SETTINGS_SOURCE_DIR}/${relative_path}" source_text)
    set(source_forbidden_tokens ${forbidden_production_tokens})
    if(NOT relative_path MATCHES "^backend/" AND
       NOT relative_path STREQUAL "qml/pages/appearance/VisualEffects.qml")
        list(APPEND source_forbidden_tokens "Typhon")
    endif()
    foreach(token IN LISTS source_forbidden_tokens)
        string(FIND "${source_text}" "${token}" token_position)
        if(NOT token_position EQUAL -1)
            message(FATAL_ERROR "Forbidden token '${token}' found in production source ${relative_path}")
        endif()
    endforeach()
endforeach()

message(STATUS "Settings structure invariants passed (${registered_qml_count} registered QML files checked)")
