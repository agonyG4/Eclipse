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
