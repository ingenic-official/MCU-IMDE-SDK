set(_g32s10_cache_sources
    "${CMAKE_CURRENT_LIST_DIR}/cache.c")

imde_component_register(NAME soc_g32s10_cache SRCS ${_g32s10_cache_sources})
imde_component_register_v0(NAME soc_g32s10_cache SRCS ${_g32s10_cache_sources})
