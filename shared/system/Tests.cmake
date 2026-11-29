add_executable(system-services-test
    system/tests/SystemServicesTest.cpp
)
target_include_directories(system-services-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(system-services-test PRIVATE
    astrea-shared-system
    Qt6::Test
)
astrea_shared_enable_sanitizers(system-services-test)
add_test(NAME system-services-test COMMAND system-services-test)

add_executable(display-control-service-test
    system/tests/DisplayControlServiceTest.cpp
)
target_include_directories(display-control-service-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(display-control-service-test PRIVATE
    astrea-shared-system
    Qt6::Test
)
astrea_shared_enable_sanitizers(display-control-service-test)
add_test(NAME display-control-service-test COMMAND display-control-service-test)

add_executable(session-file-services-test
    system/tests/SessionFileServicesTest.cpp
)
target_include_directories(session-file-services-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(session-file-services-test PRIVATE
    astrea-shared-system
    Qt6::Test
)
astrea_shared_enable_sanitizers(session-file-services-test)
add_test(NAME session-file-services-test COMMAND session-file-services-test)

add_executable(network-dns-test
    system/tests/NetworkDnsTest.cpp
)
target_include_directories(network-dns-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(network-dns-test PRIVATE
    astrea-shared-system
    Qt6::Test
)
astrea_shared_enable_sanitizers(network-dns-test)
add_test(NAME network-dns-test COMMAND network-dns-test)

add_executable(spatial-audio-pipewire-host-test
    system/tests/PipeWireSpatialHostTest.cpp
)
target_include_directories(spatial-audio-pipewire-host-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(spatial-audio-pipewire-host-test PRIVATE
    astrea-shared-spatial-audio
    Qt6::Test
)
astrea_shared_enable_sanitizers(spatial-audio-pipewire-host-test)
add_test(NAME spatial-audio-pipewire-host-test COMMAND spatial-audio-pipewire-host-test)

add_executable(spatial-audio-engine-test
    system/tests/SpatialAudioEngineTest.cpp
)
target_include_directories(spatial-audio-engine-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(spatial-audio-engine-test PRIVATE
    astrea-shared-spatial-audio
    Qt6::Test
)
astrea_shared_enable_sanitizers(spatial-audio-engine-test)
add_test(NAME spatial-audio-engine-test COMMAND spatial-audio-engine-test)

# A private bus is mandatory: this fixture performs Wi-Fi and DNS writes.
find_program(ASTREA_NETWORK_DBUS_RUN_SESSION dbus-run-session)
if(ASTREA_NETWORK_DBUS_RUN_SESSION)
    add_executable(network-bus-integration-test system/tests/NetworkBusIntegrationTest.cpp)
    target_include_directories(network-bus-integration-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(network-bus-integration-test PRIVATE astrea-shared-system Qt6::Test)
    astrea_shared_enable_sanitizers(network-bus-integration-test)
    add_test(NAME network-bus-integration-test
        COMMAND "${CMAKE_COMMAND}" -E env ASTREA_NETWORK_TEST_PRIVATE_BUS=1
            "${ASTREA_NETWORK_DBUS_RUN_SESSION}" -- "$<TARGET_FILE:network-bus-integration-test>")
endif()
