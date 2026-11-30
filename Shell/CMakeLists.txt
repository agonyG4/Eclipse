cmake_minimum_required(VERSION 3.24)

set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Qml Quick Network Core5Compat DBus)

function(shell_enable_sanitizers target)
    if(MSVC)
        return()
    endif()

    set(flags)
    if(ASTREA_ENABLE_ASAN)
        list(APPEND flags address)
    endif()
    if(ASTREA_ENABLE_UBSAN)
        list(APPEND flags undefined)
    endif()
    if(flags)
        list(JOIN flags "," sanitizer_flags)
        target_compile_options(${target} PRIVATE -fsanitize=${sanitizer_flags}
                                                  -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=${sanitizer_flags})
    endif()
endfunction()

add_library(astrea-shell-runtime STATIC
    Session/core/ContextMenuController.cpp
    Session/core/ContextMenuController.hpp
    Session/core/ContextMenuModel.cpp
    Session/core/ContextMenuModel.hpp
    Session/core/ContextMenuPlacement.cpp
    Session/core/ContextMenuPlacement.hpp
    Session/core/ContextMenuProviders.cpp
    Session/core/ContextMenuProviders.hpp
    Session/core/ContextMenuSurfaceMapping.cpp
    Session/core/ContextMenuSurfaceMapping.hpp
    Session/core/ContextMenuSurfacePolicy.cpp
    Session/core/ContextMenuSurfacePolicy.hpp
    Session/notifications/MicrophonePermissionPrompt.cpp
    Session/notifications/MicrophonePermissionPrompt.hpp
    Session/notifications/NotificationService.cpp
    Session/notifications/NotificationService.hpp
    Session/runtime/ShellRuntime.cpp
    Session/runtime/ShellRuntime.hpp
    Session/platform/shortcut/ShellShortcutDispatcher.cpp
    Session/platform/shortcut/ShellShortcutDispatcher.hpp
    Session/screenshot/ScreenshotController.cpp
    Session/screenshot/ScreenshotController.hpp
    Session/windowpreview/DockWindowPreviewService.cpp
    Session/windowpreview/DockWindowPreviewService.hpp
    Session/overview/OverviewController.cpp
    Session/overview/OverviewController.hpp
    Session/startmenu/StartMenuController.cpp
    Session/startmenu/StartMenuController.hpp
    Session/screenshot/ScreenshotUiBarrier.cpp
    Session/screenshot/ScreenshotUiBarrier.hpp
    Session/platform/ipc/ShellIpcServer.cpp
    Session/platform/ipc/ShellIpcServer.hpp
    Session/services/SpatialAudioConfigWatcher.cpp
    Session/services/SpatialAudioConfigWatcher.hpp
)

target_include_directories(astrea-shell-runtime PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Session"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock"
    "${CMAKE_CURRENT_SOURCE_DIR}/Spotlight"
    "${CMAKE_CURRENT_SOURCE_DIR}/AltTab"
)

target_link_libraries(astrea-shell-runtime PUBLIC
    astrea-dock-runtime
    astrea-bar-core
    astrea-alttab-core
    astrea-paper-core
    astrea-shared-core
    astrea-shared-appidentity
    astrea-shared-statusnotifier
    astrea-shared-system
    astrea-shared-typhon
    astrea-shared-layer-shell
    astrea-shared-wayland-effects
    astrea-spotlight-runtime
)
target_link_libraries(astrea-shell-runtime PRIVATE astrea-dock-typhon Qt6::DBus)
target_compile_definitions(astrea-shell-runtime PRIVATE
    ASTREA_NOTIFICATION_SERVER_VERSION="${CMAKE_PROJECT_VERSION}")
shell_enable_sanitizers(astrea-shell-runtime)

