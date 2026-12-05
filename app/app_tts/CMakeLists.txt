file(GLOB _app_tts_sources
    "${CMAKE_CURRENT_LIST_DIR}/src/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/*.c")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${_app_tts_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/ui/include")

set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/src/im_tts_alg.c" APPEND PROPERTY INCLUDE_DIRECTORIES
    "${SDK_ROOT}/components/algorithm/g32s10/TNPU/tts/include")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
