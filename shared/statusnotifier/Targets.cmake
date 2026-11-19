# Keep Rust callbacks out of the optional StatusNotifier service archive: all
# aggregate-backend consumers need them, regardless of static archive order.
add_library(astrea-system-backend-qt-bridge OBJECT
    statusnotifier/StatusNotifierRustBridge.cpp
)
add_dependencies(astrea-system-backend-qt-bridge astrea_system_backend_cxxqt_headers)
target_include_directories(astrea-system-backend-qt-bridge PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/cxxqt/crates/astrea_system_backend/include"
)
target_link_libraries(astrea-system-backend-qt-bridge PRIVATE Qt6::Core Qt6::Gui)
astrea_shared_enable_sanitizers(astrea-system-backend-qt-bridge)
target_sources(astrea_system_backend INTERFACE
    $<TARGET_OBJECTS:astrea-system-backend-qt-bridge>
)
target_link_libraries(astrea_system_backend INTERFACE astrea-shared-core)

add_library(astrea-shared-statusnotifier STATIC
    statusnotifier/StatusNotifierTypes.hpp
    statusnotifier/StatusNotifierIconStore.hpp
    statusnotifier/StatusNotifierIconProvider.cpp
    statusnotifier/StatusNotifierIconProvider.hpp
    statusnotifier/StatusNotifierItemModel.hpp
    statusnotifier/StatusNotifierWatcherBridge.hpp
    statusnotifier/StatusNotifierService.cpp
    statusnotifier/StatusNotifierService.hpp
)

add_dependencies(astrea-shared-statusnotifier astrea_system_backend_cxxqt_headers)

target_include_directories(astrea-shared-statusnotifier PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(astrea-shared-statusnotifier PUBLIC
    astrea-shared-core
    astrea_system_backend
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::DBus
)

if(NOT MSVC)
    target_compile_options(astrea-shared-statusnotifier PRIVATE -Wall -Wextra -Wpedantic)
endif()

astrea_shared_enable_sanitizers(astrea-shared-statusnotifier)
