set(ASTREA_BAR_QML_FILES
    "${CMAKE_CURRENT_LIST_DIR}/../qml/surfaces/ReserveSurface.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/surfaces/LauncherSurface.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/surfaces/StatusSurface.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/tray/Tray.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/tray/TrayContextMenu.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/tray/TrayMenuCard.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/tray/TrayTooltipSurface.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/surfaces/PopupOverlaySurface.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/menus/AstreaMenu.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/popups/NetworkPopup.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/popups/BluetoothPopup.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/popups/VolumePopup.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/popups/MicrophonePopup.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/popups/DisplayPopup.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/menus/BarContextMenu.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/editing/EditMenuBarGallery.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/ShellBarTheme.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/BarSegment.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/IndicatorButton.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/StatusItemLayout.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/TopbarIndicator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/BarIcon.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/WorkspaceStrip.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/indicators/Clock.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/MenuAction.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/MenuItem.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/MenuSeparator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/PopupHeader.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/PopupLevelSlider.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/AudioDeviceList.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/PopupCard.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/editing/EditItemIcon.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/editing/MenuBarItemPreview.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/editing/BarDropMarker.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/indicators/WorkspaceIndicator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/indicators/NetworkIndicator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/indicators/BluetoothIndicator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/indicators/VolumeIndicator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/indicators/MicrophoneIndicator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/indicators/DisplayIndicator.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/VolumeStateIcon.qml"
    "${CMAKE_CURRENT_LIST_DIR}/../qml/components/AppleIcon.qml"
)
set(ASTREA_BAR_RESOURCES
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/wifi.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/wifi-off.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/wired.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/bluetooth.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/bluetooth-off.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/volume-high.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/volume-low.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/volume-muted.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/search.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/about.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/settings.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/force-quit.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/lock.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/power.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/download.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/upload.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/refresh.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/chevron.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/check.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/radio.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/headphones.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/phone.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/monitor.svg"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/astrea.png"
)

# Generated Lucide SVG weight resources.
set(ASTREA_BAR_LUCIDE_WEIGHT_NAMES ultralight thin light regular medium semibold bold heavy black)
set(ASTREA_BAR_LUCIDE_ICON_KEYS wifi wifi-off wired bluetooth bluetooth-off volume-high volume-low volume-muted search about settings force-quit lock power download upload refresh chevron check radio headphones phone monitor)
foreach(weight IN LISTS ASTREA_BAR_LUCIDE_WEIGHT_NAMES)
    foreach(icon IN LISTS ASTREA_BAR_LUCIDE_ICON_KEYS)
        set(icon_file "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/weights/${weight}/${icon}.svg")
        set_source_files_properties("${icon_file}"
            PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/weights/${weight}/${icon}.svg")
        list(APPEND ASTREA_BAR_RESOURCES "${icon_file}")
    endforeach()
endforeach()

set_source_files_properties(${ASTREA_BAR_QML_FILES} ${ASTREA_BAR_RESOURCES}
    PROPERTIES QT_RESOURCE_PREFIX "/qt/qml/Astrea/Shell")
foreach(qml_file IN LISTS ASTREA_BAR_QML_FILES)
    file(RELATIVE_PATH qml_path "${CMAKE_CURRENT_LIST_DIR}/../qml" "${qml_file}")
    set_source_files_properties("${qml_file}" PROPERTIES QT_RESOURCE_ALIAS "Bar/qml/${qml_path}")
endforeach()
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/wifi.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/wifi.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/wifi-off.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/wifi-off.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/wired.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/wired.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/bluetooth.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/bluetooth.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/bluetooth-off.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/bluetooth-off.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/volume-high.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/volume-high.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/volume-low.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/volume-low.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/volume-muted.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/volume-muted.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/search.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/search.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/about.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/about.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/settings.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/settings.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/force-quit.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/force-quit.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/lock.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/lock.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/power.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/power.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/download.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/download.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/upload.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/upload.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/refresh.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/refresh.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/chevron.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/chevron.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/check.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/check.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/radio.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/radio.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/headphones.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/headphones.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/phone.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/phone.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/lucide/monitor.svg"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/icons/lucide/monitor.svg")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../assets/astrea.png"
    PROPERTIES QT_RESOURCE_ALIAS "Bar/assets/astrea.png")

function(astrea_add_bar_qml_resources target)
    qt_add_resources(${target} astrea_bar_resources
        PREFIX "/qt/qml/Astrea/Shell"
        FILES ${ASTREA_BAR_QML_FILES} ${ASTREA_BAR_RESOURCES}
    )
endfunction()
