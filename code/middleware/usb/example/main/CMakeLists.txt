include("${CMAKE_CURRENT_LIST_DIR}/device/CMakeLists.txt")
include("${CMAKE_CURRENT_LIST_DIR}/host/CMakeLists.txt")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c")
