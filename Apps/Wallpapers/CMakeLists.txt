# Astrea Wallpapers is a Rust application (CXX-Qt). Cargo builds it against
# the in-tree AstreaSDK::Core; this target only orders and installs it.
find_program(ASTREA_CARGO cargo REQUIRED)

set(_astrea_wallpapers_cargo_dir "${CMAKE_CURRENT_BINARY_DIR}/cargo")
set(_astrea_wallpapers_binary "${_astrea_wallpapers_cargo_dir}/release/astrea-wallpapers")

add_custom_target(astrea-wallpapers ALL
    COMMAND "${CMAKE_COMMAND}" -E env
        "ASTREA_SDK_LIB_DIR=$<TARGET_FILE_DIR:astrea-sdk-core>"
        "CARGO_TARGET_DIR=${_astrea_wallpapers_cargo_dir}"
        "${ASTREA_CARGO}" build --release --locked
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    BYPRODUCTS "${_astrea_wallpapers_binary}"
    COMMENT "Building astrea-wallpapers (Rust)"
    USES_TERMINAL
    VERBATIM
)
add_dependencies(astrea-wallpapers astrea-sdk-core)

if(BUILD_TESTING AND ASTREA_BUILD_TESTS)
    add_test(NAME astrea-wallpapers-rust-tests
        COMMAND "${CMAKE_COMMAND}" -E env
            "ASTREA_SDK_LIB_DIR=$<TARGET_FILE_DIR:astrea-sdk-core>"
            "CARGO_TARGET_DIR=${_astrea_wallpapers_cargo_dir}"
            "${ASTREA_CARGO}" test --release --locked
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

install(PROGRAMS "${_astrea_wallpapers_binary}" DESTINATION bin)
install(FILES packaging/astrea-wallpapers.desktop DESTINATION share/applications)
