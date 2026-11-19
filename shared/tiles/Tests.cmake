add_executable(astrea-app-tiles-provider-test tests/AppTilesProviderTest.cpp)
target_include_directories(astrea-app-tiles-provider-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(astrea-app-tiles-provider-test PRIVATE astrea-shared-app-tiles Qt6::Test)
astrea_shared_enable_sanitizers(astrea-app-tiles-provider-test)
add_test(NAME astrea-app-tiles-provider-test COMMAND astrea-app-tiles-provider-test)
set_tests_properties(astrea-app-tiles-provider-test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME astrea-app-tiles-rust-test
    COMMAND ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${CMAKE_BINARY_DIR}/cargo-target
            ${CARGO_EXECUTABLE} test --release --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/tiles/Cargo.toml")
