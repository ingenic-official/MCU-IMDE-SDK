# System settings: pages, service glue, icons (/fs) and persisted JSON (/data).
set(_app_setting_sources
    "${CMAKE_CURRENT_LIST_DIR}/im_setting_app.c"
    "${CMAKE_CURRENT_LIST_DIR}/config/im_setting_cfg.c"
    "${CMAKE_CURRENT_LIST_DIR}/config/im_setting_system.c"
    "${CMAKE_CURRENT_LIST_DIR}/config/im_setting_volume.c"
    "${CMAKE_CURRENT_LIST_DIR}/time/im_setting_time.c")
set(_app_setting_includes
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/config"
    "${CMAKE_CURRENT_LIST_DIR}/time"
    "${CMAKE_CURRENT_LIST_DIR}/ui")

if(CONFIG_APPLICATION_SETTING_PAGE)
    list(APPEND _app_setting_sources
        "${CMAKE_CURRENT_LIST_DIR}/ui/im_setting_ui.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui/im_setting_ui_common.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui/im_setting_ui_custom.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui/im_setting_ui_time.c")
endif()

if(CONFIG_APPLICATION_SERVICES_WIFI)
    list(APPEND _app_setting_sources
        "${CMAKE_CURRENT_LIST_DIR}/ui/im_setting_ui_net.c"
        "${CMAKE_CURRENT_LIST_DIR}/net/wifi/im_setting_wifi.c")
    list(APPEND _app_setting_includes
        "${CMAKE_CURRENT_LIST_DIR}/net/wifi")
endif()

if(CONFIG_APPLICATION_SERVICES_BLE)
    list(APPEND _app_setting_sources
        "${CMAKE_CURRENT_LIST_DIR}/ui/im_setting_ui_bluetooth.c"
        "${CMAKE_CURRENT_LIST_DIR}/net/ble/im_setting_ble.c")
    list(APPEND _app_setting_includes
        "${CMAKE_CURRENT_LIST_DIR}/net/ble")
endif()

if(CONFIG_APPLICATION_SERVICES_UPGRADE)
    list(APPEND _app_setting_sources
        "${CMAKE_CURRENT_LIST_DIR}/ui/im_setting_ui_upgrade.c")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${_app_setting_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    ${_app_setting_includes})

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
