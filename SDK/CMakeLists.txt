find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)

# Keep the generated static QML plugin reachable through the single public SDK
# target. External applications need not know about this implementation detail.
add_library(astrea-sdk-core SHARED
    src/Core.cpp
    src/CApi.cpp
    src/QmlPlugin.cpp
    include/AstreaSDK/Core.hpp
    include/AstreaSDK/CApi.h
)
add_library(AstreaSDK::Core ALIAS astrea-sdk-core)
set_target_properties(astrea-sdk-core PROPERTIES
    EXPORT_NAME Core
    OUTPUT_NAME AstreaSDKCore
    CXX_VISIBILITY_PRESET hidden
)
target_include_directories(astrea-sdk-core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_definitions(astrea-sdk-core PRIVATE ASTREA_SDK_CORE_BUILD)
target_link_libraries(astrea-sdk-core
    PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
    PRIVATE
    astrea-shared-core
    astrea-shared-coreplugin
    astrea-shared-wayland-effects
    astrea-shared-wayland-effectsplugin
)

include(CMakePackageConfigHelpers)
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/AstreaSDKConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/AstreaSDKConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/AstreaSDK"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/AstreaSDKConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY ExactVersion
)

install(TARGETS astrea-sdk-core
    EXPORT AstreaSDKTargets
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT AstreaSDK
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT AstreaSDK
    INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/AstreaSDK"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}" COMPONENT AstreaSDK
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/AstreaSDKConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/AstreaSDKConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/AstreaSDK"
    COMPONENT AstreaSDK
)
install(EXPORT AstreaSDKTargets
    FILE AstreaSDKTargets.cmake
    NAMESPACE AstreaSDK::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/AstreaSDK"
    COMPONENT AstreaSDK
)

if(BUILD_TESTING AND ASTREA_BUILD_TESTS AND (ASTREA_BUILD_SDK_ONLY OR ASTREA_SHARED_BUILD_TESTS))
    add_test(NAME astrea-sdk-install-consumer-test
        COMMAND ${CMAKE_COMMAND}
            "-DASTREA_SDK_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
            "-DASTREA_SDK_BUILD_DIR=${CMAKE_BINARY_DIR}"
            "-DASTREA_SDK_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/sdk-install-prefix"
            "-DASTREA_SDK_RELOCATED_PREFIX=${CMAKE_BINARY_DIR}/sdk-relocated-prefix"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/RunSDKConsumerTest.cmake"
    )

    if(ASTREA_BUILD_SDK_ONLY)
        add_test(NAME astrea-sdk-only-configure-test
            COMMAND ${CMAKE_COMMAND}
                "-DASTREA_SDK_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
                "-DASTREA_SDK_PARENT_BINARY_DIR=${CMAKE_BINARY_DIR}"
                "-DASTREA_SDK_PROBE_DIR=${CMAKE_BINARY_DIR}/sdk-only-configure-probe"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/RunSDKOnlyConfigureTest.cmake")
    endif()
endif()
