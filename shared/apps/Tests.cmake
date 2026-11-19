add_executable(desktop-entry-catalog-test
    tests/DesktopEntryCatalogTest.cpp
    apps/DesktopEntryCatalog.cpp
)
target_include_directories(desktop-entry-catalog-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(desktop-entry-catalog-test PRIVATE astrea-shared-core Qt6::Test)
astrea_shared_enable_sanitizers(desktop-entry-catalog-test)
add_test(NAME desktop-entry-catalog-test COMMAND desktop-entry-catalog-test)
