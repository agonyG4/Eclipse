# Astrea file index: a pure Rust daemon (astrea-indexd) and its command-line
# client (astrea-index). Cargo builds both; this target only orders,
# tests and installs them.
find_program(ASTREA_CARGO cargo REQUIRED)

set(_astrea_index_cargo_dir "${CMAKE_CURRENT_BINARY_DIR}/cargo")
set(_astrea_index_binaries
    "${_astrea_index_cargo_dir}/release/astrea-indexd"
    "${_astrea_index_cargo_dir}/release/astrea-index")

add_custom_target(astrea-index ALL
    COMMAND "${CMAKE_COMMAND}" -E env
        "CARGO_TARGET_DIR=${_astrea_index_cargo_dir}"
        "${ASTREA_CARGO}" build --release --locked
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    BYPRODUCTS ${_astrea_index_binaries}
    COMMENT "Building astrea-indexd and astrea-index (Rust)"
    USES_TERMINAL
    VERBATIM
)

if(BUILD_TESTING AND ASTREA_BUILD_TESTS)
    add_test(NAME astrea-index-rust-tests
        COMMAND "${CMAKE_COMMAND}" -E env
            "CARGO_TARGET_DIR=${_astrea_index_cargo_dir}"
            "${ASTREA_CARGO}" test --release --locked
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

install(PROGRAMS ${_astrea_index_binaries} DESTINATION bin)
install(FILES packaging/astrea-indexd.service DESTINATION share/systemd/user)
install(FILES packaging/org.astrea.Index.service DESTINATION share/dbus-1/services)
