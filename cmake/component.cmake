# Component model for the SDK build.
#
# A component is a named unit of sources, include directories, and
# dependencies. Each registration produces one static library per active
# image context:
#
#   imde_component_register(...)      -> current primary image (v1 or v0)
#   imde_component_register_v0(...)   -> v0 image(s) (primary v0-only builds
#                                        or the secondary v0 image of dual
#                                        builds)
#
# Registration happens while the code/ module CMakeLists files are included.
# Dependency resolution and image linkage happen afterwards, in
# imde_link_components(), once every component has registered. This two-phase
# model lets components declare REQUIRES in any order.

include_guard(GLOBAL)

# ---------------------------------------------------------------------------
# Build contexts
# ---------------------------------------------------------------------------
# IMDE_V1_CONTEXT   - the primary firmware is the v1 image
# IMDE_V0_CONTEXT   - the primary firmware is the v0 image (v0-only builds)
# IMDE_V0_SECONDARY - a separate v0 image is built next to the v1 firmware

# Contexts are derived from the target file variables, which the core target
# files define before common.cmake is included. This lets registrations and
# flag-context creation happen before the image targets exist.
function(__imde_compute_contexts)
    if(DEFINED IMDE_CONTEXTS_COMPUTED)
        return()
    endif()
    set(IMDE_CONTEXTS_COMPUTED ON PARENT_SCOPE)

    if("${SDK_TARGET_CORE_NAME}" STREQUAL "v1")
        set(IMDE_V1_CONTEXT ON PARENT_SCOPE)
    else()
        set(IMDE_V0_CONTEXT ON PARENT_SCOPE)
    endif()

    if(SDK_TARGET_BUILD_V0_IMAGE)
        set(IMDE_V0_SECONDARY ON PARENT_SCOPE)
    endif()
endfunction()

function(__imde_component_target_name output_var name ctx)
    set(${output_var} "imde_${name}_${ctx}" PARENT_SCOPE)
endfunction()

function(__imde_component_target_is_interface target_name output_var)
    get_target_property(_type ${target_name} TYPE)
    if(_type STREQUAL "INTERFACE_LIBRARY")
        set(${output_var} TRUE PARENT_SCOPE)
    else()
        set(${output_var} FALSE PARENT_SCOPE)
    endif()
endfunction()

function(__imde_component_validate_name name)
    if(NOT name OR NOT "${name}" MATCHES "^[a-z0-9_]+$")
        message(FATAL_ERROR
            "imde_component_register: invalid component NAME "
            "\"${name}\" (expected lowercase letters, digits, and "
            "underscores).")
    endif()
endfunction()

