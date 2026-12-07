set(_sdk_lib_sources)

if(CONFIG_LIB_FILLCPY)
    list(APPEND _sdk_lib_sources
        "${CMAKE_CURRENT_LIST_DIR}/fillcpy/im_fillcpy.c")
endif()

if(CONFIG_LIB_RING_MEM)
    list(APPEND _sdk_lib_sources
        "${CMAKE_CURRENT_LIST_DIR}/ring_mem/im_ring_mem.c")
endif()

if(CONFIG_LIB_RING_BUFFER)
    list(APPEND _sdk_lib_sources
        "${CMAKE_CURRENT_LIST_DIR}/ring_buffer/ring_buffer.c")
endif()

if(CONFIG_RAMDISK)
    list(APPEND _sdk_lib_sources
        "${CMAKE_CURRENT_LIST_DIR}/ramdisk/im_ramdisk.c")
endif()

imde_component_register(NAME sdk_lib SRCS ${_sdk_lib_sources})
