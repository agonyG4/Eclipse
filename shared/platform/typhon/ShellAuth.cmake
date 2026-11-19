add_library(astrea-shared-shell-auth STATIC
    platform/typhon/TyphonShellAuthenticator.cpp
    platform/typhon/TyphonShellAuthenticator.hpp
)
target_include_directories(astrea-shared-shell-auth PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(astrea-shared-shell-auth PUBLIC Qt6::Core Qt6::Gui)
if(NOT MSVC)
    target_compile_options(astrea-shared-shell-auth PRIVATE -Wall -Wextra -Wpedantic)
endif()
astrea_shared_enable_sanitizers(astrea-shared-shell-auth)