# Create (or extend, when the same component registers twice for the same
# context) the static library of one component for one context.
function(__imde_component_register_ctx name ctx)
    cmake_parse_arguments(ARG "" ""
        "SRCS;INCLUDE_DIRS;PRIV_INCLUDE_DIRS;REQUIRES;PRIV_REQUIRES;DEFINITIONS;LIBS"
        ${ARGN})

    __imde_component_target_name(_target_name "${name}" "${ctx}")

    if(ARG_SRCS)
        set(_sources ${ARG_SRCS})
    else()
        set(_sources "")
    endif()

    if(NOT TARGET ${_target_name})
        if(_sources)
            add_library(${_target_name} STATIC ${_sources})
        else()
            add_library(${_target_name} INTERFACE)
        endif()

        set_target_properties(${_target_name} PROPERTIES
            IMDE_COMPONENT_NAME "${name}"
            IMDE_COMPONENT_CTX "${ctx}")

        set_property(GLOBAL APPEND PROPERTY
            IMDE_COMPONENT_${ctx}_LIBS "${_target_name}")

        if(ARG_LIBS)
            set_property(GLOBAL APPEND PROPERTY
                IMDE_COMPONENT_${ctx}_PREBUILT_LIBS ${ARG_LIBS})
        endif()

        if(_sources)
            target_link_libraries(${_target_name} PRIVATE imde_flags_${ctx})
        endif()
    else()
        get_target_property(_existing_ctx ${_target_name} IMDE_COMPONENT_CTX)
        if(NOT "${_existing_ctx}" STREQUAL "${ctx}")
            message(FATAL_ERROR
                "Component \"${name}\" was registered for context "
                "\"${_existing_ctx}\" and is now registered again for "
                "\"${ctx}\".")
        endif()

        if(_sources)
            get_target_property(_existing_sources ${_target_name} SOURCES)
            if(_existing_sources)
                list(APPEND _sources ${_existing_sources})
            endif()
            list(REMOVE_DUPLICATES _sources)
            set_property(TARGET ${_target_name} PROPERTY SOURCES ${_sources})
        endif()
    endif()

    __imde_component_target_is_interface(${_target_name} _is_interface)

    if(ARG_INCLUDE_DIRS)
        if(_is_interface)
            target_include_directories(${_target_name} INTERFACE
                ${ARG_INCLUDE_DIRS})
        else()
            target_include_directories(${_target_name} PUBLIC
                ${ARG_INCLUDE_DIRS})
        endif()
    endif()
    if(ARG_PRIV_INCLUDE_DIRS)
        if(_is_interface)
            target_include_directories(${_target_name} INTERFACE
                ${ARG_PRIV_INCLUDE_DIRS})
        else()
            target_include_directories(${_target_name} PRIVATE
                ${ARG_PRIV_INCLUDE_DIRS})
        endif()
    endif()
    if(ARG_DEFINITIONS)
        if(_is_interface)
            target_compile_definitions(${_target_name} INTERFACE
                ${ARG_DEFINITIONS})
        else()
            target_compile_definitions(${_target_name} PUBLIC
                ${ARG_DEFINITIONS})
        endif()
    endif()
    if(ARG_REQUIRES)
        set_property(TARGET ${_target_name} APPEND PROPERTY
            IMDE_REQUIRES ${ARG_REQUIRES})
    endif()
    if(ARG_PRIV_REQUIRES)
        set_property(TARGET ${_target_name} APPEND PROPERTY
            IMDE_PRIV_REQUIRES ${ARG_PRIV_REQUIRES})
    endif()
endfunction()

# Register a component for the current primary image.
function(imde_component_register)
    cmake_parse_arguments(ARG "" "NAME"
        "SRCS;INCLUDE_DIRS;PRIV_INCLUDE_DIRS;REQUIRES;PRIV_REQUIRES;DEFINITIONS;LIBS"
        ${ARGN})
    __imde_component_validate_name("${ARG_NAME}")
    __imde_compute_contexts()

    if(IMDE_V1_CONTEXT)
        set(_ctx "v1")
    elseif(IMDE_V0_CONTEXT)
        set(_ctx "v0")
    else()
        message(FATAL_ERROR
            "imde_component_register: no primary image context is active.")
    endif()

    __imde_component_register_ctx("${ARG_NAME}" "${_ctx}"
        SRCS ${ARG_SRCS}
        INCLUDE_DIRS ${ARG_INCLUDE_DIRS}
        PRIV_INCLUDE_DIRS ${ARG_PRIV_INCLUDE_DIRS}
        REQUIRES ${ARG_REQUIRES}
        PRIV_REQUIRES ${ARG_PRIV_REQUIRES}
        DEFINITIONS ${ARG_DEFINITIONS}
        LIBS ${ARG_LIBS})
endfunction()

# Register a component for the v0 image context(s).
function(imde_component_register_v0)
    cmake_parse_arguments(ARG "" "NAME"
        "SRCS;INCLUDE_DIRS;PRIV_INCLUDE_DIRS;REQUIRES;PRIV_REQUIRES;DEFINITIONS;LIBS"
        ${ARGN})
    __imde_component_validate_name("${ARG_NAME}")
    __imde_compute_contexts()

    if(NOT (IMDE_V0_CONTEXT OR IMDE_V0_SECONDARY))
        return()
    endif()

    __imde_component_register_ctx("${ARG_NAME}" "v0"
        SRCS ${ARG_SRCS}
        INCLUDE_DIRS ${ARG_INCLUDE_DIRS}
        PRIV_INCLUDE_DIRS ${ARG_PRIV_INCLUDE_DIRS}
        REQUIRES ${ARG_REQUIRES}
        PRIV_REQUIRES ${ARG_PRIV_REQUIRES}
        DEFINITIONS ${ARG_DEFINITIONS}
        LIBS ${ARG_LIBS})
endfunction()

