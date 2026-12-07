# KWS real-time microphone sample.

if(NOT CONFIG_COMPONENT_ALGORITHM_KWS_KIRA)
    message(FATAL_ERROR
        "KWS real-time sample requires CONFIG_COMPONENT_ALGORITHM_KWS_KIRA=y")
endif()

if(NOT CONFIG_BOARD_G32S107_EVB OR NOT CONFIG_MIDDLEWARE_MSC)
    message(FATAL_ERROR
        "KWS real-time sample requires CONFIG_BOARD_G32S107_EVB=y and "
        "CONFIG_MIDDLEWARE_MSC=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../include")
