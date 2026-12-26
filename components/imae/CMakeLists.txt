# The example build switch owns the application entry: setting SDK_APP_DIR here
# keeps the defconfig self-contained and a stale value left in the CMake cache
# cannot point the build at another application. The SDK has one entry, so an
# entry already claimed by another component's example or by the command line
# is a build error rather than a silent override.
if(CONFIG_IMAE_BUILD_EXAMPLES)
    if(DEFINED SDK_APP_DIR AND NOT "${SDK_APP_DIR}" STREQUAL "")
        message(FATAL_ERROR
            "The IMAE example application cannot share the image entry with "
            "'${SDK_APP_DIR}'. Select one example application only.")
    endif()
    set(SDK_APP_DIR "${CMAKE_CURRENT_LIST_DIR}/examples")
    message(STATUS "SDK IMAE example application: ${SDK_APP_DIR}")
endif()

if(CONFIG_IMAE)
    set(_imae_requires im_camera)
    # The INI writer replaces the file through the DFS rename. Without a filesystem the call
    # compiles out, so the dependency follows the option.
    if(CONFIG_DFS)
        list(APPEND _imae_requires dfs)
    endif()

    imde_component_register(NAME imae
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/src/alg/im_ae_fix_point.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/alg/im_ae_alg.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/config/im_ae_ini.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/config/im_ae_cfg.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/tuning/im_ae_measure.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/tuning/im_ae_tuning.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/tuning/im_ae_light_policy.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/tuning/im_ae_meter_area.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/backend/im_ae_hw_stat.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/backend/im_ae_camera.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        PRIV_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/src"
        REQUIRES ${_imae_requires})

    # Keep the per-frame AE result fields out of the affected AIE SLP pass.
    set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/src/tuning/im_ae_tuning.c"
        APPEND PROPERTY COMPILE_OPTIONS -fno-tree-slp-vectorize)
endif()