function(__imde_component_resolve_deps target_name)
    get_target_property(_ctx ${target_name} IMDE_COMPONENT_CTX)
    get_target_property(_name ${target_name} IMDE_COMPONENT_NAME)

    set(_public_deps "")
    set(_private_deps "")

    foreach(_kind IN ITEMS REQUIRES PRIV_REQUIRES)
        get_target_property(_deps ${target_name} IMDE_${_kind})
        if(NOT _deps)
            continue()
        endif()
        list(REMOVE_DUPLICATES _deps)
        set(_resolved "")
        foreach(_dep IN LISTS _deps)
            __imde_component_target_name(_dep_target "${_dep}" "${_ctx}")
            if(NOT TARGET ${_dep_target})
                message(FATAL_ERROR
                    "Component \"${_name}\" (${_ctx}) requires unknown "
                    "component \"${_dep}\". Missing target "
                    "${_dep_target}.")
            endif()
            list(APPEND _resolved "${_dep_target}")
        endforeach()
        if("${_kind}" STREQUAL "REQUIRES")
            set(_public_deps ${_resolved})
        else()
            set(_private_deps ${_resolved})
        endif()
    endforeach()

    __imde_component_target_is_interface(${target_name} _is_interface)
    if(_is_interface)
        target_link_libraries(${target_name} INTERFACE
            ${_public_deps} ${_private_deps})
    else()
        if(_public_deps)
            target_link_libraries(${target_name} PUBLIC ${_public_deps})
        endif()
        if(_private_deps)
            target_link_libraries(${target_name} PRIVATE ${_private_deps})
        endif()
    endif()
endfunction()

function(__imde_component_link_group image_target ctx)
    get_property(_libs GLOBAL PROPERTY IMDE_COMPONENT_${ctx}_LIBS)
    if(NOT _libs)
        return()
    endif()
    list(REMOVE_DUPLICATES _libs)
    get_property(_prebuilt GLOBAL PROPERTY IMDE_COMPONENT_${ctx}_PREBUILT_LIBS)
    list(REMOVE_DUPLICATES _prebuilt)

    # The C runtime participates in the group so that libc can resolve the
    # newlib syscall stubs (newlib_port) that live in the component archives.
    # Force the SDK's malloc lock stubs to be extracted from the component
    # archives before libc is scanned; otherwise libc's mlock.o (strong
    # definitions of the same symbols) is pulled in first and the final link
    # fails with multiple-definition errors.
    #
    # The bundled newlib archives are selected per image so the toolchain's
    # own libc/libm are never searched or linked.
    if(NOT COMMAND imde_newlib_libraries_for_context)
        message(FATAL_ERROR
            "Bundled newlib is not registered for image ${ctx}")
    endif()
    imde_newlib_libraries_for_context("${ctx}" _libcs)

    target_link_libraries(${image_target} PRIVATE
        -Wl,-u,__malloc_lock
        -Wl,-u,__malloc_unlock
        -Wl,--start-group
        ${_libs}
        ${_prebuilt}
        gcc
        ${_libcs}
        gcc
        -Wl,--end-group)

    message(STATUS
        "SDK components (${ctx}): ${_libs} ${_prebuilt}")
endfunction()

# Resolve component dependencies and link every component library into its
# image. Call once, after all component registrations.
function(imde_link_components)
    __imde_compute_contexts()

    if(IMDE_V1_CONTEXT)
        get_property(_v1_libs GLOBAL PROPERTY IMDE_COMPONENT_v1_LIBS)
        foreach(_lib IN LISTS _v1_libs)
            __imde_component_resolve_deps(${_lib})
        endforeach()
        __imde_component_link_group(${SDK_FIRMWARE_TARGET} "v1")
    endif()

    if(IMDE_V0_CONTEXT)
        get_property(_v0_libs GLOBAL PROPERTY IMDE_COMPONENT_v0_LIBS)
        foreach(_lib IN LISTS _v0_libs)
            __imde_component_resolve_deps(${_lib})
        endforeach()
        __imde_component_link_group(${SDK_FIRMWARE_TARGET} "v0")
    endif()

    if(IMDE_V0_SECONDARY)
        get_property(_v0s_libs GLOBAL PROPERTY IMDE_COMPONENT_v0_LIBS)
        foreach(_lib IN LISTS _v0s_libs)
            __imde_component_resolve_deps(${_lib})
        endforeach()
        __imde_component_link_group(${SDK_V0_IMAGE_TARGET} "v0")
    endif()
endfunction()
