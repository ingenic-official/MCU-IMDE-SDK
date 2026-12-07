if(NOT CONFIG_MIDDLEWARE_ADC)
    message(FATAL_ERROR "The ADC example requires CONFIG_MIDDLEWARE_ADC=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
