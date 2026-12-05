# Panel bring-up, touch bring-up, the LVGL-wide mutex and the overlay sync
# helper, compiled with LVGL. The port files are device-agnostic: the caller
# supplies the panel descriptors.
if(CONFIG_MIDDLEWARE_LVGL)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/lv_port_panel.c"
        "${CMAKE_CURRENT_LIST_DIR}/lv_port_touch.c"
        "${CMAKE_CURRENT_LIST_DIR}/lv_port_lvgl_mutex.c"
        "${CMAKE_CURRENT_LIST_DIR}/lv_port_overlay.c")

    # Shared SDK interface; compile only the selected version's native port.
    target_include_directories(${SDK_FIRMWARE_TARGET} BEFORE PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}")

    if(CONFIG_MIDDLEWARE_LVGL_V8)
        set(_lvgl_conf "${CMAKE_CURRENT_LIST_DIR}/lvgl8/lv_conf.h")
        set(_lvgl_conf_definition "LV_CONF_PATH=${_lvgl_conf}")
    elseif(CONFIG_MIDDLEWARE_LVGL_V9)
        set(_lvgl_conf "${CMAKE_CURRENT_LIST_DIR}/lvgl9/lv_conf.h")
        # LVGL9 includes this macro directly; LVGL8 stringifies it internally.
        set(_lvgl_conf_definition "LV_CONF_PATH=\"${_lvgl_conf}\"")
    else()
        message(FATAL_ERROR "Select an LVGL version")
    endif()
    target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE "${_lvgl_conf_definition}")

    # lv_port_touch.c / lv_port_indev.c pull im_i2c_device_t and im_input_event_t
    # through im_touch.h, so the i2c and input include dirs must be visible here.
    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${SDK_ROOT}/code/middleware/i2c/include"
        "${SDK_ROOT}/code/middleware/input/include")
endif()

if(CONFIG_MIDDLEWARE_LVGL_V8)
    include("${CMAKE_CURRENT_LIST_DIR}/lvgl8/CMakeLists.txt")
endif()

if(CONFIG_MIDDLEWARE_LVGL_V9)
    include("${CMAKE_CURRENT_LIST_DIR}/lvgl9/CMakeLists.txt")
endif()
