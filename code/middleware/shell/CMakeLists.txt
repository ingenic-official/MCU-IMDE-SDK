if(CONFIG_MIDDLEWARE_SHELL)
    set(_im_shell_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_shell.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_shell_cmd.c")
    set(_im_shell_include_dirs)
    list(APPEND _im_shell_include_dirs "${CMAKE_CURRENT_LIST_DIR}/include")
    set(_im_shell_requires)

    if(CONFIG_DFS)
        list(APPEND _im_shell_requires dfs)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CONSOLE_IO)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/im_shell_io_console.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_IO_MUX)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/im_shell_io_mux.c")
        # The multiplexer queues sessions in lib/ring_mem byte FIFOs.
        list(APPEND _im_shell_requires sdk_lib)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_IO_TELNET)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/im_shell_io_telnet.c")
        list(APPEND _im_shell_requires im_net_lwip)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_HELP)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/im_shell_cmd_help.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_HISTORY)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/im_shell_cmd_history.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_ECHO)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/im_shell_cmd_echo.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_DEVMEM)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/im_shell_cmd_devmem.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_FREE)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/sysmonitor/im_shell_cmd_free.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_UPTIME)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/im_shell_cmd_uptime.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_CAT_CLK)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/sysmonitor/im_shell_cmd_cat_clk.c")
        list(APPEND _im_shell_requires im_clk)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_THREAD_LIST)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/sysmonitor/im_shell_cmd_thread_list.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_TOP)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/sysmonitor/im_shell_cmd_top.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_TOP OR CONFIG_MIDDLEWARE_SHELL_CMD_THREAD_LIST)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/sysmonitor/sysmonitor_task.c")
    endif()

    if(CONFIG_OS AND CONFIG_OS_BACKEND_FREERTOS)
        list(APPEND _im_shell_requires os_freertos)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_ADC)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_adc.c")
        list(APPEND _im_shell_requires im_adc)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_TCU)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_tcu.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_GPIO)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_gpio.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_NEMC)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_nemc.c")
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_EFUSE)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_efuse.c"
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_efuse_abstract.c")
        list(APPEND _im_shell_requires im_efuse)
        if(CONFIG_SECURE_IMAGE OR CONFIG_EFUSE_PROVISION)
            # The provisioning command burns the SCBOOT fingerprint of the key
            # the SPL is signed with, and compares it with the SPL head on
            # flash, so it needs the SFC stack.
            if(CONFIG_MIDDLEWARE_SFC)
                list(APPEND _im_shell_requires im_sfc_device)
            endif()

            # Fingerprint, modulus and AES key generated from the secure image
            # JSON, so a customer key cannot drift from the image it verifies.
            set(_provision_json "${SDK_ROOT}/tools/secure_image/secure_image.json")
            if(DEFINED CONFIG_SECURE_IMAGE_CONFIG AND
               NOT "${CONFIG_SECURE_IMAGE_CONFIG}" STREQUAL "")
                set(_provision_json "${CONFIG_SECURE_IMAGE_CONFIG}")
                if(NOT IS_ABSOLUTE "${_provision_json}")
                    set(_provision_json "${SDK_ROOT}/${_provision_json}")
                endif()
            endif()
            set(_provision_generator
                "${SDK_ROOT}/tools/secure_image/spl_head/gen_provision_header.py")
            set(_provision_header
                "${CMAKE_BINARY_DIR}/generated/im_provision_data.h")
            set_source_files_properties("${_provision_header}" PROPERTIES GENERATED TRUE)
            add_custom_command(
                OUTPUT "${_provision_header}"
                COMMAND ${Python3_EXECUTABLE} "${_provision_generator}"
                        --json "${_provision_json}"
                        --output "${_provision_header}"
                DEPENDS "${_provision_json}"
                        "${_provision_generator}"
                        "${SDK_ROOT}/tools/secure_image/spl_head/spl_sign.py"
                        "${SDK_ROOT}/tools/secure_image/spl_head/spl_crypt.py"
                VERBATIM)
            list(APPEND _im_shell_sources "${_provision_header}")
            list(APPEND _im_shell_include_dirs "${CMAKE_BINARY_DIR}/generated")
        endif()
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_PWM)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_pwm.c")
        list(APPEND _im_shell_requires im_pwm)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_I2C)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_i2c.c")
        list(APPEND _im_shell_requires im_i2c)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_MSC)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_msc.c")
        list(APPEND _im_shell_requires im_msc)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_TPC)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_tpc.c")
        list(APPEND _im_shell_requires im_tpc)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_SPI)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_spi.c")
        list(APPEND _im_shell_requires im_spi)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_HASH)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_hash.c")
        list(APPEND _im_shell_requires im_hash)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_SPI_SLV)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_spi_slv.c")
        list(APPEND _im_shell_requires im_spi_slv)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_USB)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_usb.c")
        list(APPEND _im_shell_requires im_usb)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_PING)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/net/im_shell_cmd_ping.c")
        list(APPEND _im_shell_requires im_net_lwip)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_NET_INFO)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/net/im_shell_cmd_net_info.c")
        list(APPEND _im_shell_requires im_net_lwip)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_NET_CONFIG)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/net/im_shell_cmd_net_config.c")
        list(APPEND _im_shell_requires im_net_lwip)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_IPERF)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/net/im_shell_cmd_iperf.c")
        list(APPEND _im_shell_requires im_net_lwip)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_TFTP)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/net/im_shell_cmd_tftp.c")
        list(APPEND _im_shell_requires im_net_lwip)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_MAC_PHY)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/net/im_shell_cmd_mac_phy.c")
        list(APPEND _im_shell_requires im_net_adapter)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_WIFI)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/net/im_shell_cmd_wifi.c")
        list(APPEND _im_shell_include_dirs
            "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/wifi")
        list(APPEND _im_shell_requires im_net_lwip)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_BT)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/bt/im_shell_cmd_bt.c")
        list(APPEND _im_shell_include_dirs
            "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/bt"
            "${SDK_ROOT}/components/bt/include")
        list(APPEND _im_shell_requires bt_service)
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_DFS)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/fs/dfs_shell.c"
            "${CMAKE_CURRENT_LIST_DIR}/cmds/fs/dfs_shell_cmd.c")
    endif()

    if(CONFIG_MIDDLEWARE_SFC)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_sfc.c")
        list(APPEND _im_shell_requires im_sfc_device)
        if(CONFIG_DFS)
            list(APPEND _im_shell_requires im_mtd dfs_mtd)
        endif()
    endif()

    if(CONFIG_MIDDLEWARE_SHELL_CMD_BUS_MONITOR)
        list(APPEND _im_shell_sources
            "${CMAKE_CURRENT_LIST_DIR}/cmds/drivers/im_shell_cmd_bus_monitor.c")
        list(APPEND _im_shell_requires g32s10_bus_monitor)
    endif()

    imde_component_register(NAME im_shell
        SRCS ${_im_shell_sources}
        INCLUDE_DIRS ${_im_shell_include_dirs}
        REQUIRES ${_im_shell_requires})
endif()
