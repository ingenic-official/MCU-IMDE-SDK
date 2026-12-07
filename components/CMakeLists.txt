include_guard(GLOBAL)

# Components are inserted into the SDK as optional directories.  Discover
# one-level component directories instead of maintaining a central list; every
# entry is checked before it is included, so missing extensions are harmless.
file(GLOB _sdk_component_dirs CONFIGURE_DEPENDS LIST_DIRECTORIES true
    RELATIVE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/*")
set(_sdk_component_cmake_files)
foreach(_sdk_component_dir IN LISTS _sdk_component_dirs)
    if(IS_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/${_sdk_component_dir}")
        list(APPEND _sdk_component_cmake_files
            "${CMAKE_CURRENT_LIST_DIR}/${_sdk_component_dir}/CMakeLists.txt")
    endif()
endforeach()

# A component example is an application selected by its defconfig.  Keep the
# existing SDK_APP_DIR mechanism for normal applications, but make an example
# defconfig self-contained when no application directory was supplied.
#
# Kconfig does not make the *_BUILD_EXAMPLES switches mutually exclusive (only
# JPEG_INFO already depends on !IMVF_BUILD_EXAMPLES), so two examples selected
# at once is a configuration error rather than a silent last-one-wins.
set(_sdk_example_components IMVF NET TIME JPEG_INFO SYSTEM_WATCHDOG)
set(_sdk_example_names)
set(_sdk_example_dirs)
foreach(_sdk_example_component IN LISTS _sdk_example_components)
    if(CONFIG_${_sdk_example_component}_BUILD_EXAMPLES)
        if("${_sdk_example_component}" STREQUAL "SYSTEM_WATCHDOG")
            set(_sdk_example_dir "system/watchdog")
        elseif("${_sdk_example_component}" STREQUAL "NET")
            # NET keeps one example application next to each service: the
            # selected CONFIG_NET_EXAMPLE_* decides which directory is the
            # application.
            if(CONFIG_NET_EXAMPLE_BLE)
                set(_sdk_example_dir "net/ble")
            else()
                set(_sdk_example_dir "net/wifi")
            endif()
        else()
            string(TOLOWER "${_sdk_example_component}" _sdk_example_dir)
        endif()
        list(APPEND _sdk_example_names "${_sdk_example_component}")
        list(APPEND _sdk_example_dirs "${_sdk_example_dir}")
    endif()
endforeach()

list(LENGTH _sdk_example_names _sdk_example_count)
if(_sdk_example_count GREATER 1)
    message(FATAL_ERROR
        "More than one component example application is selected "
        "(${_sdk_example_names}). Enable only one *_BUILD_EXAMPLES switch.")
endif()

if(_sdk_example_count EQUAL 1 AND
   (NOT DEFINED SDK_APP_DIR OR "${SDK_APP_DIR}" STREQUAL ""))
    list(GET _sdk_example_names 0 _sdk_example_name)
    list(GET _sdk_example_dirs 0 _sdk_example_dir)
    set(SDK_APP_DIR
        "${CMAKE_CURRENT_LIST_DIR}/${_sdk_example_dir}/examples")
    message(STATUS "SDK ${_sdk_example_name} example application: ${SDK_APP_DIR}")
endif()

# IMAF ships one example application directory; the Kconfig choice selects
# which example it compiles.
if(CONFIG_IMAF_BUILD_EXAMPLES AND
   (NOT DEFINED SDK_APP_DIR OR "${SDK_APP_DIR}" STREQUAL ""))
    set(SDK_APP_DIR "${CMAKE_CURRENT_LIST_DIR}/imaf/example")
    message(STATUS "SDK IMAF example application: ${SDK_APP_DIR}")
endif()

foreach(_sdk_component_cmake IN LISTS _sdk_component_cmake_files)
    if(EXISTS "${_sdk_component_cmake}")
        include("${_sdk_component_cmake}")
    endif()
endforeach()
