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
        qml/effects/RoundedBackdropCoverage.qml
)

astrea_shared_enable_sanitizers(astrea-shared-wayland-effects)

# The SDK links both into its shared library.
set_target_properties(astrea-shared-wayland-effects astrea-shared-wayland-effectsplugin
    PROPERTIES POSITION_INDEPENDENT_CODE ON)
