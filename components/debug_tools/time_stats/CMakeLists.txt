# time_stats: per-stage timing statistics.
#
# The module selects MIDDLEWARE_SHELL in Kconfig, so its shell command is always
# built together with the module.
if(CONFIG_DEBUG_TOOLS_TIME_STATS)
    imde_component_register(NAME time_stats
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/src/time_statistics.c"
            "${CMAKE_CURRENT_LIST_DIR}/shell/im_time_stats_shell.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
            "${CMAKE_CURRENT_LIST_DIR}/shell"
        REQUIRES common im_shell)
endif()
