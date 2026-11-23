find_package(Qt6 6.6 REQUIRED COMPONENTS Gui Network Test)

function(add_settings_unit_test target source)
    add_executable(${target} "${source}")
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_CURRENT_SOURCE_DIR}/../../../shared"
    )
    target_link_libraries(${target} PRIVATE astrea-settings-core Qt6::Gui Qt6::Network Qt6::Test)
    target_compile_definitions(${target} PRIVATE
        ASTREA_ECLIPSE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    settings_enable_warnings(${target})
    settings_enable_sanitizers(${target})
    add_test(NAME ${target} COMMAND ${target})
endfunction()


# Verify the application's typography policy without requiring production UI assets.
qt_add_executable(settings-font-policy-test unit/SettingsFontPolicyTest.cpp)
target_include_directories(settings-font-policy-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(settings-font-policy-test PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test)
settings_enable_warnings(settings-font-policy-test)
settings_enable_sanitizers(settings-font-policy-test)
add_test(NAME settings-font-policy-test COMMAND settings-font-policy-test)
set_tests_properties(settings-font-policy-test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_settings_unit_test(settings-firewall-status-test unit/SettingsFirewallStatusTest.cpp)
add_settings_unit_test(settings-firewall-manager-test unit/SettingsFirewallManagerTest.cpp)
add_settings_unit_test(settings-application-permissions-test unit/SettingsApplicationPermissionsTest.cpp)
find_program(ASTREA_DBUS_RUN_SESSION dbus-run-session)
if(ASTREA_DBUS_RUN_SESSION)
    add_executable(settings-application-permissions-dbus-test unit/SettingsApplicationPermissionsDbusTest.cpp)
    target_link_libraries(settings-application-permissions-dbus-test PRIVATE astrea-settings-core Qt6::Test Qt6::DBus Qt6::Concurrent)
    settings_enable_warnings(settings-application-permissions-dbus-test)
    settings_enable_sanitizers(settings-application-permissions-dbus-test)
    add_test(NAME settings-application-permissions-dbus-test
        COMMAND "${ASTREA_DBUS_RUN_SESSION}" -- $<TARGET_FILE:settings-application-permissions-dbus-test>)
    set_tests_properties(settings-application-permissions-dbus-test PROPERTIES
        ENVIRONMENT "ASTREA_PERMISSION_TEST_PRIVATE_BUS=1" TIMEOUT 30)
endif()
add_settings_unit_test(settings-desktop-backend-test unit/SettingsDesktopBackendTest.cpp)
target_link_libraries(settings-desktop-backend-test PRIVATE astrea-bar-core Qt6::Concurrent Qt6::DBus)
add_settings_unit_test(settings-controller-test unit/SettingsControllerTest.cpp)
add_settings_unit_test(settings-spatial-audio-controller-test unit/SettingsSpatialAudioControllerTest.cpp)
add_settings_unit_test(settings-animation-controller-test unit/SettingsAnimationControllerTest.cpp)
add_settings_unit_test(settings-visual-effects-controller-test unit/SettingsVisualEffectsControllerTest.cpp)
add_settings_unit_test(settings-appearance-controller-test unit/SettingsAppearanceControllerTest.cpp)
add_settings_unit_test(settings-icons-controller-test unit/SettingsIconsControllerTest.cpp)
add_settings_unit_test(settings-dock-controller-test unit/SettingsDockControllerTest.cpp)
add_settings_unit_test(settings-wallpaper-controller-test unit/SettingsWallpaperControllerTest.cpp)
add_settings_unit_test(settings-navigation-model-test unit/SettingsNavigationModelTest.cpp)
add_settings_unit_test(settings-device-inventory-test unit/SettingsDeviceInventoryTest.cpp)
add_settings_unit_test(settings-user-profile-provider-test unit/SettingsUserProfileProviderTest.cpp)
add_settings_unit_test(screenshot-configuration-test unit/ScreenshotConfigurationTest.cpp)
target_link_libraries(screenshot-configuration-test PRIVATE astrea-shared-core)
add_settings_unit_test(admin-group-detector-test unit/AdminGroupDetectorTest.cpp)
add_settings_unit_test(administrative-group-policy-test unit/AdministrativeGroupPolicyTest.cpp)
add_settings_unit_test(theme-controller-test unit/ThemeControllerTest.cpp)
target_link_libraries(theme-controller-test PRIVATE astrea-shared-core)

function(add_settings_qml_integration_test target source)
    qt_add_executable(${target} "${source}")
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_CURRENT_SOURCE_DIR}/../../../shared"
    )
    target_link_libraries(${target} PRIVATE
        astrea-settings-core
        astrea-settings-ui
        astrea-settings-uiplugin
        astrea-shared-core
        astrea-shared-coreplugin
        astrea-shared-wayland-effects
        astrea-shared-wayland-effectsplugin
        Qt6::Core
        Qt6::Core5Compat
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Test
    )
    target_compile_definitions(${target} PRIVATE
        ASTREA_ECLIPSE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    qt_import_qml_plugins(${target})
    # Keep QML integration links on the same Rust backend re-export as the app.
    target_link_libraries(${target} PRIVATE
        "$<LINK_GROUP:RESCAN,astrea-shared-system-qt,astrea-shared-statusnotifier,${CMAKE_BINARY_DIR}/Settings/libastrea_settings_backend.a>"
    )
    settings_enable_warnings(${target})
    settings_enable_sanitizers(${target})
    add_test(NAME ${target} COMMAND ${target})

    set(test_environment
        "QT_QPA_PLATFORM=offscreen"
        "QML_IMPORT_PATH=${CMAKE_BINARY_DIR}"
    )
    if(ASTREA_ENABLE_ASAN)
        # Qt's offscreen graphics teardown leaks allocations in system font and GL libraries.
        list(APPEND test_environment "ASAN_OPTIONS=detect_leaks=0")
    endif()
    set_tests_properties(${target} PROPERTIES ENVIRONMENT "${test_environment}")
endfunction()

add_settings_qml_integration_test(settings-qml-smoke-test integration/SettingsQmlSmokeTest.cpp)
add_settings_qml_integration_test(settings-desktop-qml-test integration/SettingsDesktopQmlTest.cpp)
add_settings_qml_integration_test(settings-gaming-qml-test integration/SettingsGamingQmlTest.cpp)
add_settings_qml_integration_test(settings-component-smoke-test integration/SettingsComponentSmokeTest.cpp)
add_settings_qml_integration_test(settings-bluetooth-qml-test integration/SettingsBluetoothQmlTest.cpp)
add_settings_qml_integration_test(settings-audio-qml-test integration/SettingsAudioQmlTest.cpp)
add_settings_qml_integration_test(settings-internet-qml-test integration/SettingsInternetQmlTest.cpp)
add_settings_qml_integration_test(settings-display-qml-test integration/SettingsDisplayQmlTest.cpp)
add_settings_qml_integration_test(settings-animations-qml-test integration/SettingsAnimationsQmlTest.cpp)
add_settings_qml_integration_test(settings-visual-effects-qml-test integration/SettingsVisualEffectsQmlTest.cpp)
add_settings_qml_integration_test(screenshot-visual-qml-test integration/ScreenshotVisualQmlTest.cpp)
add_settings_qml_integration_test(screenshot-settings-qml-test integration/ScreenshotSettingsQmlTest.cpp)

add_test(NAME compositor-page-source-test
    COMMAND ${CMAKE_COMMAND}
        -DCOMPOSITOR_QML_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../qml/pages/system/Compositor.qml
        -P ${CMAKE_CURRENT_SOURCE_DIR}/static/CompositorPageSourceTest.cmake
)

get_target_property(_wayland_effects_target_sources astrea-shared-wayland-effects SOURCES)
set(_wayland_effects_production_sources)
foreach(_source IN LISTS _wayland_effects_target_sources)
    if(_source MATCHES "^platform/wayland/effects/.*\\.(cpp|hpp)$")
        list(APPEND _wayland_effects_production_sources
            "${CMAKE_CURRENT_SOURCE_DIR}/../../../shared/${_source}")
    endif()
endforeach()
list(REMOVE_DUPLICATES _wayland_effects_production_sources)
if(NOT _wayland_effects_production_sources)
    message(FATAL_ERROR "The public Wayland-effects target has no production sources")
endif()
string(JOIN "|" _wayland_effects_production_source_argument
    ${_wayland_effects_production_sources})

string(JOIN "|" _settings_qml_paths ${ASTREA_SETTINGS_QML_RELATIVE_FILES})
add_test(NAME settings-structure-test
    COMMAND ${CMAKE_COMMAND}
        -DSETTINGS_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/..
        -DSETTINGS_QML_FILES=${_settings_qml_paths}
        -DWAYLAND_EFFECTS_SOURCE_FILES=${_wayland_effects_production_source_argument}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/static/SettingsStructureTest.cmake
)

# Design-review tool: captures every route from the real app. Not a test.
add_settings_qml_integration_test(settings-route-gallery tools/SettingsRouteGallery.cpp)
target_sources(settings-route-gallery PRIVATE ../app/SettingsApplication.cpp)
target_link_libraries(settings-route-gallery PRIVATE astrea-shared-app-tiles)
set_tests_properties(settings-route-gallery PROPERTIES DISABLED TRUE)
