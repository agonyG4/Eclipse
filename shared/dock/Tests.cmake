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
