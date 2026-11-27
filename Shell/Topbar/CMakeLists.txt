cmake_minimum_required(VERSION 3.24)

set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick)

find_program(ASTREA_BAR_RUSTC rustc REQUIRED)
set(astrea_bar_order_policy_source
    "${CMAKE_CURRENT_SOURCE_DIR}/core/bar_status_order_policy.rs")
set(astrea_bar_order_policy_object
    "${CMAKE_CURRENT_BINARY_DIR}/bar_status_order_policy.o")
add_custom_command(
    OUTPUT "${astrea_bar_order_policy_object}"
    COMMAND "${ASTREA_BAR_RUSTC}" --edition=2024 --crate-type=lib --emit=obj
            -C panic=abort -C relocation-model=pic -O
            -o "${astrea_bar_order_policy_object}"
            "${astrea_bar_order_policy_source}"
    DEPENDS "${astrea_bar_order_policy_source}"
    COMMENT "Compiling Topbar item order policy"
    VERBATIM
)
set_source_files_properties("${astrea_bar_order_policy_object}"
    PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)

function(bar_enable_sanitizers target)
    if(MSVC)
        return()
    endif()

    set(flags)
    if(ASTREA_ENABLE_ASAN)
        list(APPEND flags address)
    endif()
    if(ASTREA_ENABLE_UBSAN)
        list(APPEND flags undefined)
    endif()
    if(flags)
        list(JOIN flags "," sanitizer_flags)
        target_compile_options(${target} PRIVATE -fsanitize=${sanitizer_flags}
                                                  -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=${sanitizer_flags})
    endif()
endfunction()

