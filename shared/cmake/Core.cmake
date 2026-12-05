find_program(ASTREA_CORE_RUSTC rustc REQUIRED)
find_program(ASTREA_CORE_CARGO cargo REQUIRED)
set(astrea_theme_config_dir "${CMAKE_CURRENT_SOURCE_DIR}/theme/config")
set(astrea_theme_config_target "${CMAKE_BINARY_DIR}/cargo/build")
set(astrea_theme_config_archive "${astrea_theme_config_target}/release/${CMAKE_STATIC_LIBRARY_PREFIX}astrea_theme_config${CMAKE_STATIC_LIBRARY_SUFFIX}")
add_custom_command(
    OUTPUT "${astrea_theme_config_archive}"
    COMMAND "${ASTREA_CORE_CARGO}" build --locked --release --features ffi
            --manifest-path "${astrea_theme_config_dir}/Cargo.toml"
            --target-dir "${astrea_theme_config_target}"
    DEPENDS "${astrea_theme_config_dir}/Cargo.toml" "${astrea_theme_config_dir}/Cargo.lock"
            "${astrea_theme_config_dir}/src/lib.rs" "${astrea_theme_config_dir}/src/store.rs"
    COMMENT "Compiling shared Rust theme configuration"
    VERBATIM)
add_custom_target(astrea-theme-config-build DEPENDS "${astrea_theme_config_archive}")
add_library(astrea-theme-config STATIC IMPORTED GLOBAL)
set_target_properties(astrea-theme-config PROPERTIES IMPORTED_LOCATION "${astrea_theme_config_archive}")
add_dependencies(astrea-theme-config astrea-theme-config-build)
set(astrea_core_policy_source "${CMAKE_CURRENT_SOURCE_DIR}/core_policy.rs")
set(astrea_core_policy_archive "${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_STATIC_LIBRARY_PREFIX}astrea_core_policy${CMAKE_STATIC_LIBRARY_SUFFIX}")
set(astrea_core_policy_dependencies
    "${astrea_core_policy_source}"
    "${CMAKE_CURRENT_SOURCE_DIR}/icons/icon_directory_policy.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/icons/icon_theme_index.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/launch/desktop_exec.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/apps/desktop_entry.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/apps/desktop_catalog_index.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/apps/appidentity/desktop_score.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/dock/dock_config_policy.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/apps/appidentity/process_inspector.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/apps/appidentity/steam_metadata.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/apps/appidentity/wine_executable.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/../Shell/Dock/core/runtime/dock_policy.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/../Shell/Session/notifications/notification_policy.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/../Shell/Dock/core/runtime/dock_matcher.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/../Shell/AltTab/core/window_policy.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/../Shell/Session/core/context_menu_placement.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/../Shell/Session/core/context_menu_model.rs")
add_custom_command(
    OUTPUT "${astrea_core_policy_archive}"
    COMMAND "${ASTREA_CORE_RUSTC}" --edition=2024 --crate-type=staticlib
            -C panic=abort -C relocation-model=pic -O
            -o "${astrea_core_policy_archive}" "${astrea_core_policy_source}"
    DEPENDS ${astrea_core_policy_dependencies}
    COMMENT "Compiling shared Rust core policy"
    VERBATIM
)
add_custom_target(astrea-core-policy-build DEPENDS "${astrea_core_policy_archive}")
add_library(astrea-core-policy STATIC IMPORTED GLOBAL)
set_target_properties(astrea-core-policy PROPERTIES IMPORTED_LOCATION "${astrea_core_policy_archive}")
add_dependencies(astrea-core-policy astrea-core-policy-build)

