add_library(astrea-shared-dock STATIC
    dock/DockConfig.cpp
    dock/DockConfig.hpp
    dock/DockConfigStore.cpp
    dock/DockConfigStore.hpp
)
target_include_directories(astrea-shared-dock PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(astrea-shared-dock PUBLIC Qt6::Core PRIVATE astrea-core-policy ${CMAKE_DL_LIBS})
if(NOT MSVC)
    target_compile_options(astrea-shared-dock PRIVATE -Wall -Wextra -Wpedantic)
endif()
astrea_shared_enable_sanitizers(astrea-shared-dock)
