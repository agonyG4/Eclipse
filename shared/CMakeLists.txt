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

        astrea_shared_add_core_policy_test()
        include(tests/Core.cmake)
        astrea_shared_add_theme_tokens_test()
        astrea_shared_add_theme_components_test()
    endif()
    return()
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus ShaderTools)
include(backend/Targets.cmake)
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

# Include these files in the shared directory scope so the Qt modules and
# generated protocol sources keep their existing source and build paths.
include(cmake/Core.cmake)
include(tiles/Targets.cmake)
include(apps/Targets.cmake)
include(dock/Targets.cmake)
include(system/audio/spatial/Targets.cmake)
include(statusnotifier/Targets.cmake)
include(system/Targets.cmake)
include(platform/wayland/LayerShell.cmake)
include(platform/typhon/ShellAuth.cmake)
include(platform/wayland/Effects.cmake)
include(platform/typhon/Targets.cmake)

option(ASTREA_SHARED_BUILD_TESTS "Build shared foundation tests" ON)
if(BUILD_TESTING AND ASTREA_SHARED_BUILD_TESTS AND ASTREA_BUILD_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    astrea_shared_add_core_policy_test()
    astrea_shared_add_theme_tokens_test()
    astrea_shared_add_theme_components_test()

    include(apps/Tests.cmake)
    include(dock/Tests.cmake)
    include(tests/Core.cmake)
    include(tiles/Tests.cmake)
    include(system/Tests.cmake)
    include(statusnotifier/Tests.cmake)
    include(platform/wayland/Tests.cmake)
    include(platform/typhon/Tests.cmake)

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
