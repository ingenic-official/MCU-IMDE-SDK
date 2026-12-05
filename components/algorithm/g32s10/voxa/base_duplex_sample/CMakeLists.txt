# VOXA base duplex sample as a firmware application.
#
# The vendor sample is written for a host: it reads the near/far PCM files
# named on its command line. main.c supplies those paths from the SD card and
# calls base_duplex_sample_main() instead of main().

if(NOT CONFIG_COMPONENT_ALGORITHM_VOXA OR NOT CONFIG_BUILD_CORE_V1 OR
   NOT CONFIG_MIDDLEWARE_MSC OR NOT CONFIG_DFS OR NOT CONFIG_DFS_ELMFAT)
    message(FATAL_ERROR
        "VOXA base duplex sample requires the VOXA component, V1 core, "
        "MSC and DFS/ELMFAT")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/base_duplex_sample.c"
    "${CMAKE_CURRENT_LIST_DIR}/sample_ini_config.c"
    "${CMAKE_CURRENT_LIST_DIR}/sample_version_check.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/../include")