qt_add_executable(astrea-shell
    Session/app/main.cpp
    Session/app/AstreaShellApplication.cpp
    Session/app/ScreenshotSurfaces.cpp
    Session/app/OverviewSurfaces.cpp
    Session/app/StartMenuSurfaces.cpp
    Session/app/NotificationSurfaces.cpp
    Session/app/AstreaShellApplication.hpp
    Session/platform/wayland/ContextMenuSurfaceBundle.cpp
    Session/platform/wayland/ContextMenuSurfaceBundle.hpp
    Session/platform/wayland/ContextMenuSurfaceManager.cpp
    Session/platform/wayland/ContextMenuSurfaceManager.hpp
    Session/screenshot/ScreenshotImageProvider.cpp
    Session/screenshot/ScreenshotImageProvider.hpp
    Session/windowpreview/DockWindowPreviewImageProvider.cpp
    Session/windowpreview/DockWindowPreviewImageProvider.hpp
    Session/screenshot/ScreenshotInputRegionBridge.cpp
    Session/screenshot/ScreenshotInputRegionBridge.hpp
)
target_include_directories(astrea-shell PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Session"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock"
    "${CMAKE_CURRENT_SOURCE_DIR}/Spotlight"
    "${CMAKE_CURRENT_SOURCE_DIR}/AltTab"
)
target_link_libraries(astrea-shell PRIVATE
    astrea-shell-runtime
    astrea-dock-wayland
    astrea-bar-wayland
    astrea-spotlight-wayland
    astrea-shared-coreplugin
    astrea-shared-app-tiles
    astrea-shared-system-qtplugin
    astrea-shared-system-qt
    astrea_system_backend
    astrea-shared-wayland-effects
    astrea-shared-wayland-effectsplugin
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Core5Compat
)
shell_enable_sanitizers(astrea-shell)

include("${CMAKE_CURRENT_SOURCE_DIR}/Topbar/cmake/BarResources.cmake")

set(_shell_qml_files
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/Main.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockPanel.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockPanelLayout.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockInputRegion.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockChromeShadow.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockAppDelegate.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarPanel.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarStatusArea.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarLayout.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTooltipSurface.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTooltipTimer.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockHoverPresentation.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTrashTile.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockWindowPreviewSurface.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedWindowTile.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedSlots.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizeAnchors.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedTearOut.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedWindowDelegate.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTooltipBubble.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockFrostedGlass.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockUnreadBadge.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/Main.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/components/AltTabPanel.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/components/AltTabWindowDelegate.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/components/AstreaAppIcon.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/Main.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/SpotlightPanel.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/SpotlightResultsList.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/SpotlightWeatherChip.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/AstreaAppIcon.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/notifications/NotificationSurface.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewBackdrop.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewChrome.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewMenu.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/Main.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartFormat.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/WindowsMenuPlacement.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartMenuPalette.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartFolderPanel.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartSearchExtras.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/LauncherMenu.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/LaunchpadMenu.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/Windows10Menu.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/Windows11Menu.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotOverlay.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotThumbnail.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotPreview.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/../shared/qml/ScreenshotVisual.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuCard.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuItem.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuSeparator.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextSubmenu.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ShellMenuTheme.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuView.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/DesktopInteractionSurface.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuOverlaySurface.qml"
)
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/Main.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/Main.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockPanel.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockPanel.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockPanelLayout.js"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockPanelLayout.js")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockInputRegion.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockInputRegion.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockChromeShadow.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockChromeShadow.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockAppDelegate.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockAppDelegate.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarPanel.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/TaskbarPanel.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarLayout.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/TaskbarLayout.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarStatusArea.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/TaskbarStatusArea.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTooltipSurface.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockTooltipSurface.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTooltipTimer.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockTooltipTimer.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockHoverPresentation.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockHoverPresentation.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTrashTile.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockTrashTile.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockWindowPreviewSurface.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockWindowPreviewSurface.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedWindowTile.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockMinimizedWindowTile.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedSlots.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockMinimizedSlots.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizeAnchors.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockMinimizeAnchors.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedTearOut.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockMinimizedTearOut.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockMinimizedWindowDelegate.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockMinimizedWindowDelegate.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTooltipBubble.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockTooltipBubble.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockFrostedGlass.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockFrostedGlass.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockUnreadBadge.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Dock/qml/components/DockUnreadBadge.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/Main.qml"
    PROPERTIES QT_RESOURCE_ALIAS "AltTab/qml/Main.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/components/AltTabPanel.qml"
    PROPERTIES QT_RESOURCE_ALIAS "AltTab/qml/components/AltTabPanel.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/components/AltTabWindowDelegate.qml"
    PROPERTIES QT_RESOURCE_ALIAS "AltTab/qml/components/AltTabWindowDelegate.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/AltTab/qml/components/AstreaAppIcon.qml"
    PROPERTIES QT_RESOURCE_ALIAS "AltTab/qml/components/AstreaAppIcon.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/Main.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Spotlight/qml/Main.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/SpotlightPanel.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Spotlight/qml/components/SpotlightPanel.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/SpotlightResultsList.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Spotlight/qml/components/SpotlightResultsList.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/SpotlightWeatherChip.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Spotlight/qml/components/SpotlightWeatherChip.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Spotlight/qml/components/AstreaAppIcon.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Spotlight/qml/components/AstreaAppIcon.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/notifications/NotificationSurface.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Notifications/NotificationSurface.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewBackdrop.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Overview/OverviewBackdrop.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewChrome.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Overview/OverviewChrome.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewMenu.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Overview/OverviewMenu.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/Main.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/Main.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartFormat.js"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/components/StartFormat.js")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/WindowsMenuPlacement.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/components/WindowsMenuPlacement.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartMenuPalette.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/components/StartMenuPalette.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartFolderPanel.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/components/StartFolderPanel.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartSearchExtras.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/components/StartSearchExtras.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/LauncherMenu.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/styles/LauncherMenu.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/LaunchpadMenu.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/styles/LaunchpadMenu.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/Windows10Menu.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/styles/Windows10Menu.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/Windows11Menu.qml"
    PROPERTIES QT_RESOURCE_ALIAS "StartMenu/qml/styles/Windows11Menu.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotOverlay.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Screenshot/ScreenshotOverlay.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotThumbnail.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Screenshot/ScreenshotThumbnail.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotPreview.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Screenshot/ScreenshotPreview.qml")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/../shared/qml/ScreenshotVisual.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Screenshot/ScreenshotVisual.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuCard.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/ContextMenuCard.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuItem.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/ContextMenuItem.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuSeparator.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/ContextMenuSeparator.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextSubmenu.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/ContextSubmenu.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ShellMenuTheme.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/ShellMenuTheme.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuView.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/ContextMenuView.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/DesktopInteractionSurface.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/DesktopInteractionSurface.qml")
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuOverlaySurface.qml"
    PROPERTIES QT_RESOURCE_ALIAS "ContextMenu/qml/ContextMenuOverlaySurface.qml")
