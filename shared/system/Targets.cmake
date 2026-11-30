add_library(astrea-shared-system-qt STATIC
    system/SystemServiceState.cpp
    system/audio/AudioOutputModel.cpp
    system/audio/AudioOutputModel.hpp
    system/audio/AudioBackend.hpp
    system/audio/AudioService.cpp
    system/audio/AudioService.hpp
    system/audio/PipeWireAudioState.cpp
    system/audio/PipeWireAudioState.hpp
    system/audio/PipeWireAudioBackend.cpp
    system/audio/PipeWireAudioBackend.hpp
    system/network/WifiNetworkModel.cpp
    system/network/WifiNetworkModel.hpp
    system/network/NetworkBackend.hpp
    system/network/NetworkDns.cpp
    system/network/NetworkDns.hpp
    system/network/NetworkService.cpp
    system/network/NetworkService.hpp
    system/network/NetworkManagerState.cpp
    system/network/NetworkManagerState.hpp
    system/network/NetworkManagerBackend.cpp
    system/network/NetworkManagerBackend.hpp
    system/bluetooth/BluetoothDeviceModel.cpp
    system/bluetooth/BluetoothDeviceModel.hpp
    system/bluetooth/BluetoothBackend.hpp
    system/bluetooth/BluetoothService.cpp
    system/bluetooth/BluetoothService.hpp
    system/bluetooth/RustBluetoothBackend.cpp
    system/bluetooth/RustBluetoothBackend.hpp
    system/display/DisplayControlService.cpp
    system/display/DisplayControlService.hpp
    system/files/FileIndexService.cpp
    system/files/FileIndexService.hpp
    system/files/FileIndexSettings.cpp
    system/files/FileIndexSettings.hpp
    system/files/FileQuery.cpp
    system/files/FileQuery.hpp
    system/session/SessionActions.cpp
    system/session/SessionActions.hpp
    system/ui/TopbarPreferences.cpp
)
add_dependencies(astrea-shared-system-qt astrea_system_backend_cxxqt_headers)

target_include_directories(astrea-shared-system-qt PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_include_directories(astrea-shared-system-qt PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/system"
    "${CMAKE_CURRENT_SOURCE_DIR}/system/files"
    "${CMAKE_CURRENT_SOURCE_DIR}/system/session"
    "${CMAKE_CURRENT_SOURCE_DIR}/system/ui"
    "${CMAKE_CURRENT_BINARY_DIR}/cxxqt/crates/astrea_system_backend/include"
)

target_link_libraries(astrea-shared-system-qt PUBLIC
    Qt6::Core
    Qt6::Qml
    Qt6::DBus
    PkgConfig::ASTREA_PIPEWIRE
)

if(NOT MSVC)
    target_compile_options(astrea-shared-system-qt PRIVATE -Wall -Wextra -Wpedantic)
endif()

astrea_shared_enable_sanitizers(astrea-shared-system-qt)

qt_add_qml_module(astrea-shared-system-qt
    URI Astrea.System
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Astrea/System"
    SOURCES
        system/SystemServiceState.hpp
        system/files/FileIndexService.hpp
        system/files/FileIndexSettings.hpp
        system/files/FileQuery.hpp
        system/session/SessionActions.hpp
        system/ui/TopbarPreferences.hpp
)

# Shell consumers use the standalone shared provider. Settings links its own
# CXX-Qt aggregate, which depends on astrea_system_backend through Cargo.
add_library(astrea-shared-system INTERFACE)
target_link_libraries(astrea-shared-system INTERFACE
    astrea-shared-system-qt
    astrea-shared-spatial-audio
    astrea_system_backend
)
