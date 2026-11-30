cmake_minimum_required(VERSION 3.24)
project(Eclipse VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

option(ASTREA_BUILD_TESTS "Build Eclipse component tests" ON)
option(ASTREA_BUILD_SDK_ONLY "Configure only the standalone Astrea Core SDK" OFF)
option(ASTREA_ENABLE_LAYER_SHELL
    "Require LayerShellQt for the production unified shell"
    ON)
option(ASTREA_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(ASTREA_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(ASTREA_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(ASTREA_ENABLE_SANITIZERS)
    set(ASTREA_ENABLE_ASAN ON CACHE BOOL "Enable AddressSanitizer" FORCE)
    set(ASTREA_ENABLE_UBSAN ON CACHE BOOL "Enable UndefinedBehaviorSanitizer" FORCE)
endif()

include(CTest)

if(ASTREA_BUILD_SDK_ONLY)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 ShaderTools)
    if(BUILD_TESTING AND ASTREA_BUILD_TESTS)
        find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    endif()
    if(COMMAND qt_policy)
        qt_policy(SET QTP0001 NEW)
        qt_policy(SET QTP0004 NEW)
    endif()
    add_subdirectory(shared)
    add_subdirectory(SDK)
    return()
endif()

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(ASTREA_WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
    pkg_check_modules(ASTREA_WAYLAND_SERVER QUIET IMPORTED_TARGET wayland-server)
endif()
find_program(ASTREA_WAYLAND_SCANNER wayland-scanner)

set(_astrea_typhon_default OFF)
if(ASTREA_WAYLAND_CLIENT_FOUND AND ASTREA_WAYLAND_SCANNER)
    set(_astrea_typhon_default ON)
endif()
option(ASTREA_ENABLE_TYPHON_BACKEND
    "Enable the optional native Typhon Wayland backend"
    ${_astrea_typhon_default})

set(ASTREA_TYPHON_WAYLAND_AVAILABLE OFF)
if(ASTREA_ENABLE_TYPHON_BACKEND AND ASTREA_WAYLAND_CLIENT_FOUND AND ASTREA_WAYLAND_SCANNER)
    set(ASTREA_TYPHON_WAYLAND_AVAILABLE ON)
elseif(ASTREA_ENABLE_TYPHON_BACKEND)
    message(WARNING "ASTREA_ENABLE_TYPHON_BACKEND requested but wayland-client or wayland-scanner is unavailable; Typhon backend will be unsupported")
endif()

set(ASTREA_WAYLAND_EFFECTS_AVAILABLE OFF)
if(ASTREA_WAYLAND_CLIENT_FOUND AND ASTREA_WAYLAND_SCANNER)
    set(ASTREA_WAYLAND_EFFECTS_AVAILABLE ON)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml DBus)
if(COMMAND qt_policy)
    qt_policy(SET QTP0001 NEW)
    qt_policy(SET QTP0004 NEW)
endif()

include(cmake/AstreaLayerShell.cmake)
astrea_configure_layer_shell()

if(NOT TARGET astrea-shared-core)
    add_subdirectory(shared)
endif()
add_subdirectory(SDK)
add_subdirectory(Shell/Paper Paper)
add_subdirectory(Shell/Spotlight Spotlight)
add_subdirectory(Shell/AltTab AltTab)
add_subdirectory(Shell/Topbar Bar)
add_subdirectory(Shell/Dock Dock)
add_subdirectory(Apps/Settings Settings)
add_subdirectory(Apps/Wallpapers Wallpapers)
add_subdirectory(Shell)
add_subdirectory(Downloads)
add_subdirectory(Index)

if(BUILD_TESTING)
    include(shared/cmake/ThemeConsumerTests.cmake)
    astrea_add_theme_consumer_qml_test()
    add_test(NAME create-source-archive-test
        COMMAND bash ${CMAKE_SOURCE_DIR}/tools/source-archive/create-source-archive-test.sh
                ${CMAKE_SOURCE_DIR}/tools/source-archive/create-source-archive)
endif()