# Exercise the exact policy modules used by both the desktop and SDK-only builds.
function(astrea_shared_add_core_policy_test)
    set(test_binary "${CMAKE_CURRENT_BINARY_DIR}/astrea-core-policy-test${CMAKE_EXECUTABLE_SUFFIX}")
    add_custom_command(
        OUTPUT "${test_binary}"
        COMMAND "${ASTREA_CORE_RUSTC}" --edition=2024 --test
                -o "${test_binary}" "${astrea_core_policy_source}"
        DEPENDS ${astrea_core_policy_dependencies}
        COMMENT "Compiling shared Rust core policy tests"
        VERBATIM)
    add_custom_target(astrea-core-policy-test-build ALL DEPENDS "${test_binary}")
    add_test(NAME astrea-core-policy-test COMMAND "${test_binary}")
endfunction()

add_library(astrea-shared-core STATIC
    icons/IconDirectoryPolicy.h
    icons/IconThemeCatalog.cpp
    icons/IconThemeService.cpp
    icons/FileIconProvider.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../SDK/include/AstreaSDK/IconThemeCatalog.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../SDK/include/AstreaSDK/IconThemeService.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../SDK/include/AstreaSDK/FileIconProvider.hpp"
    settings/RegionalPreferences.cpp
    settings/RegionalPreferences.hpp
    apps/DesktopEntryParser.cpp
    apps/DesktopEntryParser.hpp
    apps/DesktopEntryCatalog.cpp
    apps/DesktopEntryCatalog.hpp
    launch/ApplicationLauncher.cpp
    launch/ApplicationLauncher.hpp
    theme/ThemeController.cpp
    theme/ThemeController.hpp
    theme/Typography.cpp
    theme/Typography.hpp
    theme/SystemFontConfig.cpp
    theme/SystemFontConfig.hpp
    theme/FontconfigDpiSync.cpp
    theme/FontconfigDpiSync.hpp
    screenshot/ScreenshotConfiguration.cpp
    screenshot/ScreenshotConfiguration.hpp
    icons/AstreaIconTheme.cpp
    icons/AstreaIconTheme.hpp
    icons/IconRenderRequest.hpp
    icons/AstreaIconProvider.cpp
    icons/AstreaIconProvider.hpp
    icons/AppTileHook.cpp
    icons/AppTileHook.hpp
)