qt_add_qml_module(astrea-shell
    URI Astrea.Shell
    VERSION 1.0
    IMPORT_PATH "${CMAKE_BINARY_DIR}"
    QML_FILES ${_shell_qml_files}
)
astrea_add_bar_qml_resources(astrea-shell)
qt_import_qml_plugins(astrea-shell)

if(BUILD_TESTING AND ASTREA_BUILD_TESTS)
    find_package(Qt6 6.6 REQUIRED COMPONENTS Test)
    find_program(ASTREA_DBUS_RUN_SESSION dbus-run-session)
    if(ASTREA_DBUS_RUN_SESSION)
        add_executable(notification-service-test Session/tests/NotificationServiceTest.cpp)
        qt_add_resources(notification-service-test astrea_notification_test_resources
            PREFIX "/qt/qml/Astrea/Shell"
            FILES ${CMAKE_CURRENT_SOURCE_DIR}/Session/notifications/NotificationSurface.qml
        )
        target_link_libraries(notification-service-test PRIVATE
            astrea-shell-runtime astrea-shared-coreplugin
            astrea-shared-wayland-effects astrea-shared-wayland-effectsplugin
            Qt6::DBus Qt6::Quick Qt6::Test
        )
        shell_enable_sanitizers(notification-service-test)
        add_test(NAME notification-service-test
            COMMAND "${ASTREA_DBUS_RUN_SESSION}" -- $<TARGET_FILE:notification-service-test>)
        set_tests_properties(notification-service-test PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    endif()
    add_executable(context-menu-qml-smoke-test
        Session/tests/ContextMenuQmlSmokeTest.cpp
    )
    qt_add_resources(context-menu-qml-smoke-test astrea_context_menu_test_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuCard.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuItem.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuSeparator.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextSubmenu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ShellMenuTheme.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuView.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuOverlaySurface.qml
            ${ASTREA_BAR_QML_FILES}
    )
    target_include_directories(context-menu-qml-smoke-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(context-menu-qml-smoke-test PRIVATE
        astrea-shell-runtime
        astrea-shared-coreplugin
        astrea-shared-wayland-effects
        astrea-shared-wayland-effectsplugin
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
    )
    shell_enable_sanitizers(context-menu-qml-smoke-test)
    add_test(NAME context-menu-qml-smoke-test COMMAND context-menu-qml-smoke-test)

    add_executable(screenshot-overlay-qml-smoke-test
        Session/tests/ScreenshotOverlayQmlSmokeTest.cpp
        Session/screenshot/ScreenshotImageProvider.cpp
    )
    qt_add_resources(screenshot-overlay-qml-smoke-test astrea_screenshot_overlay_test_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotOverlay.qml
    )
    target_include_directories(screenshot-overlay-qml-smoke-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(screenshot-overlay-qml-smoke-test PRIVATE
        astrea-shell-runtime
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
    )
    shell_enable_sanitizers(screenshot-overlay-qml-smoke-test)
    add_test(NAME screenshot-overlay-qml-smoke-test COMMAND screenshot-overlay-qml-smoke-test)

    add_executable(overview-qml-smoke-test
        Session/tests/OverviewQmlSmokeTest.cpp
    )
    qt_add_resources(overview-qml-smoke-test astrea_overview_test_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewBackdrop.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewChrome.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/overview/OverviewMenu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuCard.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuItem.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuSeparator.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextSubmenu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ShellMenuTheme.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuView.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuOverlaySurface.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/DockTooltipBubble.qml
    )
    target_include_directories(overview-qml-smoke-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(overview-qml-smoke-test PRIVATE
        astrea-shell-runtime
        astrea-shared-coreplugin
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
        astrea-dock-runtime
        astrea-shared-wayland-effects astrea-shared-wayland-effectsplugin
    )
    shell_enable_sanitizers(overview-qml-smoke-test)
    add_test(NAME overview-qml-smoke-test COMMAND overview-qml-smoke-test)

    add_executable(screenshot-ui-barrier-test
        Session/tests/ScreenshotUiBarrierTest.cpp
    )
    target_include_directories(screenshot-ui-barrier-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(screenshot-ui-barrier-test PRIVATE
        astrea-shell-runtime
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
    )
    shell_enable_sanitizers(screenshot-ui-barrier-test)
    add_test(NAME screenshot-ui-barrier-test COMMAND screenshot-ui-barrier-test)
    set_tests_properties(screenshot-ui-barrier-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(screenshot-thumbnail-qml-test
        Session/tests/ScreenshotThumbnailQmlTest.cpp
        Session/screenshot/ScreenshotImageProvider.cpp
        Session/screenshot/ScreenshotInputRegionBridge.cpp
    )
    qt_add_resources(screenshot-thumbnail-qml-test astrea_screenshot_thumbnail_test_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotThumbnail.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/screenshot/ScreenshotPreview.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/../shared/qml/ScreenshotVisual.qml
    )
    target_include_directories(screenshot-thumbnail-qml-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(screenshot-thumbnail-qml-test PRIVATE
        astrea-shell-runtime astrea-shared-coreplugin
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
    )
    qt_import_qml_plugins(screenshot-thumbnail-qml-test)
    shell_enable_sanitizers(screenshot-thumbnail-qml-test)
    add_test(NAME screenshot-thumbnail-qml-test COMMAND screenshot-thumbnail-qml-test)
    set_tests_properties(screenshot-thumbnail-qml-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}")

    add_executable(context-menu-qml-interaction-test
        Session/tests/ContextMenuQmlInteractionTest.cpp
    )
    qt_add_resources(context-menu-qml-interaction-test astrea_context_menu_interaction_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuCard.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuItem.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuSeparator.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextSubmenu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ShellMenuTheme.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuView.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuOverlaySurface.qml
            ${ASTREA_BAR_QML_FILES}
    )
    target_include_directories(context-menu-qml-interaction-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(context-menu-qml-interaction-test PRIVATE
        astrea-shell-runtime
        astrea-shared-coreplugin
        astrea-shared-system-qtplugin
        astrea-shared-system-qt
        astrea_system_backend
        astrea-shared-wayland-effects
        astrea-shared-wayland-effectsplugin
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
    )
    qt_import_qml_plugins(context-menu-qml-interaction-test)
    shell_enable_sanitizers(context-menu-qml-interaction-test)
    add_test(NAME context-menu-qml-interaction-test COMMAND context-menu-qml-interaction-test)
    set_tests_properties(
        context-menu-qml-smoke-test screenshot-overlay-qml-smoke-test context-menu-qml-interaction-test
        PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}"
    )
endif()

install(TARGETS astrea-shell RUNTIME DESTINATION bin)
install(FILES Session/packaging/systemd/astrea-shell.service DESTINATION share/systemd/user)
install(PROGRAMS Session/tools/astrea-migrate-shell-systemd DESTINATION bin)

if(BUILD_TESTING AND ASTREA_BUILD_TESTS)
    find_package(Qt6 6.6 REQUIRED COMPONENTS Test)
    add_executable(shell-runtime-test
        Session/tests/ShellRuntimeTest.cpp
    )
    target_include_directories(shell-runtime-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(shell-runtime-test PRIVATE
        astrea-shell-runtime
        Qt6::Test
    )
    shell_enable_sanitizers(shell-runtime-test)
    add_test(NAME shell-runtime-test COMMAND shell-runtime-test)

    add_executable(taskbar-qml-test Session/tests/TaskbarQmlTest.cpp)
    astrea_add_bar_qml_resources(taskbar-qml-test)
    qt_add_resources(taskbar-qml-test astrea_taskbar_test_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarPanel.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarStatusArea.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Dock/qml/components/TaskbarLayout.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartFormat.js
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/WindowsMenuPlacement.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartMenuPalette.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartFolderPanel.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/components/StartSearchExtras.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/LauncherMenu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/LaunchpadMenu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/Windows10Menu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/startmenu/qml/styles/Windows11Menu.qml
    )
    target_include_directories(taskbar-qml-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}")
    target_link_libraries(taskbar-qml-test PRIVATE
        astrea-shell-runtime astrea-shared-coreplugin
        astrea-shared-system-qtplugin astrea-shared-wayland-effectsplugin
        astrea-shared-system-qt astrea_system_backend
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test)
    qt_import_qml_plugins(taskbar-qml-test)
    shell_enable_sanitizers(taskbar-qml-test)
    add_test(NAME taskbar-qml-test COMMAND taskbar-qml-test)
    set_tests_properties(taskbar-qml-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}")

    add_executable(context-menu-test
        Session/tests/ContextMenuTest.cpp
    )
    target_include_directories(context-menu-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(context-menu-test PRIVATE
        astrea-shell-runtime
        Qt6::Test
    )
    shell_enable_sanitizers(context-menu-test)
    add_test(NAME context-menu-test COMMAND context-menu-test)

    add_executable(context-menu-surface-manager-test
        Session/tests/ContextMenuSurfaceManagerTest.cpp
        Session/platform/wayland/ContextMenuSurfaceBundle.cpp
        Session/platform/wayland/ContextMenuSurfaceBundle.hpp
        Session/platform/wayland/ContextMenuSurfaceManager.cpp
        Session/platform/wayland/ContextMenuSurfaceManager.hpp
    )
    qt_add_resources(context-menu-surface-manager-test astrea_context_menu_surface_manager_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuCard.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuItem.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuSeparator.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextSubmenu.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ShellMenuTheme.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuView.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/DesktopInteractionSurface.qml
            ${CMAKE_CURRENT_SOURCE_DIR}/Session/qml/contextmenu/ContextMenuOverlaySurface.qml
            ${ASTREA_BAR_QML_FILES}
    )
    target_include_directories(context-menu-surface-manager-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_CURRENT_SOURCE_DIR}/Topbar"
    )
    target_link_libraries(context-menu-surface-manager-test PRIVATE
        astrea-shell-runtime
        astrea-shared-coreplugin
        astrea-shared-wayland-effects
        astrea-shared-wayland-effectsplugin
        Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test
    )
    qt_import_qml_plugins(context-menu-surface-manager-test)
    shell_enable_sanitizers(context-menu-surface-manager-test)
    add_test(NAME context-menu-surface-manager-test COMMAND context-menu-surface-manager-test)

    add_executable(shell-ipc-test
        Session/tests/ShellIpcTest.cpp
    )
    target_include_directories(shell-ipc-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(shell-ipc-test PRIVATE
        astrea-shell-runtime
        Qt6::Test
    )
    shell_enable_sanitizers(shell-ipc-test)
    add_test(NAME shell-ipc-test COMMAND shell-ipc-test)

    add_executable(shell-shortcut-dispatcher-test
        Session/tests/ShellShortcutDispatcherTest.cpp
    )
    target_include_directories(shell-shortcut-dispatcher-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_sources(shell-shortcut-dispatcher-test PRIVATE
        AltTab/platform/compositor/FakeBackend.cpp
    )
    target_link_libraries(shell-shortcut-dispatcher-test PRIVATE
        astrea-shell-runtime
        Qt6::Test
    )
    shell_enable_sanitizers(shell-shortcut-dispatcher-test)
    add_test(NAME shell-shortcut-dispatcher-test COMMAND shell-shortcut-dispatcher-test)

    add_executable(screenshot-controller-test
        Session/tests/ScreenshotControllerTest.cpp
    )
    target_include_directories(screenshot-controller-test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Session"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(screenshot-controller-test PRIVATE
        astrea-shell-runtime
        Qt6::Gui Qt6::Test
    )
    shell_enable_sanitizers(screenshot-controller-test)
    add_test(NAME screenshot-controller-test COMMAND screenshot-controller-test)
    set_tests_properties(screenshot-controller-test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    if(ASTREA_TYPHON_WAYLAND_AVAILABLE AND ASTREA_WAYLAND_SERVER_FOUND)
        add_executable(shell-unified-runtime-integration-test
            Session/tests/ShellUnifiedRuntimeIntegrationTest.cpp
            "${CMAKE_BINARY_DIR}/shared/generated/typhon/astrea-toplevel-management-v1-server-protocol.c"
            "${CMAKE_BINARY_DIR}/shared/generated/typhon/astrea-shortcuts-v1-server-protocol.c"
            "${CMAKE_BINARY_DIR}/shared/generated/typhon/astrea-shell-auth-v1-server-protocol.c"
        )
        target_include_directories(shell-unified-runtime-integration-test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/Session"
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${CMAKE_CURRENT_SOURCE_DIR}/.."
            "${CMAKE_CURRENT_BINARY_DIR}/../shared/generated/typhon"
        )
        target_link_libraries(shell-unified-runtime-integration-test PRIVATE
            astrea-shell-runtime
            Qt6::Test
            PkgConfig::ASTREA_WAYLAND_SERVER
        )
        shell_enable_sanitizers(shell-unified-runtime-integration-test)
        add_test(NAME shell-unified-runtime-integration-test
                 COMMAND shell-unified-runtime-integration-test)
    else()
        add_test(NAME shell-unified-runtime-integration-test
            COMMAND ${CMAKE_COMMAND} -E echo
                    "SKIPPED: Wayland client/server development files are unavailable")
        set_tests_properties(shell-unified-runtime-integration-test PROPERTIES
            SKIP_REGULAR_EXPRESSION "SKIPPED")
    endif()

    add_test(NAME shell-systemd-migration-test
             COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/Session/tools/test-systemd-migration.sh")
    add_test(NAME shell-resource-measurement-test
             COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/Session/tools/test-resource-measurement.sh")

    add_test(NAME legacy-dock-daemon-guard COMMAND $<TARGET_FILE:astrea-dock> --daemon)
    add_test(NAME legacy-alttab-daemon-guard COMMAND $<TARGET_FILE:astrea-alt-tab> --daemon)
    add_test(NAME legacy-spotlight-daemon-guard COMMAND $<TARGET_FILE:astrea-spotlight> --daemon)
    set_tests_properties(
        legacy-dock-daemon-guard legacy-alttab-daemon-guard legacy-spotlight-daemon-guard
        PROPERTIES WILL_FAIL TRUE TIMEOUT 2
    )

    if(ASTREA_ENABLE_ASAN)
        set_tests_properties(
            legacy-dock-daemon-guard legacy-alttab-daemon-guard legacy-spotlight-daemon-guard
            PROPERTIES TIMEOUT 10
        )
    endif()

    if(ASTREA_ENABLE_ASAN)
        set_tests_properties(
            shell-runtime-test shell-ipc-test shell-shortcut-dispatcher-test
            shell-unified-runtime-integration-test
            PROPERTIES
            ENVIRONMENT
                "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/Shell/AltTab/lsan.supp:print_suppressions=0;ASAN_OPTIONS=detect_leaks=1:halt_on_error=1;UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1"
        )
    endif()
endif()

install(FILES Session/packaging/wireplumber/astrea-microphone.lua
    DESTINATION share/wireplumber/scripts)
install(FILES Session/packaging/wireplumber/90-astrea-microphone.conf
    DESTINATION share/astrea/wireplumber)
