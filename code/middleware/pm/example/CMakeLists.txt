if(NOT CONFIG_MIDDLEWARE_PM)
    message(FATAL_ERROR
        "The PM example requires CONFIG_MIDDLEWARE_PM=y")
endif()

if(CONFIG_BUILD_CORE_V0 AND NOT CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
    message(FATAL_ERROR
        "The PM example requires CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY=y")
endif()
if(CONFIG_BUILD_CORE_V1 AND NOT CONFIG_G32S10_V1_BOOT_V0)
    message(FATAL_ERROR
        "The PM example requires CONFIG_G32S10_V1_BOOT_V0=y so V1 boots the "
        "V0 image (built in this configuration or provided as "
        "CONFIG_G32S10_V1_BOOT_V0_BIN_FILE)")
endif()

set(PM_EXAMPLE_MODE "light_pd_v1" CACHE STRING
    "PM example mode: idle, light_nor_v1, light_nor_v0, light_pd_v1, light_pd_v0, retention, deep_sleep, or hibernate")
set_property(CACHE PM_EXAMPLE_MODE PROPERTY STRINGS
    idle
    light_nor_v1
    light_nor_v0
    light_pd_v1
    light_pd_v0
    retention
    deep_sleep
    hibernate)

if(PM_EXAMPLE_MODE STREQUAL "idle")
    set(PM_EXAMPLE_MODE_VALUE 0)
elseif(PM_EXAMPLE_MODE STREQUAL "light_nor_v1")
    set(PM_EXAMPLE_MODE_VALUE 1)
elseif(PM_EXAMPLE_MODE STREQUAL "light_nor_v0")
    set(PM_EXAMPLE_MODE_VALUE 2)
elseif(PM_EXAMPLE_MODE STREQUAL "light_pd_v1")
    set(PM_EXAMPLE_MODE_VALUE 3)
elseif(PM_EXAMPLE_MODE STREQUAL "light_pd_v0")
    set(PM_EXAMPLE_MODE_VALUE 4)
elseif(PM_EXAMPLE_MODE STREQUAL "retention")
    set(PM_EXAMPLE_MODE_VALUE 5)
elseif(PM_EXAMPLE_MODE STREQUAL "deep_sleep")
    set(PM_EXAMPLE_MODE_VALUE 6)
elseif(PM_EXAMPLE_MODE STREQUAL "hibernate")
    set(PM_EXAMPLE_MODE_VALUE 7)
else()
    message(FATAL_ERROR "Unsupported PM_EXAMPLE_MODE: ${PM_EXAMPLE_MODE}")
endif()

# The SDK's standard V1 startup remains in main/core_v1/init.c. This example
# contributes only the application main and the companion V0 application.
set(SDK_V0_APP_SOURCE "${CMAKE_CURRENT_LIST_DIR}/main/v0_main.c")

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
