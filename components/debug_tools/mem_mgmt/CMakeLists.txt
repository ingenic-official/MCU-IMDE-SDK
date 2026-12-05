# mem_mgmt: per-module memory accounting.
#
# The module selects MIDDLEWARE_SHELL in Kconfig, so its shell command is always
# built together with the module.
if(CONFIG_DEBUG_TOOLS_MEM_MGMT)
    imde_component_register(NAME mem_mgmt
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/src/mem_mgmt.c"
            "${CMAKE_CURRENT_LIST_DIR}/shell/im_mem_mgmt_shell.c"
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
            "${CMAKE_CURRENT_LIST_DIR}/shell"
        REQUIRES common im_shell)
endif()
