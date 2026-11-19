add_executable(layer-shell-helper-test
    tests/LayerShellHelperTest.cpp
)
target_include_directories(layer-shell-helper-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(layer-shell-helper-test PRIVATE
    astrea-shared-layer-shell
    Qt6::Test
)
astrea_shared_enable_sanitizers(layer-shell-helper-test)
add_test(NAME layer-shell-helper-test COMMAND layer-shell-helper-test)

add_executable(transient-qml-window-slot-test
    tests/TransientQmlWindowSlotTest.cpp
)
target_include_directories(transient-qml-window-slot-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(transient-qml-window-slot-test PRIVATE
    astrea-shared-layer-shell
    Qt6::Test
)
astrea_shared_enable_sanitizers(transient-qml-window-slot-test)
add_test(NAME transient-qml-window-slot-test COMMAND transient-qml-window-slot-test)

add_executable(hidden-surface-release-test
    tests/HiddenSurfaceReleaseTest.cpp
)
target_include_directories(hidden-surface-release-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(hidden-surface-release-test PRIVATE
    astrea-shared-layer-shell
    Qt6::Test
)
astrea_shared_enable_sanitizers(hidden-surface-release-test)
add_test(NAME hidden-surface-release-test COMMAND hidden-surface-release-test)
set_tests_properties(hidden-surface-release-test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(rounded-effect-region-test
    tests/RoundedEffectRegionTest.cpp
)
target_include_directories(rounded-effect-region-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(rounded-effect-region-test PRIVATE
    astrea-shared-wayland-effects
    Qt6::Test
)
astrea_shared_enable_sanitizers(rounded-effect-region-test)
add_test(NAME rounded-effect-region-test COMMAND rounded-effect-region-test)

add_executable(wayland-effects-state-test
    tests/WaylandEffectsStateTest.cpp
)
target_include_directories(wayland-effects-state-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(wayland-effects-state-test PRIVATE
    astrea-shared-wayland-effects
    Qt6::Test
)
astrea_shared_enable_sanitizers(wayland-effects-state-test)
add_test(NAME wayland-effects-state-test COMMAND wayland-effects-state-test)

add_executable(backdrop-effect-regions-test
    tests/BackdropEffectRegionsTest.cpp
)
target_include_directories(backdrop-effect-regions-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(backdrop-effect-regions-test PRIVATE
    astrea-shared-wayland-effects
    Qt6::Test
)
astrea_shared_enable_sanitizers(backdrop-effect-regions-test)
add_test(NAME backdrop-effect-regions-test COMMAND backdrop-effect-regions-test)

if(ASTREA_TYPHON_WAYLAND_AVAILABLE AND ASTREA_WAYLAND_SERVER_FOUND)
    set(ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR
        "${CMAKE_CURRENT_BINARY_DIR}/generated/background-effect-coverage-test")
    set(ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER
        "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}/astrea-background-effect-coverage-v1-server-protocol.h")
    set(ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER
        "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}/ext-background-effect-v1-server-protocol.h")
    add_custom_command(
        OUTPUT "${ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER}"
               "${ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER}"
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-background-effect-coverage-v1.xml"
                "${ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER}"
        COMMAND "${ASTREA_WAYLAND_SCANNER}" server-header
                "${CMAKE_CURRENT_SOURCE_DIR}/platform/wayland/protocols/ext-background-effect-v1.xml"
                "${ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/platform/typhon/protocols/astrea-background-effect-coverage-v1.xml"
            "${CMAKE_CURRENT_SOURCE_DIR}/platform/wayland/protocols/ext-background-effect-v1.xml"
        VERBATIM
    )
    add_executable(background-effect-coverage-protocol-integration-test
        tests/BackgroundEffectCoverageProtocolIntegrationTest.cpp
        "${ASTREA_BACKGROUND_COVERAGE_TEST_SERVER_HEADER}"
        "${ASTREA_BACKGROUND_EFFECT_TEST_SERVER_HEADER}"
    )
    target_include_directories(background-effect-coverage-protocol-integration-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${ASTREA_BACKGROUND_COVERAGE_TEST_GENERATED_DIR}"
        "${ASTREA_TYPHON_GENERATED_DIR}"
        "${ASTREA_COVERAGE_GENERATED_DIR}"
    )
    target_link_libraries(background-effect-coverage-protocol-integration-test PRIVATE
        astrea-shared-wayland-effects
        astrea-shared-shell-auth
        PkgConfig::ASTREA_WAYLAND_CLIENT
        PkgConfig::ASTREA_WAYLAND_SERVER
        Qt6::Test
    )
    astrea_shared_enable_sanitizers(background-effect-coverage-protocol-integration-test)
    add_test(NAME background-effect-coverage-protocol-integration-test
             COMMAND background-effect-coverage-protocol-integration-test)
endif()
