cmake_minimum_required(VERSION 3.24)
project(AstreaDock VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(ASTREA_DOCK_BUILD_TESTS "Build Dock unit tests" ON)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Qml Quick Network Core5Compat DBus)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/DockWarnings.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/DockSanitizers.cmake)

add_library(astrea-dock-runtime STATIC
    core/runtime/DockRuntimeBackend.cpp
    core/runtime/DockRuntimeBackend.hpp
    core/runtime/DockRuntimeTypes.hpp
    core/runtime/DockAppMatcher.cpp
    core/runtime/DockAppMatcher.hpp
    core/runtime/DockRuntimeTaskIdentityTracker.cpp
    core/runtime/DockRuntimeTaskIdentityTracker.hpp
    core/runtime/DockApplicationStateProjector.cpp
    core/runtime/DockApplicationStateProjector.hpp
    core/DockAppInfo.cpp
    core/DockAppInfo.hpp
    core/DockAppModel.cpp
    core/DockAppModel.hpp
    core/DockPinStore.hpp
    core/DockController.cpp
    core/DockController.hpp
    platform/unity/UnityLauncherEntryService.cpp
    platform/unity/UnityLauncherEntryService.hpp
    core/DockMetrics.hpp
    core/DockSurfaceGeometry.cpp
    core/DockTrash.cpp
    core/DockTrash.hpp
    core/TyphonAnimationSpeeds.cpp
    core/TyphonAnimationSpeeds.hpp
    core/DockSurfaceGeometry.hpp
    services/DockConfigPersistence.cpp
    services/DockConfigPersistence.hpp
    services/DockConfigWatcher.cpp
    services/DockConfigWatcher.hpp
    platform/runtime/DockRuntimePaths.cpp
    platform/runtime/DockRuntimePaths.hpp
)
target_include_directories(astrea-dock-runtime PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(astrea-dock-runtime
    PUBLIC
        Qt6::Core
        Qt6::DBus
        astrea-shared-core
        astrea-shared-dock
        astrea-shared-appidentity
)
dock_enable_warnings(astrea-dock-runtime)
dock_enable_sanitizers(astrea-dock-runtime)

add_library(astrea-dock-typhon STATIC
    platform/typhon/TyphonDockRuntimeBackend.cpp
    platform/typhon/TyphonDockRuntimeBackend.hpp
)
target_include_directories(astrea-dock-typhon PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(astrea-dock-typhon
    PUBLIC astrea-dock-runtime
    PRIVATE astrea-shared-typhon
)
dock_enable_warnings(astrea-dock-typhon)
dock_enable_sanitizers(astrea-dock-typhon)

add_library(astrea-dock-wayland STATIC
    platform/wayland/DockLayerShellSurface.cpp
    platform/wayland/DockLayerShellSurface.hpp
    platform/wayland/DockInputRegionBridge.cpp
    platform/wayland/DockInputRegionBridge.hpp
    platform/wayland/DockInputRegionPolicy.cpp
    platform/wayland/DockInputRegionPolicy.hpp
)
target_include_directories(astrea-dock-wayland PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(astrea-dock-wayland
    PUBLIC
        astrea-dock-runtime
        astrea-shared-dock
        astrea-shared-layer-shell
        Qt6::Core
        Qt6::Gui
    PRIVATE
        Qt6::Quick
)
dock_enable_warnings(astrea-dock-wayland)
dock_enable_sanitizers(astrea-dock-wayland)

qt_add_executable(astrea-dock
    app/main.cpp
    app/CommandLine.cpp
    ../Session/platform/ipc/ShellIpcClient.cpp
)
target_include_directories(astrea-dock PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../Session"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../shared"
)
target_link_libraries(astrea-dock PRIVATE
    Qt6::Core Qt6::Network
)

dock_enable_warnings(astrea-dock)
dock_enable_sanitizers(astrea-dock)

install(TARGETS astrea-dock RUNTIME DESTINATION bin)

if(BUILD_TESTING AND ASTREA_DOCK_BUILD_TESTS AND ASTREA_BUILD_TESTS)
    find_package(Qt6 6.6 REQUIRED COMPONENTS Test)
    add_executable(dock-app-model-test
        tests/DockAppModelTest.cpp
    )
    target_link_libraries(dock-app-model-test PRIVATE astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-app-model-test)
    add_test(NAME dock-app-model-test COMMAND dock-app-model-test)

    find_program(ASTREA_DBUS_RUN_SESSION dbus-run-session REQUIRED)
    add_executable(dock-unity-launcher-entry-test
        tests/UnityLauncherEntryTest.cpp
    )
    target_link_libraries(dock-unity-launcher-entry-test PRIVATE
        astrea-dock-runtime Qt6::DBus Qt6::Test)
    dock_enable_sanitizers(dock-unity-launcher-entry-test)
    add_test(NAME dock-unity-launcher-entry-test
        COMMAND ${ASTREA_DBUS_RUN_SESSION} -- $<TARGET_FILE:dock-unity-launcher-entry-test>)

    add_executable(dock-app-matcher-test
        tests/DockAppMatcherTest.cpp
    )
    target_link_libraries(dock-app-matcher-test PRIVATE astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-app-matcher-test)
    add_test(NAME dock-app-matcher-test COMMAND dock-app-matcher-test)

    add_executable(dock-application-state-projector-test
        tests/DockApplicationStateProjectorTest.cpp
    )
    target_link_libraries(dock-application-state-projector-test PRIVATE
        astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-application-state-projector-test)
    add_test(NAME dock-application-state-projector-test
             COMMAND dock-application-state-projector-test)

    add_executable(dock-config-watcher-test
        tests/DockConfigWatcherTest.cpp
    )
    target_link_libraries(dock-config-watcher-test PRIVATE astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-config-watcher-test)
    add_test(NAME dock-config-watcher-test COMMAND dock-config-watcher-test)

    add_executable(dock-config-persistence-test
        tests/DockConfigPersistenceTest.cpp
    )
    target_link_libraries(dock-config-persistence-test PRIVATE
        astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-config-persistence-test)
    add_test(NAME dock-config-persistence-test COMMAND dock-config-persistence-test)

    add_executable(dock-runtime-paths-test
        tests/DockRuntimePathsTest.cpp
    )
    target_link_libraries(dock-runtime-paths-test PRIVATE astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-runtime-paths-test)
    add_test(NAME dock-runtime-paths-test COMMAND dock-runtime-paths-test)

    add_executable(dock-typhon-animation-speeds-test
        tests/TyphonAnimationSpeedsTest.cpp
    )
    target_link_libraries(dock-typhon-animation-speeds-test PRIVATE
        astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-typhon-animation-speeds-test)
    add_test(NAME dock-typhon-animation-speeds-test
             COMMAND dock-typhon-animation-speeds-test)

    add_executable(dock-controller-test
        tests/DockControllerTest.cpp
    )
    target_link_libraries(dock-controller-test PRIVATE
        astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-controller-test)
    add_test(NAME dock-controller-test COMMAND dock-controller-test)

    add_executable(dock-typhon-runtime-integration-test
        tests/DockTyphonRuntimeIntegrationTest.cpp
    )
    target_link_libraries(dock-typhon-runtime-integration-test PRIVATE
        astrea-dock-typhon astrea-shared-typhon Qt6::Test)
    dock_enable_sanitizers(dock-typhon-runtime-integration-test)
    add_test(NAME dock-typhon-runtime-integration-test
             COMMAND dock-typhon-runtime-integration-test)

    add_executable(dock-ipc-test
        tests/DockIpcTest.cpp
        platform/ipc/DockIpcServer.cpp
    )
    target_include_directories(dock-ipc-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(dock-ipc-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
    dock_enable_sanitizers(dock-ipc-test)
    add_test(NAME dock-ipc-test COMMAND dock-ipc-test)

    add_executable(dock-command-line-test
        tests/CommandLineTest.cpp
        app/CommandLine.cpp
    )
    target_include_directories(dock-command-line-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(dock-command-line-test PRIVATE Qt6::Core Qt6::Test)
    dock_enable_sanitizers(dock-command-line-test)
    add_test(NAME dock-command-line-test COMMAND dock-command-line-test)

    add_executable(dock-layer-shell-surface-test
        tests/DockLayerShellSurfaceTest.cpp
    )
    target_link_libraries(dock-layer-shell-surface-test PRIVATE
        astrea-dock-wayland Qt6::Test)
    dock_enable_sanitizers(dock-layer-shell-surface-test)
    add_test(NAME dock-layer-shell-surface-test COMMAND dock-layer-shell-surface-test)

    add_executable(dock-input-region-test
        tests/DockInputRegionTest.cpp
    )
    target_link_libraries(dock-input-region-test PRIVATE
        astrea-dock-wayland Qt6::Test)
    dock_enable_sanitizers(dock-input-region-test)
    add_test(NAME dock-input-region-test COMMAND dock-input-region-test)

    add_executable(dock-hover-qml-test
        tests/DockHoverQmlTest.cpp
    )
    target_compile_definitions(dock-hover-qml-test PRIVATE
        DOCK_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        DOCK_BUILD_DIR="${CMAKE_BINARY_DIR}")
    target_link_libraries(dock-hover-qml-test PRIVATE
        astrea-dock-wayland
        astrea-shared-coreplugin
        astrea-shared-wayland-effects astrea-shared-wayland-effectsplugin
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test)
    dock_enable_sanitizers(dock-hover-qml-test)
    add_test(NAME dock-hover-qml-test COMMAND dock-hover-qml-test)

    add_executable(dock-surface-geometry-test
        tests/DockSurfaceGeometryTest.cpp
    )
    target_link_libraries(dock-surface-geometry-test PRIVATE
        astrea-dock-runtime Qt6::Test)
    dock_enable_sanitizers(dock-surface-geometry-test)
    add_test(NAME dock-surface-geometry-test COMMAND dock-surface-geometry-test)

    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME dock-architecture-guard
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_dock_architecture.py")

    if(ASTREA_ENABLE_ASAN)
        set_tests_properties(
            dock-app-model-test dock-app-matcher-test dock-application-state-projector-test
            dock-config-watcher-test dock-runtime-paths-test
            dock-config-persistence-test dock-controller-test dock-typhon-runtime-integration-test
            dock-layer-shell-surface-test dock-input-region-test dock-hover-qml-test
            dock-unity-launcher-entry-test
            dock-surface-geometry-test
            dock-ipc-test dock-command-line-test
            PROPERTIES ENVIRONMENT
                "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/../AltTab/lsan.supp:print_suppressions=0;ASAN_OPTIONS=detect_leaks=1:halt_on_error=1;UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1"
        )
    endif()
endif()
