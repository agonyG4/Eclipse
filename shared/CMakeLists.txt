cmake_minimum_required(VERSION 3.16)
project(AstreaShared VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_AUTOMOC ON)

if(ASTREA_BUILD_SDK_ONLY)
    include(cmake/Core.cmake)

    if(BUILD_TESTING AND ASTREA_BUILD_TESTS)
        find_package(Qt6 6.8 REQUIRED COMPONENTS Test)

        add_executable(astrea-icon-provider-test tests/AstreaIconProviderTest.cpp)
        target_include_directories(astrea-icon-provider-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(astrea-icon-provider-test PRIVATE astrea-shared-core Qt6::Test)
        astrea_shared_enable_sanitizers(astrea-icon-provider-test)
        add_test(NAME astrea-icon-provider-test COMMAND astrea-icon-provider-test)

        add_executable(astrea-app-icon-qml-test tests/AstreaAppIconQmlTest.cpp)
        target_include_directories(astrea-app-icon-qml-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(astrea-app-icon-qml-test PRIVATE astrea-shared-core astrea-shared-coreplugin Qt6::Test)
        target_compile_definitions(astrea-app-icon-qml-test PRIVATE
            ASTREA_SHARED_ICON_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/AstreaAppIcon.qml"
            ASTREA_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}")
        astrea_shared_enable_sanitizers(astrea-app-icon-qml-test)
        add_test(NAME astrea-app-icon-qml-test COMMAND astrea-app-icon-qml-test)
        set_tests_properties(astrea-app-icon-qml-test PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}")

        astrea_shared_add_theme_tokens_test()
        astrea_shared_add_theme_components_test()

        add_test(NAME astrea-sdk-install-consumer-test
            COMMAND ${CMAKE_COMMAND}
                "-DASTREA_SDK_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
                "-DASTREA_SDK_BUILD_DIR=${CMAKE_BINARY_DIR}"
                "-DASTREA_SDK_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/sdk-install-prefix"
                "-DASTREA_SDK_RELOCATED_PREFIX=${CMAKE_BINARY_DIR}/sdk-relocated-prefix"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/RunSDKConsumerTest.cmake")

        add_test(NAME astrea-sdk-only-configure-test
            COMMAND ${CMAKE_COMMAND}
                "-DASTREA_SDK_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
                "-DASTREA_SDK_PARENT_BINARY_DIR=${CMAKE_BINARY_DIR}"
                "-DASTREA_SDK_PROBE_DIR=${CMAKE_BINARY_DIR}/sdk-only-configure-probe"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/RunSDKOnlyConfigureTest.cmake")
    endif()
    return()
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus ShaderTools)
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/AstreaCxxQtBackend.cmake")
astrea_add_cxx_qt_crate(
    NAME ASTREA_SYSTEM_BACKEND
    MANIFEST_PATH "${CMAKE_CURRENT_SOURCE_DIR}/backend/Cargo.toml"
    EXPORT_DIR "${CMAKE_CURRENT_BINARY_DIR}/cxxqt"
    CRATE_NAME astrea_system_backend
    QMAKE_VARIABLE ASTREA_SYSTEM_QMAKE
    QT_MODULES Qt6::Core Qt6::Gui
    CXXQT_HEADERS src/bluetooth/bridge.cxxqt.h src/statusnotifier.cxxqt.h src/statusnotifier_icon_store.cxxqt.h src/statusnotifier_watcher.cxxqt.h src/statusnotifier/menu_controller.cxxqt.h src/statusnotifier_types.cxx.h
)
if(NOT TARGET PkgConfig::ASTREA_PIPEWIRE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(ASTREA_PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
endif()

if(NOT DEFINED ASTREA_WAYLAND_EFFECTS_AVAILABLE)
    if(NOT TARGET PkgConfig::ASTREA_WAYLAND_CLIENT)
        pkg_check_modules(ASTREA_WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
    endif()
    find_program(ASTREA_WAYLAND_SCANNER wayland-scanner)
    set(ASTREA_WAYLAND_EFFECTS_AVAILABLE OFF)
    if(ASTREA_WAYLAND_CLIENT_FOUND AND ASTREA_WAYLAND_SCANNER)
        set(ASTREA_WAYLAND_EFFECTS_AVAILABLE ON)
    endif()
endif()

if(ASTREA_WAYLAND_EFFECTS_AVAILABLE AND NOT CMAKE_C_COMPILER_LOADED)
    enable_language(C)
endif()

include(cmake/Core.cmake)
include(cmake/AppTiles.cmake)

add_library(astrea-shared-appidentity STATIC
    apps/appidentity/AppIdentityResolver.cpp
    apps/appidentity/AppIdentityResolver.hpp
    apps/appidentity/ExecutableIconCache.cpp
    apps/appidentity/ExecutableIconCache.hpp
    apps/appidentity/IdentityCache.hpp
    apps/appidentity/ProcessInspector.cpp
    apps/appidentity/ProcessInspector.hpp
    apps/appidentity/SteamMetadataIndex.cpp
    apps/appidentity/SteamMetadataIndex.hpp
    apps/appidentity/WineExecutableResolver.cpp
    apps/appidentity/WineExecutableResolver.hpp
    apps/ApplicationIdentity.hpp
)

target_include_directories(astrea-shared-appidentity PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(astrea-shared-appidentity PUBLIC
    astrea-shared-core
    Qt6::Core
    Qt6::Gui
)

if(NOT MSVC)
    target_compile_options(astrea-shared-appidentity PRIVATE -Wall -Wextra -Wpedantic)
endif()

astrea_shared_enable_sanitizers(astrea-shared-appidentity)

add_library(astrea-shared-dock STATIC
    dock/DockConfig.cpp
    dock/DockConfig.hpp
    dock/DockConfigStore.cpp
    dock/DockConfigStore.hpp
)
target_include_directories(astrea-shared-dock PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(astrea-shared-dock PUBLIC Qt6::Core)
if(NOT MSVC)
    target_compile_options(astrea-shared-dock PRIVATE -Wall -Wextra -Wpedantic)
endif()
astrea_shared_enable_sanitizers(astrea-shared-dock)

add_library(astrea-shared-spatial-audio STATIC
    system/audio/spatial/PipeWireSpatialHost.cpp
    system/audio/spatial/PipeWireSpatialHost.hpp
    system/audio/spatial/PipeWireSpatialHostSupport.cpp
    system/audio/spatial/PipeWireSpatialHostSupport.hpp
    system/audio/spatial/SpatialAudioBlockBridge.cpp
    system/audio/spatial/SpatialAudioBlockBridge.hpp
    system/audio/spatial/SpatialAudioCAPI.h
    system/audio/spatial/SpatialAudioEngine.cpp
    system/audio/spatial/SpatialAudioEngine.hpp
)
add_dependencies(astrea-shared-spatial-audio astrea_system_backend_cxxqt_headers)
target_include_directories(astrea-shared-spatial-audio PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(astrea-shared-spatial-audio PUBLIC
    astrea_system_backend
    PkgConfig::ASTREA_PIPEWIRE
    Qt6::Core
)
if(NOT MSVC)
    target_compile_options(astrea-shared-spatial-audio PRIVATE -Wall -Wextra -Wpedantic)
endif()
astrea_shared_enable_sanitizers(astrea-shared-spatial-audio)

# Keep Rust callbacks out of the optional StatusNotifier service archive: all
# aggregate-backend consumers need them, regardless of static archive order.
add_library(astrea-system-backend-qt-bridge OBJECT
    statusnotifier/StatusNotifierRustBridge.cpp
)
add_dependencies(astrea-system-backend-qt-bridge astrea_system_backend_cxxqt_headers)
target_include_directories(astrea-system-backend-qt-bridge PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/cxxqt/crates/astrea_system_backend/include"
)
target_link_libraries(astrea-system-backend-qt-bridge PRIVATE Qt6::Core Qt6::Gui)
astrea_shared_enable_sanitizers(astrea-system-backend-qt-bridge)
target_sources(astrea_system_backend INTERFACE
    $<TARGET_OBJECTS:astrea-system-backend-qt-bridge>
)
target_link_libraries(astrea_system_backend INTERFACE astrea-shared-core)

add_library(astrea-shared-statusnotifier STATIC
    statusnotifier/StatusNotifierTypes.hpp
    statusnotifier/StatusNotifierIconStore.hpp
    statusnotifier/StatusNotifierIconProvider.cpp
    statusnotifier/StatusNotifierIconProvider.hpp
    statusnotifier/StatusNotifierItemModel.hpp
    statusnotifier/StatusNotifierWatcherBridge.hpp
    statusnotifier/StatusNotifierService.cpp
    statusnotifier/StatusNotifierService.hpp
)

add_dependencies(astrea-shared-statusnotifier astrea_system_backend_cxxqt_headers)

target_include_directories(astrea-shared-statusnotifier PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(astrea-shared-statusnotifier PUBLIC
    astrea-shared-core
    astrea_system_backend
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::DBus
)

if(NOT MSVC)
    target_compile_options(astrea-shared-statusnotifier PRIVATE -Wall -Wextra -Wpedantic)
endif()

astrea_shared_enable_sanitizers(astrea-shared-statusnotifier)

add_library(astrea-shared-system-qt STATIC
    system/SystemServiceState.cpp
    system/audio/AudioOutputModel.cpp
    system/audio/AudioOutputModel.hpp
    system/audio/AudioBackend.hpp
    system/audio/AudioService.cpp
    system/audio/AudioService.hpp
    system/audio/PipeWireAudioState.cpp
    system/audio/PipeWireAudioState.hpp
    system/audio/PipeWireAudioBackend.cpp
    system/audio/PipeWireAudioBackend.hpp
    system/network/WifiNetworkModel.cpp
    system/network/WifiNetworkModel.hpp
    system/network/NetworkBackend.hpp
    system/network/NetworkDns.cpp
    system/network/NetworkDns.hpp
    system/network/NetworkService.cpp
    system/network/NetworkService.hpp
    system/network/NetworkManagerState.cpp
    system/network/NetworkManagerState.hpp
    system/network/NetworkManagerBackend.cpp
    system/network/NetworkManagerBackend.hpp
    system/bluetooth/BluetoothDeviceModel.cpp
    system/bluetooth/BluetoothDeviceModel.hpp
    system/bluetooth/BluetoothBackend.hpp
    system/bluetooth/BluetoothService.cpp
    system/bluetooth/BluetoothService.hpp
    system/bluetooth/RustBluetoothBackend.cpp
    system/bluetooth/RustBluetoothBackend.hpp
    system/ui/TopbarPreferences.cpp
)
add_dependencies(astrea-shared-system-qt astrea_system_backend_cxxqt_headers)

target_include_directories(astrea-shared-system-qt PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_include_directories(astrea-shared-system-qt PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/system"
    "${CMAKE_CURRENT_SOURCE_DIR}/system/ui"
    "${CMAKE_CURRENT_BINARY_DIR}/cxxqt/crates/astrea_system_backend/include"
)

target_link_libraries(astrea-shared-system-qt PUBLIC
    Qt6::Core
    Qt6::Qml
    Qt6::DBus
    PkgConfig::ASTREA_PIPEWIRE
)

if(NOT MSVC)
    target_compile_options(astrea-shared-system-qt PRIVATE -Wall -Wextra -Wpedantic)
endif()

astrea_shared_enable_sanitizers(astrea-shared-system-qt)

qt_add_qml_module(astrea-shared-system-qt
    URI Astrea.System
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Astrea/System"
    SOURCES
        system/SystemServiceState.hpp
        system/ui/TopbarPreferences.hpp
)

# Shell consumers use the standalone shared provider. Settings links its own
# CXX-Qt aggregate, which depends on astrea_system_backend through Cargo.
add_library(astrea-shared-system INTERFACE)
target_link_libraries(astrea-shared-system INTERFACE
    astrea-shared-system-qt
    astrea-shared-spatial-audio
    astrea_system_backend
)

add_library(astrea-shared-layer-shell STATIC
    platform/wayland/LayerShellHelper.cpp
    platform/wayland/LayerShellHelper.hpp
    platform/wayland/HiddenSurfaceRelease.cpp
    platform/wayland/HiddenSurfaceRelease.hpp
    platform/wayland/TransientQmlWindowSlot.cpp
    platform/wayland/TransientQmlWindowSlot.hpp
)

target_include_directories(astrea-shared-layer-shell PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(NOT MSVC)
    target_compile_options(astrea-shared-layer-shell PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(astrea-shared-layer-shell PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
)

if(ASTREA_ENABLE_LAYER_SHELL)
    if(NOT TARGET LayerShellQt::Interface)
        message(FATAL_ERROR
            "astrea-shared-layer-shell requires LayerShellQt::Interface when "
            "ASTREA_ENABLE_LAYER_SHELL=ON")
    endif()
    if(NOT TARGET PkgConfig::ASTREA_WAYLAND_CLIENT)
        message(FATAL_ERROR
            "astrea-shared-layer-shell requires the wayland-client development target when "
            "ASTREA_ENABLE_LAYER_SHELL=ON; install Wayland client development files or use "
            "-DASTREA_ENABLE_LAYER_SHELL=OFF for non-production/test builds")
    endif()
    target_link_libraries(astrea-shared-layer-shell PUBLIC
        LayerShellQt::Interface
        PkgConfig::ASTREA_WAYLAND_CLIENT
    )
    target_compile_definitions(astrea-shared-layer-shell PUBLIC ASTREA_HAVE_LAYER_SHELL_QT=1)
    if(ASTREA_LAYER_SHELL_HAS_SET_SCREEN)
        target_compile_definitions(astrea-shared-layer-shell PUBLIC
            ASTREA_LAYER_SHELL_HAS_SET_SCREEN=1)
    else()
        target_compile_definitions(astrea-shared-layer-shell PUBLIC
            ASTREA_LAYER_SHELL_HAS_SET_SCREEN=0)
    endif()
    if(ASTREA_LAYER_SHELL_HAS_ACTIVATE_ON_SHOW)
        target_compile_definitions(astrea-shared-layer-shell PUBLIC
            ASTREA_LAYER_SHELL_HAS_ACTIVATE_ON_SHOW=1)
    else()
        target_compile_definitions(astrea-shared-layer-shell PUBLIC
            ASTREA_LAYER_SHELL_HAS_ACTIVATE_ON_SHOW=0)
    endif()
else()
    target_compile_definitions(astrea-shared-layer-shell PUBLIC ASTREA_HAVE_LAYER_SHELL_QT=0)
    target_compile_definitions(astrea-shared-layer-shell PUBLIC
        ASTREA_LAYER_SHELL_HAS_ACTIVATE_ON_SHOW=0)
    target_compile_definitions(astrea-shared-layer-shell PUBLIC
        ASTREA_LAYER_SHELL_HAS_SET_SCREEN=0)
endif()

astrea_shared_enable_sanitizers(astrea-shared-layer-shell)

add_library(astrea-shared-shell-auth STATIC
    platform/typhon/TyphonShellAuthenticator.cpp
    platform/typhon/TyphonShellAuthenticator.hpp
)
target_include_directories(astrea-shared-shell-auth PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(astrea-shared-shell-auth PUBLIC Qt6::Core Qt6::Gui)
if(NOT MSVC)
    target_compile_options(astrea-shared-shell-auth PRIVATE -Wall -Wextra -Wpedantic)
endif()
astrea_shared_enable_sanitizers(astrea-shared-shell-auth)

add_library(astrea-shared-wayland-effects STATIC
    platform/wayland/effects/AstreaAnalyticBackdropCoverage.hpp
    platform/wayland/effects/AstreaBackdropAnalyticCoverage.cpp
    platform/wayland/effects/AstreaBackdropAnalyticCoverage.hpp
    platform/wayland/effects/AstreaBackgroundEffectBinding.cpp
    platform/wayland/effects/AstreaBackgroundEffectBinding.hpp
    platform/wayland/effects/AstreaBackdropEffectRegions.cpp
    platform/wayland/effects/AstreaBackdropEffectRegions.hpp
    platform/wayland/effects/AstreaBackdropRegion.cpp
    platform/wayland/effects/AstreaBackdropRegion.hpp
    platform/wayland/effects/AstreaEffectChildWindow.cpp
    platform/wayland/effects/AstreaEffectChildWindow.hpp
    platform/wayland/effects/AstreaEffectSurfaceController.cpp
    platform/wayland/effects/AstreaEffectSurfaceController.hpp
    platform/wayland/effects/AstreaWaylandEffects.cpp
    platform/wayland/effects/AstreaWaylandEffects.hpp
    platform/wayland/effects/QtWaylandWindow.cpp
    platform/wayland/effects/QtWaylandWindow.hpp
    platform/wayland/effects/RoundedEffectRegion.cpp
    platform/wayland/effects/RoundedEffectRegion.hpp
)

target_include_directories(astrea-shared-wayland-effects PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_include_directories(astrea-shared-wayland-effects PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/platform/wayland/effects"
)
target_link_libraries(astrea-shared-wayland-effects PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
)
if(NOT MSVC)
    target_compile_options(astrea-shared-wayland-effects PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(ASTREA_WAYLAND_EFFECTS_AVAILABLE)
    get_target_property(ASTREA_QT_GUI_INCLUDE_DIRS Qt6::Gui INTERFACE_INCLUDE_DIRECTORIES)
    find_path(ASTREA_QT_GUI_QPA_INCLUDE_DIR
        qpa/qplatformnativeinterface.h
        PATHS ${Qt6Gui_INCLUDE_DIRS} ${ASTREA_QT_GUI_INCLUDE_DIRS}
        PATH_SUFFIXES "${Qt6Gui_VERSION}/QtGui"
    )
    unset(ASTREA_QT_GUI_INCLUDE_DIRS)
    if(NOT ASTREA_QT_GUI_QPA_INCLUDE_DIR)
        message(FATAL_ERROR
            "Public Wayland effects require Qt's platform native window-resource interface")
    endif()
    target_include_directories(astrea-shared-wayland-effects PRIVATE
        "${ASTREA_QT_GUI_QPA_INCLUDE_DIR}"
    )
    set(ASTREA_EFFECTS_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/wayland/protocols/ext-background-effect-v1.xml")
    set(ASTREA_EFFECTS_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/effects")
    set(ASTREA_EFFECTS_GENERATED_HEADER
        "${ASTREA_EFFECTS_GENERATED_DIR}/ext-background-effect-v1-client-protocol.h")
    set(ASTREA_EFFECTS_GENERATED_SOURCE
        "${ASTREA_EFFECTS_GENERATED_DIR}/ext-background-effect-v1-protocol.c")
    add_custom_command(
        OUTPUT "${ASTREA_EFFECTS_GENERATED_HEADER}" "${ASTREA_EFFECTS_GENERATED_SOURCE}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${ASTREA_EFFECTS_GENERATED_DIR}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_EFFECTS_PROTOCOL_XML}" "${ASTREA_EFFECTS_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_EFFECTS_PROTOCOL_XML}" "${ASTREA_EFFECTS_GENERATED_SOURCE}"
        DEPENDS "${ASTREA_EFFECTS_PROTOCOL_XML}"
        VERBATIM
    )
    set_source_files_properties("${ASTREA_EFFECTS_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    target_sources(astrea-shared-wayland-effects PRIVATE
        "${ASTREA_EFFECTS_GENERATED_HEADER}"
        "${ASTREA_EFFECTS_GENERATED_SOURCE}"
    )
    target_include_directories(astrea-shared-wayland-effects PRIVATE
        "${ASTREA_EFFECTS_GENERATED_DIR}"
    )
    target_link_libraries(astrea-shared-wayland-effects PRIVATE PkgConfig::ASTREA_WAYLAND_CLIENT)
    target_compile_definitions(astrea-shared-wayland-effects PUBLIC ASTREA_HAVE_WAYLAND_EFFECTS=1)
else()
    target_compile_definitions(astrea-shared-wayland-effects PUBLIC ASTREA_HAVE_WAYLAND_EFFECTS=0)
endif()

if(ASTREA_WAYLAND_EFFECTS_AVAILABLE AND ASTREA_TYPHON_WAYLAND_AVAILABLE)
    set(ASTREA_COVERAGE_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-background-effect-coverage-v1.xml")
    set(ASTREA_COVERAGE_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/effects")
    set(ASTREA_COVERAGE_GENERATED_HEADER
        "${ASTREA_COVERAGE_GENERATED_DIR}/astrea-background-effect-coverage-v1-client-protocol.h")
    set(ASTREA_COVERAGE_GENERATED_SOURCE
        "${ASTREA_COVERAGE_GENERATED_DIR}/astrea-background-effect-coverage-v1-protocol.c")
    add_custom_command(
        OUTPUT "${ASTREA_COVERAGE_GENERATED_HEADER}" "${ASTREA_COVERAGE_GENERATED_SOURCE}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${ASTREA_COVERAGE_GENERATED_DIR}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_COVERAGE_PROTOCOL_XML}" "${ASTREA_COVERAGE_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_COVERAGE_PROTOCOL_XML}" "${ASTREA_COVERAGE_GENERATED_SOURCE}"
        DEPENDS "${ASTREA_COVERAGE_PROTOCOL_XML}"
        VERBATIM
    )
    set_source_files_properties("${ASTREA_COVERAGE_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    target_sources(astrea-shared-wayland-effects PRIVATE
        "${ASTREA_COVERAGE_GENERATED_HEADER}"
        "${ASTREA_COVERAGE_GENERATED_SOURCE}"
    )
    target_include_directories(astrea-shared-wayland-effects PRIVATE
        "${ASTREA_COVERAGE_GENERATED_DIR}"
    )
    target_link_libraries(astrea-shared-wayland-effects PRIVATE
        astrea-shared-shell-auth PkgConfig::ASTREA_WAYLAND_CLIENT
    )
    target_compile_definitions(astrea-shared-wayland-effects PUBLIC
        ASTREA_HAVE_ANALYTIC_COVERAGE=1
    )
else()
    target_compile_definitions(astrea-shared-wayland-effects PUBLIC
        ASTREA_HAVE_ANALYTIC_COVERAGE=0
    )
endif()

qt_add_qml_module(astrea-shared-wayland-effects
    URI Astrea.Effects
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Astrea/Effects"
    SOURCES
        platform/wayland/effects/AstreaBackdropAnalyticCoverage.hpp
        platform/wayland/effects/AstreaBackdropEffectRegions.hpp
        platform/wayland/effects/AstreaBackdropRegion.hpp
        platform/wayland/effects/AstreaEffectChildWindow.hpp
    QML_FILES
        qml/effects/BackdropEffectSurface.qml
        qml/effects/GlassLayer.qml
)

astrea_shared_enable_sanitizers(astrea-shared-wayland-effects)

add_library(astrea-shared-typhon STATIC
    platform/typhon/TyphonProtocolAdapter.cpp
    platform/typhon/TyphonProtocolAdapter.hpp
    platform/typhon/TyphonWindowIcon.hpp
    platform/typhon/TyphonProtocolTypes.hpp
    platform/typhon/TyphonActionState.cpp
    platform/typhon/TyphonActionState.hpp
    platform/typhon/TyphonSharedConnection.cpp
    platform/typhon/TyphonSharedConnection.hpp
    platform/typhon/TyphonWorkspaceState.cpp
    platform/typhon/TyphonWorkspaceState.hpp
    platform/typhon/TyphonWorkspaceClient.cpp
    platform/typhon/TyphonWorkspaceClient.hpp
    platform/typhon/TyphonWaylandDisplay.cpp
    platform/typhon/TyphonWaylandDisplay.hpp
    platform/typhon/TyphonShortcutClient.cpp
    platform/typhon/TyphonShortcutClient.hpp
    platform/typhon/TyphonScreenCaptureClient.cpp
    platform/typhon/TyphonScreenCaptureClient.hpp
    platform/typhon/TyphonToplevelConnection.cpp
    platform/typhon/TyphonToplevelConnection.hpp
    platform/typhon/TyphonToplevelModel.cpp
    platform/typhon/TyphonToplevelModel.hpp
)

target_include_directories(astrea-shared-typhon PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(NOT MSVC)
    target_compile_options(astrea-shared-typhon PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(astrea-shared-typhon PUBLIC
    Qt6::Core Qt6::Gui astrea-shared-shell-auth
)
if(ASTREA_TYPHON_WAYLAND_AVAILABLE)
    set(ASTREA_TYPHON_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-toplevel-management-v1.xml")
    set(ASTREA_TYPHON_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/typhon")
    set(ASTREA_TYPHON_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-toplevel-management-v1-client-protocol.h")
    set(ASTREA_TYPHON_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-toplevel-management-v1-client-protocol.c")
    set(ASTREA_TYPHON_SERVER_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-toplevel-management-v1-server-protocol.h")
    set(ASTREA_TYPHON_SERVER_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-toplevel-management-v1-server-protocol.c")
    set(ASTREA_SHORTCUT_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-shortcuts-v1.xml")
    set(ASTREA_SHORTCUT_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shortcuts-v1-client-protocol.h")
    set(ASTREA_SHORTCUT_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shortcuts-v1-client-protocol.c")
    set(ASTREA_SHORTCUT_SERVER_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shortcuts-v1-server-protocol.h")
    set(ASTREA_SHORTCUT_SERVER_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shortcuts-v1-server-protocol.c")
    set(ASTREA_SHELL_AUTH_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-shell-auth-v1.xml")
    set(ASTREA_SHELL_AUTH_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shell-auth-v1-client-protocol.h")
    set(ASTREA_SHELL_AUTH_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shell-auth-v1-client-protocol.c")
    set(ASTREA_SHELL_AUTH_SERVER_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shell-auth-v1-server-protocol.h")
    set(ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-shell-auth-v1-server-protocol.c")
    set(ASTREA_SCREEN_CAPTURE_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-screen-capture-v1.xml")
    set(ASTREA_SCREEN_CAPTURE_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-screen-capture-v1-client-protocol.h")
    set(ASTREA_SCREEN_CAPTURE_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-screen-capture-v1-client-protocol.c")
    set(ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-screen-capture-v1-server-protocol.h")
    set(ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-screen-capture-v1-server-protocol.c")
    set(ASTREA_EXT_WORKSPACE_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/ext-workspace-v1.xml")
    set(ASTREA_EXT_WORKSPACE_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/ext-workspace-v1-client-protocol.h")
    set(ASTREA_EXT_WORKSPACE_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/ext-workspace-v1-protocol.c")
    add_custom_command(
        OUTPUT "${ASTREA_TYPHON_GENERATED_HEADER}" "${ASTREA_TYPHON_GENERATED_SOURCE}"
               "${ASTREA_TYPHON_SERVER_GENERATED_HEADER}" "${ASTREA_TYPHON_SERVER_GENERATED_SOURCE}"
               "${ASTREA_SHORTCUT_GENERATED_HEADER}" "${ASTREA_SHORTCUT_GENERATED_SOURCE}"
               "${ASTREA_SHORTCUT_SERVER_GENERATED_HEADER}" "${ASTREA_SHORTCUT_SERVER_GENERATED_SOURCE}"
               "${ASTREA_SHELL_AUTH_GENERATED_HEADER}" "${ASTREA_SHELL_AUTH_GENERATED_SOURCE}"
               "${ASTREA_SHELL_AUTH_SERVER_GENERATED_HEADER}" "${ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE}"
               "${ASTREA_SCREEN_CAPTURE_GENERATED_HEADER}" "${ASTREA_SCREEN_CAPTURE_GENERATED_SOURCE}"
               "${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_HEADER}" "${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_SOURCE}"
               "${ASTREA_EXT_WORKSPACE_GENERATED_HEADER}" "${ASTREA_EXT_WORKSPACE_GENERATED_SOURCE}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${ASTREA_TYPHON_GENERATED_DIR}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_TYPHON_PROTOCOL_XML}" "${ASTREA_TYPHON_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_TYPHON_PROTOCOL_XML}" "${ASTREA_TYPHON_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                "${ASTREA_TYPHON_PROTOCOL_XML}" "${ASTREA_TYPHON_SERVER_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_TYPHON_PROTOCOL_XML}" "${ASTREA_TYPHON_SERVER_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_SHORTCUT_PROTOCOL_XML}" "${ASTREA_SHORTCUT_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_SHORTCUT_PROTOCOL_XML}" "${ASTREA_SHORTCUT_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                "${ASTREA_SHORTCUT_PROTOCOL_XML}" "${ASTREA_SHORTCUT_SERVER_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_SHORTCUT_PROTOCOL_XML}" "${ASTREA_SHORTCUT_SERVER_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_SHELL_AUTH_PROTOCOL_XML}" "${ASTREA_SHELL_AUTH_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_SHELL_AUTH_PROTOCOL_XML}" "${ASTREA_SHELL_AUTH_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                "${ASTREA_SHELL_AUTH_PROTOCOL_XML}" "${ASTREA_SHELL_AUTH_SERVER_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_SHELL_AUTH_PROTOCOL_XML}" "${ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_SCREEN_CAPTURE_PROTOCOL_XML}" "${ASTREA_SCREEN_CAPTURE_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_SCREEN_CAPTURE_PROTOCOL_XML}" "${ASTREA_SCREEN_CAPTURE_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                "${ASTREA_SCREEN_CAPTURE_PROTOCOL_XML}" "${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_SCREEN_CAPTURE_PROTOCOL_XML}" "${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_SOURCE}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_EXT_WORKSPACE_PROTOCOL_XML}" "${ASTREA_EXT_WORKSPACE_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_EXT_WORKSPACE_PROTOCOL_XML}" "${ASTREA_EXT_WORKSPACE_GENERATED_SOURCE}"
        DEPENDS "${ASTREA_TYPHON_PROTOCOL_XML}" "${ASTREA_SHORTCUT_PROTOCOL_XML}"
                "${ASTREA_SHELL_AUTH_PROTOCOL_XML}" "${ASTREA_SCREEN_CAPTURE_PROTOCOL_XML}"
                "${ASTREA_EXT_WORKSPACE_PROTOCOL_XML}"
        VERBATIM
    )
    set_source_files_properties("${ASTREA_TYPHON_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_TYPHON_SERVER_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_SHORTCUT_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_SHORTCUT_SERVER_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_SHELL_AUTH_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_SCREEN_CAPTURE_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    set_source_files_properties("${ASTREA_EXT_WORKSPACE_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
    target_sources(astrea-shared-typhon PRIVATE
        "${ASTREA_TYPHON_GENERATED_HEADER}"
        "${ASTREA_TYPHON_GENERATED_SOURCE}"
        "${ASTREA_SHORTCUT_GENERATED_HEADER}"
        "${ASTREA_SHORTCUT_GENERATED_SOURCE}"
        "${ASTREA_SHELL_AUTH_SERVER_GENERATED_HEADER}"
        "${ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE}"
        "${ASTREA_SCREEN_CAPTURE_GENERATED_HEADER}"
        "${ASTREA_SCREEN_CAPTURE_GENERATED_SOURCE}"
        "${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_HEADER}"
        "${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_SOURCE}"
        "${ASTREA_EXT_WORKSPACE_GENERATED_HEADER}"
        "${ASTREA_EXT_WORKSPACE_GENERATED_SOURCE}"
    )
    target_sources(astrea-shared-shell-auth PRIVATE
        "${ASTREA_SHELL_AUTH_GENERATED_HEADER}"
        "${ASTREA_SHELL_AUTH_GENERATED_SOURCE}"
    )
    target_include_directories(astrea-shared-typhon PRIVATE "${ASTREA_TYPHON_GENERATED_DIR}")
    target_include_directories(astrea-shared-shell-auth PRIVATE
        "${ASTREA_TYPHON_GENERATED_DIR}"
    )
    target_link_libraries(astrea-shared-typhon PRIVATE PkgConfig::ASTREA_WAYLAND_CLIENT)
    target_link_libraries(astrea-shared-shell-auth PRIVATE PkgConfig::ASTREA_WAYLAND_CLIENT)
    target_compile_definitions(astrea-shared-typhon PUBLIC ASTREA_HAVE_TYPHON_WAYLAND=1)
    target_compile_definitions(astrea-shared-typhon PUBLIC ASTREA_HAVE_TYPHON_PROTOCOL=1)
    target_compile_definitions(astrea-shared-shell-auth PUBLIC ASTREA_HAVE_TYPHON_PROTOCOL=1)
else()
    target_compile_definitions(astrea-shared-typhon PUBLIC ASTREA_HAVE_TYPHON_WAYLAND=0)
    target_compile_definitions(astrea-shared-typhon PUBLIC ASTREA_HAVE_TYPHON_PROTOCOL=0)
    target_compile_definitions(astrea-shared-shell-auth PUBLIC ASTREA_HAVE_TYPHON_PROTOCOL=0)
endif()

astrea_shared_enable_sanitizers(astrea-shared-typhon)

option(ASTREA_SHARED_BUILD_TESTS "Build shared foundation tests" ON)
if(BUILD_TESTING AND ASTREA_SHARED_BUILD_TESTS AND ASTREA_BUILD_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    astrea_shared_add_theme_tokens_test()
    astrea_shared_add_theme_components_test()

    add_executable(dock-config-contract-test
        tests/DockConfigTest.cpp
    )
    target_include_directories(dock-config-contract-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(dock-config-contract-test PRIVATE
        astrea-shared-dock Qt6::Core Qt6::Test
    )
    add_test(NAME dock-config-contract-test COMMAND dock-config-contract-test)

    add_executable(typhon-shortcut-protocol-contract-test
        tests/TyphonShortcutProtocolContractTest.cpp
    )
    target_include_directories(typhon-shortcut-protocol-contract-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_compile_definitions(typhon-shortcut-protocol-contract-test PRIVATE
        ASTREA_SHORTCUT_PROTOCOL_SOURCE_FILE="${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-shortcuts-v1.xml"
    )
    target_link_libraries(typhon-shortcut-protocol-contract-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME typhon-shortcut-protocol-contract-test COMMAND typhon-shortcut-protocol-contract-test)

    add_executable(typhon-window-icon-test tests/TyphonWindowIconTest.cpp)
    target_include_directories(typhon-window-icon-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(typhon-window-icon-test PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME typhon-window-icon-test COMMAND typhon-window-icon-test)

    add_executable(typhon-toplevel-protocol-contract-test
        tests/TyphonToplevelProtocolContractTest.cpp
    )
    target_include_directories(typhon-toplevel-protocol-contract-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_compile_definitions(typhon-toplevel-protocol-contract-test PRIVATE
        ASTREA_TOPLEVEL_PROTOCOL_SOURCE_FILE="${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-toplevel-management-v1.xml"
    )
    target_link_libraries(typhon-toplevel-protocol-contract-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME typhon-toplevel-protocol-contract-test COMMAND typhon-toplevel-protocol-contract-test)

    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME astrea-screen-capture-protocol-consistency-test
        COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_astrea_screen_capture_protocol.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-screen-capture-v1.xml"
            "${CMAKE_CURRENT_SOURCE_DIR}/../../Typhon/protocols/astrea-screen-capture-v1.xml")

    add_executable(desktop-entry-catalog-test
        tests/DesktopEntryCatalogTest.cpp
        apps/DesktopEntryCatalog.cpp
    )
    target_include_directories(desktop-entry-catalog-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(desktop-entry-catalog-test PRIVATE astrea-shared-core Qt6::Test)
    astrea_shared_enable_sanitizers(desktop-entry-catalog-test)
    add_test(NAME desktop-entry-catalog-test COMMAND desktop-entry-catalog-test)

    add_executable(astrea-icon-provider-test
        tests/AstreaIconProviderTest.cpp
    )
    target_include_directories(astrea-icon-provider-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(astrea-icon-provider-test PRIVATE
        astrea-shared-core
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(astrea-icon-provider-test)
    add_test(NAME astrea-icon-provider-test COMMAND astrea-icon-provider-test)

    add_executable(astrea-app-tiles-provider-test tests/AppTilesProviderTest.cpp)
    target_include_directories(astrea-app-tiles-provider-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(astrea-app-tiles-provider-test PRIVATE astrea-shared-app-tiles Qt6::Test)
    astrea_shared_enable_sanitizers(astrea-app-tiles-provider-test)
    add_test(NAME astrea-app-tiles-provider-test COMMAND astrea-app-tiles-provider-test)
    set_tests_properties(astrea-app-tiles-provider-test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_test(NAME astrea-app-tiles-rust-test
        COMMAND ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${CMAKE_BINARY_DIR}/cargo-target
                ${CARGO_EXECUTABLE} test --release --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/tiles/Cargo.toml")

    add_executable(astrea-app-icon-qml-test
        tests/AstreaAppIconQmlTest.cpp
    )
    target_include_directories(astrea-app-icon-qml-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(astrea-app-icon-qml-test PRIVATE
        astrea-shared-core
        astrea-shared-coreplugin
        Qt6::Test
    )
    target_compile_definitions(astrea-app-icon-qml-test PRIVATE
        ASTREA_SHARED_ICON_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/AstreaAppIcon.qml"
        ASTREA_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}"
    )
    astrea_shared_enable_sanitizers(astrea-app-icon-qml-test)
    add_test(NAME astrea-app-icon-qml-test COMMAND astrea-app-icon-qml-test)
    set_tests_properties(astrea-app-icon-qml-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}"
    )

    add_test(NAME astrea-sdk-install-consumer-test
        COMMAND ${CMAKE_COMMAND}
            "-DASTREA_SDK_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
            "-DASTREA_SDK_BUILD_DIR=${CMAKE_BINARY_DIR}"
            "-DASTREA_SDK_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/sdk-install-prefix"
            "-DASTREA_SDK_RELOCATED_PREFIX=${CMAKE_BINARY_DIR}/sdk-relocated-prefix"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/RunSDKConsumerTest.cmake"
    )

    add_executable(system-services-test
        system/tests/SystemServicesTest.cpp
    )
    target_include_directories(system-services-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(system-services-test PRIVATE
        astrea-shared-system
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(system-services-test)
    add_test(NAME system-services-test COMMAND system-services-test)

    add_executable(network-dns-test
        system/tests/NetworkDnsTest.cpp
    )
    target_include_directories(network-dns-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(network-dns-test PRIVATE
        astrea-shared-system
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(network-dns-test)
    add_test(NAME network-dns-test COMMAND network-dns-test)

    add_executable(spatial-audio-pipewire-host-test
        system/tests/PipeWireSpatialHostTest.cpp
    )
    target_include_directories(spatial-audio-pipewire-host-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(spatial-audio-pipewire-host-test PRIVATE
        astrea-shared-spatial-audio
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(spatial-audio-pipewire-host-test)
    add_test(NAME spatial-audio-pipewire-host-test COMMAND spatial-audio-pipewire-host-test)

    add_executable(spatial-audio-engine-test
        system/tests/SpatialAudioEngineTest.cpp
    )
    target_include_directories(spatial-audio-engine-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(spatial-audio-engine-test PRIVATE
        astrea-shared-spatial-audio
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(spatial-audio-engine-test)
    add_test(NAME spatial-audio-engine-test COMMAND spatial-audio-engine-test)

    add_executable(statusnotifier-test
        tests/StatusNotifierTest.cpp
    )
    target_include_directories(statusnotifier-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(statusnotifier-test PRIVATE
        astrea-shared-statusnotifier
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(statusnotifier-test)
    add_test(NAME statusnotifier-test COMMAND statusnotifier-test)

    add_executable(statusnotifier-dbus-fixture
        tests/StatusNotifierDBusFixture.cpp
    )
    target_include_directories(statusnotifier-dbus-fixture PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(statusnotifier-dbus-fixture PRIVATE
        astrea-shared-statusnotifier
        Qt6::Core
        Qt6::DBus
    )
    astrea_shared_enable_sanitizers(statusnotifier-dbus-fixture)

    add_executable(statusnotifier-dbus-integration-test
        tests/StatusNotifierIntegrationTest.cpp
    )
    target_include_directories(statusnotifier-dbus-integration-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(statusnotifier-dbus-integration-test PRIVATE
        astrea-shared-statusnotifier
        Qt6::Test
    )
    target_compile_definitions(statusnotifier-dbus-integration-test PRIVATE
        ASTREA_STATUSNOTIFIER_FIXTURE_PATH="${CMAKE_CURRENT_BINARY_DIR}/statusnotifier-dbus-fixture"
    )
    add_dependencies(statusnotifier-dbus-integration-test statusnotifier-dbus-fixture)
    astrea_shared_enable_sanitizers(statusnotifier-dbus-integration-test)
    find_program(ASTREA_DBUS_RUN_SESSION dbus-run-session)
    if(ASTREA_DBUS_RUN_SESSION)
        add_test(NAME statusnotifier-dbus-integration-test
            COMMAND "${ASTREA_DBUS_RUN_SESSION}" --
                    "$<TARGET_FILE:statusnotifier-dbus-integration-test>")
    endif()

    add_executable(layer-shell-helper-test
        tests/LayerShellHelperTest.cpp
    )
    target_include_directories(layer-shell-helper-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(layer-shell-helper-test PRIVATE
        astrea-shared-layer-shell
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(layer-shell-helper-test)
    add_test(NAME layer-shell-helper-test COMMAND layer-shell-helper-test)

    add_executable(transient-qml-window-slot-test
        tests/TransientQmlWindowSlotTest.cpp
    )
    target_include_directories(transient-qml-window-slot-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(transient-qml-window-slot-test PRIVATE
        astrea-shared-layer-shell
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(transient-qml-window-slot-test)
    add_test(NAME transient-qml-window-slot-test COMMAND transient-qml-window-slot-test)

    add_executable(hidden-surface-release-test
        tests/HiddenSurfaceReleaseTest.cpp
    )
    target_include_directories(hidden-surface-release-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(hidden-surface-release-test PRIVATE
        astrea-shared-layer-shell
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(hidden-surface-release-test)
    add_test(NAME hidden-surface-release-test COMMAND hidden-surface-release-test)
    set_tests_properties(hidden-surface-release-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(rounded-effect-region-test
        tests/RoundedEffectRegionTest.cpp
    )
    target_include_directories(rounded-effect-region-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(rounded-effect-region-test PRIVATE
        astrea-shared-wayland-effects
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(rounded-effect-region-test)
    add_test(NAME rounded-effect-region-test COMMAND rounded-effect-region-test)

    add_executable(wayland-effects-state-test
        tests/WaylandEffectsStateTest.cpp
    )
    target_include_directories(wayland-effects-state-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(wayland-effects-state-test PRIVATE
        astrea-shared-wayland-effects
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(wayland-effects-state-test)
    add_test(NAME wayland-effects-state-test COMMAND wayland-effects-state-test)

    add_executable(backdrop-effect-regions-test
        tests/BackdropEffectRegionsTest.cpp
    )
    target_include_directories(backdrop-effect-regions-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(backdrop-effect-regions-test PRIVATE
        astrea-shared-wayland-effects
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(backdrop-effect-regions-test)
    add_test(NAME backdrop-effect-regions-test COMMAND backdrop-effect-regions-test)

    if(ASTREA_TYPHON_WAYLAND_AVAILABLE AND ASTREA_WAYLAND_SERVER_FOUND)
        set(ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR
            "${CMAKE_CURRENT_BINARY_DIR}/generated/background-effect-coverage-test")
        set(ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER
            "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}/astrea-background-effect-coverage-v1-server-protocol.h")
        set(ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER
            "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}/ext-background-effect-v1-server-protocol.h")
        add_custom_command(
            OUTPUT "${ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER}"
                   "${ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}"
            COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                    "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-background-effect-coverage-v1.xml"
                    "${ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER}"
            COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                    "${CMAKE_CURRENT_SOURCE_DIR}/platform/wayland/protocols/ext-background-effect-v1.xml"
                    "${ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-background-effect-coverage-v1.xml"
                "${CMAKE_CURRENT_SOURCE_DIR}/platform/wayland/protocols/ext-background-effect-v1.xml"
            VERBATIM
        )
        add_executable(background-effect-coverage-protocol-integration-test
            tests/BackgroundEffectCoverageProtocolIntegrationTest.cpp
            "${ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER}"
            "${ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER}"
        )
        target_include_directories(background-effect-coverage-protocol-integration-test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}"
            "${ASTREA_TYPHON_GENERATED_DIR}"
            "${ASTREA_COVERAGE_GENERATED_DIR}"
        )
        target_link_libraries(background-effect-coverage-protocol-integration-test PRIVATE
            astrea-shared-wayland-effects
            astrea-shared-shell-auth
            PkgConfig::ASTREA_WAYLAND_CLIENT
            PkgConfig::ASTREA_WAYLAND_SERVER
            Qt6::Test
        )
        astrea_shared_enable_sanitizers(background-effect-coverage-protocol-integration-test)
        add_test(NAME background-effect-coverage-protocol-integration-test
                 COMMAND background-effect-coverage-protocol-integration-test)
    endif()

    function(add_typhon_shared_test TEST_NAME TEST_FILE)
        add_executable(${TEST_NAME}
            ${TEST_FILE}
        )
        target_include_directories(${TEST_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(${TEST_NAME} PRIVATE astrea-shared-typhon Qt6::Test)
        astrea_shared_enable_sanitizers(${TEST_NAME})
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    endfunction()

    add_typhon_shared_test(typhon-toplevel-model-test tests/TyphonToplevelModelTest.cpp)
    add_typhon_shared_test(typhon-protocol-client-test tests/TyphonProtocolClientTest.cpp)
    add_typhon_shared_test(typhon-action-state-test tests/TyphonActionStateTest.cpp)
    add_typhon_shared_test(typhon-shared-connection-test tests/TyphonSharedConnectionTest.cpp)
    add_typhon_shared_test(typhon-workspace-state-test tests/TyphonWorkspaceStateTest.cpp)

    if(ASTREA_TYPHON_WAYLAND_AVAILABLE AND ASTREA_WAYLAND_SERVER_FOUND)
        add_executable(typhon-protocol-integration-test
            tests/TyphonProtocolIntegrationTest.cpp
            "${ASTREA_TYPHON_SERVER_GENERATED_SOURCE}"
            "${ASTREA_SHORTCUT_SERVER_GENERATED_SOURCE}"
            "${ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE}"
        )
        target_include_directories(typhon-protocol-integration-test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${ASTREA_TYPHON_GENERATED_DIR}"
        )
        target_link_libraries(typhon-protocol-integration-test PRIVATE
            astrea-shared-typhon
            Qt6::Test
            PkgConfig::ASTREA_WAYLAND_SERVER
        )
        astrea_shared_enable_sanitizers(typhon-protocol-integration-test)
        add_test(NAME typhon-protocol-integration-test COMMAND typhon-protocol-integration-test)
    else()
        add_test(NAME typhon-protocol-integration-test
            COMMAND ${CMAKE_COMMAND} -E echo
                    "SKIPPED: Wayland client/server development files are unavailable")
        set_tests_properties(typhon-protocol-integration-test PROPERTIES
            SKIP_REGULAR_EXPRESSION "SKIPPED")
    endif()

    if(ASTREA_TYPHON_WAYLAND_AVAILABLE AND ASTREA_WAYLAND_SERVER_FOUND)
        add_executable(typhon-screen-capture-protocol-integration-test
            tests/TyphonScreenCaptureProtocolIntegrationTest.cpp
            "${ASTREA_SCREEN_CAPTURE_SERVER_GENERATED_SOURCE}"
            "${ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE}"
        )
        target_include_directories(typhon-screen-capture-protocol-integration-test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${ASTREA_TYPHON_GENERATED_DIR}"
        )
        target_link_libraries(typhon-screen-capture-protocol-integration-test PRIVATE
            astrea-shared-typhon
            Qt6::Test
            PkgConfig::ASTREA_WAYLAND_SERVER
        )
        astrea_shared_enable_sanitizers(typhon-screen-capture-protocol-integration-test)
        add_test(NAME typhon-screen-capture-protocol-integration-test
                 COMMAND typhon-screen-capture-protocol-integration-test)

        add_executable(typhon-shortcut-protocol-integration-test
            tests/TyphonShortcutProtocolIntegrationTest.cpp
            "${ASTREA_SHORTCUT_SERVER_GENERATED_SOURCE}"
            "${ASTREA_SHELL_AUTH_SERVER_GENERATED_SOURCE}"
        )
        target_include_directories(typhon-shortcut-protocol-integration-test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${ASTREA_TYPHON_GENERATED_DIR}"
        )
        target_link_libraries(typhon-shortcut-protocol-integration-test PRIVATE
            astrea-shared-typhon
            Qt6::Test
            PkgConfig::ASTREA_WAYLAND_SERVER
        )
        astrea_shared_enable_sanitizers(typhon-shortcut-protocol-integration-test)
        add_test(NAME typhon-shortcut-protocol-integration-test
                 COMMAND typhon-shortcut-protocol-integration-test)
    else()
        add_test(NAME typhon-shortcut-protocol-integration-test
            COMMAND ${CMAKE_COMMAND} -E echo
                    "SKIPPED: Wayland client/server development files are unavailable")
        set_tests_properties(typhon-shortcut-protocol-integration-test PROPERTIES
            SKIP_REGULAR_EXPRESSION "SKIPPED")
    endif()

    if(ASTREA_ENABLE_ASAN)
        set_tests_properties(
            desktop-entry-catalog-test
            typhon-toplevel-protocol-contract-test
            typhon-toplevel-model-test
            typhon-protocol-client-test
            typhon-action-state-test
            typhon-protocol-integration-test
            typhon-screen-capture-protocol-integration-test
            typhon-shortcut-protocol-integration-test
            PROPERTIES
            ENVIRONMENT
                "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/Shell/AltTab/lsan.supp:print_suppressions=0;ASAN_OPTIONS=detect_leaks=1:halt_on_error=1;UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1"
        )
    endif()
endif()