target_include_directories(astrea-shared-core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    "${CMAKE_CURRENT_SOURCE_DIR}/../SDK/include"
)
set_target_properties(astrea-shared-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(astrea-shared-core PRIVATE ASTREA_SDK_CORE_BUILD)

if(NOT MSVC)
    target_compile_options(astrea-shared-core PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(astrea-shared-core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    PRIVATE astrea-core-policy astrea-theme-config ${CMAKE_DL_LIBS}
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(astrea-shared-core INTERFACE
        "LINKER:--exclude-libs,${CMAKE_STATIC_LIBRARY_PREFIX}astrea_core_policy${CMAKE_STATIC_LIBRARY_SUFFIX}"
        "LINKER:--exclude-libs,${CMAKE_STATIC_LIBRARY_PREFIX}astrea_theme_config${CMAKE_STATIC_LIBRARY_SUFFIX}")
endif()

function(astrea_shared_enable_sanitizers target)
    if(NOT MSVC)
        set(flags)
        if(ASTREA_ENABLE_ASAN)
            list(APPEND flags address)
        endif()
        if(ASTREA_ENABLE_UBSAN)
            list(APPEND flags undefined)
        endif()
        if(flags)
            list(JOIN flags "," sanitizer_flags)
            target_compile_options(${target} PRIVATE -fsanitize=${sanitizer_flags} -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=${sanitizer_flags})
        endif()
    endif()
endfunction()

function(astrea_shared_add_theme_tokens_test)
    add_executable(astrea-motion-registry-test tests/MotionRegistryTest.cpp)
    target_compile_definitions(astrea-motion-registry-test PRIVATE ASTREA_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}")
    target_link_libraries(astrea-motion-registry-test PRIVATE astrea-shared-core astrea-shared-coreplugin Qt6::Test Qt6::Qml Qt6::Quick)
    astrea_shared_enable_sanitizers(astrea-motion-registry-test)
    add_test(NAME astrea-motion-registry-test COMMAND astrea-motion-registry-test)
    set_tests_properties(astrea-motion-registry-test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}")

    add_executable(astrea-system-fontconfig-test tests/SystemFontConfigTest.cpp)
    target_link_libraries(astrea-system-fontconfig-test PRIVATE astrea-shared-core Qt6::Test)
    astrea_shared_enable_sanitizers(astrea-system-fontconfig-test)
    add_test(NAME astrea-system-fontconfig-test COMMAND astrea-system-fontconfig-test)

    add_executable(astrea-fontconfig-dpi-sync-test tests/FontconfigDpiSyncTest.cpp)
    target_link_libraries(astrea-fontconfig-dpi-sync-test PRIVATE astrea-shared-core Qt6::Test)
    astrea_shared_enable_sanitizers(astrea-fontconfig-dpi-sync-test)
    add_test(NAME astrea-fontconfig-dpi-sync-test COMMAND astrea-fontconfig-dpi-sync-test)
    set_tests_properties(astrea-fontconfig-dpi-sync-test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME astrea-fontconfig-dpi-sync-scaled-test COMMAND astrea-fontconfig-dpi-sync-test)
    set_tests_properties(astrea-fontconfig-dpi-sync-scaled-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=2")

    add_executable(astrea-theme-tokens-test tests/ThemeTokensTest.cpp)
    target_include_directories(astrea-theme-tokens-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(astrea-theme-tokens-test PRIVATE
        ASTREA_THEME_TOKENS_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/ThemeTokens.qml"
        ASTREA_THEME_PANEL_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../themes/examples/qml-panels/qml"
        ASTREA_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}")
    target_link_libraries(astrea-theme-tokens-test PRIVATE
        astrea-shared-core astrea-shared-coreplugin Qt6::Test Qt6::Qml Qt6::Quick)
    astrea_shared_enable_sanitizers(astrea-theme-tokens-test)
    add_test(NAME astrea-theme-tokens-test COMMAND astrea-theme-tokens-test)
    add_dependencies(astrea-theme-tokens-test astrea-shared-coreplugin)
    set_tests_properties(astrea-theme-tokens-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}")
endfunction()

function(astrea_shared_add_theme_components_test)
    add_executable(astrea-theme-components-test tests/ThemeComponentsTest.cpp)
    target_include_directories(astrea-theme-components-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(astrea-theme-components-test PRIVATE astrea-shared-core Qt6::Test)
    astrea_shared_enable_sanitizers(astrea-theme-components-test)
    add_test(NAME astrea-theme-components-test COMMAND astrea-theme-components-test)
endfunction()

astrea_shared_enable_sanitizers(astrea-shared-core)

set_source_files_properties(qml/AppThemeDefault.qml qml/Motion.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
target_include_directories(astrea-shared-core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/motion")

qt_add_qml_module(astrea-shared-core
    URI Astrea.Shared
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Astrea/Shared"
    SOURCES
        motion/MotionRegistry.hpp
        motion/MotionRegistry.cpp
    QML_FILES
        qml/Motion.qml
        qml/SystemActions.js
        qml/AstreaIcon.qml
        qml/AstreaFileIcon.qml
        qml/AstreaAppIcon.qml
        qml/ThemeTokens.qml
        qml/Typography.qml
        qml/TypographyText.qml
        qml/DisplayText.qml
        qml/TitleText.qml
        qml/BodyText.qml
        qml/LabelText.qml
        qml/CaptionText.qml
        qml/MonoText.qml
        qml/ThemeComponentLoader.qml
        qml/ShellMaterialTheme.qml
        qml/ShellCard.qml
        qml/AppFrostedSurface.qml
        qml/AppVividContainer.qml
        qml/AppDot.qml
        qml/AppDots.qml
        qml/AppBackdropBlur.qml
        qml/ShellSearchField.qml
        qml/ShellActionGlyph.qml
        qml/ShellAvatar.qml
        qml/ShellActionPopup.qml
        qml/ShellAppEntryIcon.qml
        qml/ShellAppHover.qml
        qml/ShellReorderDrag.qml
        qml/ShellReorderModel.qml
        qml/ShellReorderGhost.qml
        qml/ShellAppFolderIcon.qml
        qml/ShellActionItem.qml
        qml/ShellAppRow.qml
        qml/ShellAppTile.qml
        qml/ShellCheckBadge.qml
        qml/ShellStatusChip.qml
        qml/AppTheme.qml
        qml/AppThemeDefault.qml
        qml/AppPressTint.qml
        qml/AppFocusRing.qml
        qml/AppEdgeHighlight.qml
        qml/AppSurfaceShadow.qml
        qml/AppChevron.qml
        qml/AppCheckGlyph.qml
        qml/AppButton.qml
        qml/AppSearchField.qml
        qml/AppSectionHeader.qml
        qml/AppFormCard.qml
        qml/AppNavItem.qml
        qml/AppSidebarFrame.qml
        qml/AppWindowFrame.qml
        qml/AppWindowControls.qml
        qml/AppSelect.qml
        qml/AppSearchableSelect.qml
        qml/AppToggle.qml
        qml/AppSlider.qml
        qml/AppTextField.qml
        qml/AppButtonCapsule.qml
        qml/AppFloatingButton.qml
        qml/AppDualButton.qml
        qml/AppHoverTooltip.qml
        qml/AppContextMenu.qml
        qml/AppContextMenuAction.qml
        qml/AppContextMenuDivider.qml
        qml/AppEmptyState.qml
        qml/AppStatusDot.qml
        qml/AppSettingRow.qml
        qml/AppPageHeader.qml
        qml/AppDivider.qml
        qml/AppDisplayLabel.qml
        qml/AppTextLabel.qml
        qml/AppDialog.qml
        qml/AppActionMenu.qml
        qml/ShellActionMenuCard.qml
)

qt_add_resources(astrea-shared-core astrea_window_controls
    PREFIX "/astrea/window-controls" BASE assets/window-controls
    FILES
        assets/window-controls/MacTahoe-Dark/theme.json
        assets/window-controls/MacTahoe-Dark/assets/close-active.svg
        assets/window-controls/MacTahoe-Dark/assets/close-hover-active.svg
        assets/window-controls/MacTahoe-Dark/assets/close-hover-inactive.svg
        assets/window-controls/MacTahoe-Dark/assets/close-inactive.svg
        assets/window-controls/MacTahoe-Dark/assets/maximize-active.svg
        assets/window-controls/MacTahoe-Dark/assets/maximize-hover-active.svg
        assets/window-controls/MacTahoe-Dark/assets/maximize-hover-inactive.svg
        assets/window-controls/MacTahoe-Dark/assets/maximize-inactive.svg
        assets/window-controls/MacTahoe-Dark/assets/minimize-active.svg
        assets/window-controls/MacTahoe-Dark/assets/minimize-hover-active.svg
        assets/window-controls/MacTahoe-Dark/assets/minimize-hover-inactive.svg
        assets/window-controls/MacTahoe-Dark/assets/minimize-inactive.svg
        assets/window-controls/MacTahoe-Dark/assets/restore-active.svg
        assets/window-controls/MacTahoe-Dark/assets/restore-hover-active.svg
)

qt_add_resources(astrea-shared-core astrea_motion_defaults
    PREFIX "/astrea/motion" BASE motion FILES motion/defaults.json)

set_target_properties(astrea-shared-coreplugin PROPERTIES POSITION_INDEPENDENT_CODE ON)

qt_add_shaders(astrea-shared-core astrea_shared_core_shaders
    PREFIX "/shaders"
    BASE qml/shaders
    FILES
        qml/shaders/rounded_icon.frag
        qml/shaders/frosted_surface.frag
        qml/shaders/vivid_container.frag
        qml/shaders/backdrop_gaussian.frag
)

