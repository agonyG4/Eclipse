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
