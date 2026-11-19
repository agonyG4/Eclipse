add_library(astrea-shared-spatial-audio STATIC
    system/audio/spatial/PipeWireSpatialHost.cpp
    system/audio/spatial/PipeWireSpatialHost.hpp
    system/audio/spatial/PipeWireSpatialHostSupport.cpp
    system/audio/spatial/PipeWireSpatialHostSupport.hpp
    system/audio/spatial/SpatialAudioBlockBridge.cpp
    system/audio/spatial/SpatialAudioBlockBridge.hpp
    system/audio/spatial/SpatialAudioCAPI.h
    system/audio/spatial/SpatialAudioEngine.cpp
    system/audio/spatial/SpatialAudioEngine.hpp
)
add_dependencies(astrea-shared-spatial-audio astrea_system_backend_cxxqt_headers)
target_include_directories(astrea-shared-spatial-audio PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(astrea-shared-spatial-audio PUBLIC
    astrea_system_backend
    PkgConfig::ASTREA_PIPEWIRE
    Qt6::Core
)
if(NOT MSVC)
    target_compile_options(astrea-shared-spatial-audio PRIVATE -Wall -Wextra -Wpedantic)
endif()
astrea_shared_enable_sanitizers(astrea-shared-spatial-audio)
