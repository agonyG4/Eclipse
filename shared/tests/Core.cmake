add_executable(astrea-icon-provider-test
    tests/AstreaIconProviderTest.cpp
)
target_include_directories(astrea-icon-provider-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(astrea-icon-provider-test PRIVATE
    astrea-shared-core
    Qt6::Test
)
astrea_shared_enable_sanitizers(astrea-icon-provider-test)
add_test(NAME astrea-icon-provider-test COMMAND astrea-icon-provider-test)

add_executable(astrea-app-icon-qml-test
    tests/AstreaAppIconQmlTest.cpp
)
target_include_directories(astrea-app-icon-qml-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(astrea-app-icon-qml-test PRIVATE
    astrea-shared-core
    astrea-shared-coreplugin
    Qt6::Test
)
target_compile_definitions(astrea-app-icon-qml-test PRIVATE
    ASTREA_SHARED_ICON_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/AstreaAppIcon.qml"
    ASTREA_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}"
)
astrea_shared_enable_sanitizers(astrea-app-icon-qml-test)
add_test(NAME astrea-app-icon-qml-test COMMAND astrea-app-icon-qml-test)
set_tests_properties(astrea-app-icon-qml-test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}"
)