add_library(astrea-bar-core STATIC
    "${astrea_bar_order_policy_object}"
    core/BarController.cpp
    core/BarController.hpp
    core/BarStatusOrderStore.cpp
    core/BarStatusOrderStore.hpp
    core/BarLayoutPolicy.cpp
    core/BarLayoutPolicy.hpp
    core/BarLayoutMetrics.cpp
    core/BarLayoutMetrics.hpp
    core/BarPopupController.cpp
    core/BarPopupController.hpp
    core/WorkspaceModel.cpp
    core/WorkspaceModel.hpp
    services/BarClockService.cpp
    services/BarClockService.hpp
)
add_custom_target(astrea-bar-order-policy-build DEPENDS "${astrea_bar_order_policy_object}")
add_dependencies(astrea-bar-core astrea-bar-order-policy-build)
target_include_directories(astrea-bar-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(astrea-bar-core PUBLIC
    Qt6::Core
    Qt6::Gui
    astrea-shared-core
)
bar_enable_sanitizers(astrea-bar-core)

add_library(astrea-bar-wayland STATIC
    platform/wayland/BarSurfacePolicy.cpp
    platform/wayland/BarSurfacePolicy.hpp
    platform/wayland/BarSurfaceBundle.cpp
    platform/wayland/BarSurfaceBundle.hpp
    platform/wayland/BarSurfaceManager.cpp
    platform/wayland/BarSurfaceManager.hpp
)
target_include_directories(astrea-bar-wayland PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(astrea-bar-wayland PUBLIC
    astrea-bar-core
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    astrea-shared-layer-shell
    PRIVATE
    astrea-shared-system-qt
    astrea-shared-statusnotifier
)
bar_enable_sanitizers(astrea-bar-wayland)

if(BUILD_TESTING AND ASTREA_BUILD_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/BarResources.cmake")

    add_executable(bar-core-test
        tests/BarCoreTest.cpp
    )
    target_include_directories(bar-core-test PRIVATE "${CMAKE_SOURCE_DIR}")
    target_link_libraries(bar-core-test PRIVATE
        astrea-bar-core
        Qt6::Test
    )
    bar_enable_sanitizers(bar-core-test)
    add_test(NAME bar-core-test COMMAND bar-core-test)

    add_executable(bar-wayland-test
        tests/BarWaylandTest.cpp
    )
    target_include_directories(bar-wayland-test PRIVATE "${CMAKE_SOURCE_DIR}")
    astrea_add_bar_qml_resources(bar-wayland-test)
    target_link_libraries(bar-wayland-test PRIVATE
        astrea-bar-wayland
        astrea-shared-coreplugin
        astrea-shared-system-qtplugin
        astrea-shared-wayland-effects
        astrea-shared-wayland-effectsplugin
        astrea-shared-system-qt
        astrea_system_backend
        Qt6::Test
    )
    qt_import_qml_plugins(bar-wayland-test)
    bar_enable_sanitizers(bar-wayland-test)
    add_test(NAME bar-wayland-test COMMAND bar-wayland-test)

    add_executable(bar-qml-smoke-test
        tests/BarQmlSmokeTest.cpp
    )
    target_include_directories(bar-qml-smoke-test PRIVATE "${CMAKE_SOURCE_DIR}")
    astrea_add_bar_qml_resources(bar-qml-smoke-test)
    target_link_libraries(bar-qml-smoke-test PRIVATE
        astrea-bar-core
        astrea-shared-statusnotifier
        astrea-shared-coreplugin
        astrea-shared-system-qtplugin
        astrea-shared-wayland-effects
        astrea-shared-wayland-effectsplugin
        Qt6::Qml
        Qt6::Quick
        Qt6::Test
        astrea-shared-system-qt
        astrea_system_backend
    )
    qt_import_qml_plugins(bar-qml-smoke-test)
    bar_enable_sanitizers(bar-qml-smoke-test)
    add_test(NAME bar-qml-smoke-test COMMAND bar-qml-smoke-test)

    add_executable(topbar-reorder-test
        tests/TopbarReorderTest.cpp
    )
    target_include_directories(topbar-reorder-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(topbar-reorder-test PRIVATE
        astrea-bar-core
        Qt6::Test
    )
    bar_enable_sanitizers(topbar-reorder-test)
    add_test(NAME topbar-reorder-test COMMAND topbar-reorder-test)

    set(astrea_bar_order_policy_test
        "${CMAKE_CURRENT_BINARY_DIR}/bar_status_order_policy_test")
    add_custom_command(
        OUTPUT "${astrea_bar_order_policy_test}"
        COMMAND "${ASTREA_BAR_RUSTC}" --edition=2024 --test -O
                -o "${astrea_bar_order_policy_test}"
                "${astrea_bar_order_policy_source}"
        DEPENDS "${astrea_bar_order_policy_source}"
        COMMENT "Compiling Topbar order policy tests"
        VERBATIM
    )
    add_custom_target(astrea-bar-order-policy-test-build ALL
        DEPENDS "${astrea_bar_order_policy_test}")
    add_test(NAME bar-order-policy-test COMMAND "${astrea_bar_order_policy_test}")

    add_executable(topbar-reorder-qml-test tests/TopbarReorderQmlTest.cpp)
    target_include_directories(topbar-reorder-qml-test PRIVATE "${CMAKE_SOURCE_DIR}")
    astrea_add_bar_qml_resources(topbar-reorder-qml-test)
    target_link_libraries(topbar-reorder-qml-test PRIVATE
        astrea-bar-core
        astrea-shared-statusnotifier
        astrea-shared-coreplugin
        astrea-shared-system-qtplugin
        astrea-shared-wayland-effects
        astrea-shared-wayland-effectsplugin
        astrea-shared-system-qt
        astrea_system_backend
        Qt6::Qml Qt6::Quick Qt6::Test
    )
    qt_import_qml_plugins(topbar-reorder-qml-test)
    bar_enable_sanitizers(topbar-reorder-qml-test)
    add_test(NAME topbar-reorder-qml-test COMMAND topbar-reorder-qml-test)

    add_test(NAME bar-qml-legacy-guard
        COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_bar_qml.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/qml"
            "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/system"
    )
    add_test(NAME bar-architecture-guard
        COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_bar_architecture.py"
            "${CMAKE_SOURCE_DIR}"
    )
endif()
