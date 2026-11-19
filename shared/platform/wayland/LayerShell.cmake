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
