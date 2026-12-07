
####### Expanded from @PACKAGE_INIT@ by configure_package_config_file() #######
####### Any changes to this file will be overwritten by the next CMake run ####
####### The input file was BTstackSdkConfig.cmake.in                            ########

get_filename_component(PACKAGE_PREFIX_DIR "${CMAKE_CURRENT_LIST_DIR}/../" ABSOLUTE)

macro(set_and_check _var _file)
  set(${_var} "${_file}")
  if(NOT EXISTS "${_file}")
    message(FATAL_ERROR "File or directory ${_file} referenced by variable ${_var} does not exist !")
  endif()
endmacro()

macro(check_required_components _NAME)
  foreach(comp ${${_NAME}_FIND_COMPONENTS})
    if(NOT ${_NAME}_${comp}_FOUND)
      if(${_NAME}_FIND_REQUIRED_${comp})
        set(${_NAME}_FOUND FALSE)
      endif()
    endif()
  endforeach()
endmacro()

####################################################################################

# The installed config is part of this binary's ABI, not a consumer override.
include("${CMAKE_CURRENT_LIST_DIR}/BTstackSdkMetadata.cmake")
if(NOT BTSTACK_SDK_API_NAMESPACE STREQUAL "swtbt_stack" OR BTSTACK_SDK_PACKAGE_KIND STREQUAL "REBUILD_REQUIRED")
    message(FATAL_ERROR "SDK namespace mismatch: rebuild and reinstall libbtstack_swt.a for swtbt_stack APIs before building this demo.")
endif()
set(BTSTACK_SDK_ROOT "${PACKAGE_PREFIX_DIR}")
set(_btstack_sdk_archive "${PACKAGE_PREFIX_DIR}/lib/libbtstack_swt.a")
if(NOT EXISTS "${_btstack_sdk_archive}" OR IS_DIRECTORY "${_btstack_sdk_archive}")
    message(FATAL_ERROR "swtbt_stack SDK library is missing: ${_btstack_sdk_archive}")
endif()
if(DEFINED BTSTACK_SDK_LIBRARY_SHA256 AND NOT "${BTSTACK_SDK_LIBRARY_SHA256}" STREQUAL "")
    file(SHA256 "${_btstack_sdk_archive}" _btstack_library_sha)
    string(TOLOWER "${BTSTACK_SDK_LIBRARY_SHA256}" _btstack_expected_library_sha)
    if(NOT _btstack_library_sha STREQUAL _btstack_expected_library_sha)
        message(FATAL_ERROR "swtbt_stack SDK library SHA256 mismatch: ${_btstack_sdk_archive}")
    endif()
endif()
set(BTSTACK_SDK_CONFIG_HEADER
    "${PACKAGE_PREFIX_DIR}/include/port/btstack_config.h")
if(NOT EXISTS "${BTSTACK_SDK_CONFIG_HEADER}")
    message(FATAL_ERROR "swtbt_stack SDK config header is missing: ${BTSTACK_SDK_CONFIG_HEADER}")
endif()
file(SHA256 "${BTSTACK_SDK_CONFIG_HEADER}" _btstack_installed_config_sha256)
if(NOT _btstack_installed_config_sha256 STREQUAL BTSTACK_SDK_CONFIG_SHA256)
    message(FATAL_ERROR
        "swtbt_stack SDK btstack_config.h differs from the configuration of libbtstack_swt.a. "
        "Rebuild and reinstall the SDK; do not change the installed header.")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${BTSTACK_SDK_CONFIG_HEADER}" "${CMAKE_CURRENT_LIST_DIR}/BTstackSdkMetadata.cmake"
    "${_btstack_sdk_archive}")
if(NOT TARGET BTstack::SDK)
    include("${CMAKE_CURRENT_LIST_DIR}/BTstackSdkTargets.cmake")
    # CMake 3.13 permits aliases of GLOBAL imported targets. Make the SDK
    # visible to sibling firmware subdirectories as well.
    set_property(TARGET BTstack::SDK PROPERTY IMPORTED_GLOBAL TRUE)
endif()
check_required_components(BTstackSdk)
