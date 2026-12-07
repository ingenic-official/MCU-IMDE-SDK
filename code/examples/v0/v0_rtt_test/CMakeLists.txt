if(NOT CONFIG_BUILD_CORE_V0 OR CONFIG_BUILD_CORE_V1)
    message(FATAL_ERROR "The V0 RTT example requires a V0-only build.")
endif()

if(NOT CONFIG_THIRD_PARTY_SEGGER_RTT OR NOT CONFIG_G32S10_V0_TIMER)
    message(FATAL_ERROR "The V0 RTT example requires SEGGER RTT and the V0 timer.")
endif()

set(SDK_V0_APP_SOURCE "${CMAKE_CURRENT_LIST_DIR}/v0_rtt_test_example.c")
