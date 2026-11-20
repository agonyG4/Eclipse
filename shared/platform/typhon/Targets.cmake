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
    platform/typhon/TyphonOverviewClient.cpp
    platform/typhon/TyphonOverviewClient.hpp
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
    set(ASTREA_OVERVIEW_PROTOCOL_XML
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-overview-v1.xml")
    set(ASTREA_OVERVIEW_GENERATED_HEADER
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-overview-v1-client-protocol.h")
    set(ASTREA_OVERVIEW_GENERATED_SOURCE
        "${ASTREA_TYPHON_GENERATED_DIR}/astrea-overview-v1-client-protocol.c")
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
               "${ASTREA_OVERVIEW_GENERATED_HEADER}" "${ASTREA_OVERVIEW_GENERATED_SOURCE}"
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
        COMMAND "${ASTREA_WAYLAND_SCANNER}" client-header
                "${ASTREA_OVERVIEW_PROTOCOL_XML}" "${ASTREA_OVERVIEW_GENERATED_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" private-code
                "${ASTREA_OVERVIEW_PROTOCOL_XML}" "${ASTREA_OVERVIEW_GENERATED_SOURCE}"
        DEPENDS "${ASTREA_TYPHON_PROTOCOL_XML}" "${ASTREA_SHORTCUT_PROTOCOL_XML}"
                "${ASTREA_OVERVIEW_PROTOCOL_XML}"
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
    set_source_files_properties("${ASTREA_OVERVIEW_GENERATED_SOURCE}" PROPERTIES LANGUAGE C)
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
        "${ASTREA_OVERVIEW_GENERATED_HEADER}"
        "${ASTREA_OVERVIEW_GENERATED_SOURCE}"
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
