if(NOT CONFIG_DRIVER_SFC OR NOT CONFIG_DRIVER_CPM OR NOT CONFIG_MIDDLEWARE_SFC_NOR
   OR CONFIG_CPM_ENABLE_STUB OR CONFIG_DFS)
    message(FATAL_ERROR "Combined NOR ROM/SPL scan requires real CPM/SFC/NOR, no stub or DFS")
endif()
if(NOT CONFIG_BSP_BOARD OR NOT CONFIG_BSP_PINMUX)
    message(FATAL_ERROR "This NOR scan requires a board BSP with SFC and console pinmux")
endif()
set(NOR_SCAN_DIVIDERS "20,8,5,4,3" CACHE STRING "Shared ROM/SPL divider; pin SCLK=APLL/(2*divider)")
set(NOR_SCAN_PASSES "2" CACHE STRING "1=ascending SMP, 2=ascending and descending")
set(NOR_SCAN_ROUNDS "3" CACHE STRING "Complete reads per candidate and pass")
set(NOR_SCAN_JEDEC_ID "auto" CACHE STRING "NOR profile: auto (runtime SPL-table selection) or explicit JEDEC ID")
# Bundled, versioned SPL table: no SDK-private table or sibling checkout.
set(_nor_spl_table "${CMAKE_CURRENT_LIST_DIR}/../common/spl_flash/sfc_nor.h")
file(READ "${_nor_spl_table}" _table_source)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_nor_spl_table}")
if(NOR_SCAN_JEDEC_ID STREQUAL "auto")
    set(_nor_jedec_id 0)
elseif(NOR_SCAN_JEDEC_ID MATCHES "^(0[xX][0-9A-Fa-f]+|[0-9]+)$")
    math(EXPR _nor_jedec_id "${NOR_SCAN_JEDEC_ID}")
    if(_nor_jedec_id LESS 1 OR _nor_jedec_id GREATER 16777215)
        message(FATAL_ERROR "NOR_SCAN_JEDEC_ID must be auto or 1..0xffffff")
    endif()
    string(REGEX MATCHALL "[.]id_manufactory[ \t]*=[ \t]*(0[xX][0-9A-Fa-f]+|[0-9]+)[uUlL]*" _table_ids "${_table_source}")
    set(_id_found OFF)
    foreach(_table_id IN LISTS _table_ids)
        string(REGEX REPLACE "^.*=[ \t]*" "" _table_id "${_table_id}")
        string(REGEX REPLACE "[uUlL]+$" "" _table_id "${_table_id}")
        math(EXPR _table_id "${_table_id}")
        if(_table_id EQUAL _nor_jedec_id)
            set(_id_found ON)
        endif()
    endforeach()
    if(NOT _id_found)
        message(FATAL_ERROR "Explicit NOR_SCAN_JEDEC_ID is not in the SPL NOR table; use auto for unknown devices")
    endif()
else()
    message(FATAL_ERROR "NOR_SCAN_JEDEC_ID must be auto or a numeric JEDEC ID")
endif()
if(NOT NOR_SCAN_PASSES MATCHES "^[12]$" OR NOT NOR_SCAN_ROUNDS MATCHES "^[1-9][0-9]*$"
   OR NOR_SCAN_ROUNDS GREATER 10)
    message(FATAL_ERROR "NOR passes must be 1..2 and rounds 1..10")
endif()
if(NOT NOR_SCAN_DIVIDERS MATCHES "^[1-9][0-9]*(,[1-9][0-9]*)*$")
    message(FATAL_ERROR "NOR_SCAN_DIVIDERS must be comma-separated distinct integers")
endif()
string(REPLACE "," ";" _dividers "${NOR_SCAN_DIVIDERS}")
set(_seen "")
foreach(_div IN LISTS _dividers)
    if(_div LESS 3 OR _div GREATER 256 OR _div IN_LIST _seen)
        message(FATAL_ERROR "NOR_SCAN_DIVIDERS must be distinct values in 3..256")
    endif()
    list(APPEND _seen "${_div}")
endforeach()
list(LENGTH _seen _count)
if(_count GREATER 16)
    message(FATAL_ERROR "At most 16 NOR divider candidates per scan")
endif()
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/rom_reader.c"
    "${CMAKE_CURRENT_LIST_DIR}/nor_reader.c"
    "${CMAKE_CURRENT_LIST_DIR}/nor_profile.c")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/rom_reader.c"
    "${CMAKE_CURRENT_LIST_DIR}/nor_reader.c"
    "${CMAKE_CURRENT_LIST_DIR}/nor_profile.c"
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror;-fstack-usage")
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "NOR_SCAN_DIVIDERS=${NOR_SCAN_DIVIDERS}"
    "NOR_PROFILE_JEDEC_ID=${_nor_jedec_id}U"
    NOR_SCAN_PASSES=${NOR_SCAN_PASSES}U
    NOR_SCAN_ROUNDS=${NOR_SCAN_ROUNDS}U)
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../common")

# defconfig selects the SPL; the SDK prepends it before C prepares scan data.
set(NOR_SCAN_REFERENCE_RTOS "" CACHE FILEPATH "Optional RTOS dataset; empty uses this build's raw RTOS")
include("${CMAKE_CURRENT_LIST_DIR}/../common/scan_image.cmake")
fastboot_scan_configure_image(nor "${NOR_SCAN_REFERENCE_RTOS}" "${_nor_jedec_id}" efuse)
