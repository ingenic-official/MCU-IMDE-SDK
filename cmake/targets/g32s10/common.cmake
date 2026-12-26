if(NOT DEFINED SDK_TARGET_SOC_NAME OR
   NOT DEFINED SDK_TARGET_CORE_NAME OR
   NOT DEFINED SDK_TARGET_OUTPUT_PREFIX OR
   NOT DEFINED SDK_TARGET_LINKER_SCRIPT)
    message(FATAL_ERROR
        "Target files must define SDK_TARGET_* variables before including "
        "common.cmake.")
endif()

include("${SDK_ROOT}/cmake/component.cmake")

if(NOT DEFINED SDK_TARGET_FIRMWARE_TARGET OR
   "${SDK_TARGET_FIRMWARE_TARGET}" STREQUAL "")
    set(SDK_TARGET_FIRMWARE_TARGET
        "${SDK_TARGET_SOC_NAME}_core_${SDK_TARGET_CORE_NAME}_firmware")
endif()

if(NOT DEFINED SDK_V0_OUTPUT_PREFIX OR
   "${SDK_V0_OUTPUT_PREFIX}" STREQUAL "")
    set(SDK_V0_OUTPUT_PREFIX "${SDK_TARGET_SOC_NAME}_v0")
endif()

set(SDK_TARGET_OPTIMIZATION_FLAG "${CONFIG_SDK_OPTIMIZATION_FLAG}")
if("${SDK_TARGET_OPTIMIZATION_FLAG}" STREQUAL "")
    set(SDK_TARGET_OPTIMIZATION_FLAG "-Os")
endif()

set(SDK_FIRMWARE_TARGET "${SDK_TARGET_FIRMWARE_TARGET}")

if(NOT DEFINED SDK_TARGET_EMBED_V0_IMAGE OR
   "${SDK_TARGET_EMBED_V0_IMAGE}" STREQUAL "")
    set(SDK_TARGET_EMBED_V0_IMAGE OFF)
endif()

if(NOT DEFINED SDK_V0_IMAGE_TARGET OR
   "${SDK_V0_IMAGE_TARGET}" STREQUAL "")
    if("${SDK_TARGET_CORE_NAME}" STREQUAL "v0")
        set(SDK_V0_IMAGE_TARGET "${SDK_FIRMWARE_TARGET}")
    else()
        set(SDK_V0_IMAGE_TARGET "${SDK_TARGET_SOC_NAME}_core_v0_firmware")
    endif()
endif()

set(SDK_FIRMWARE_BIN_TARGET "${SDK_FIRMWARE_TARGET}_bin")
set(SDK_FIRMWARE_PACK_TARGET "${SDK_FIRMWARE_TARGET}_pack")
set(SDK_FIRMWARE_ARTIFACTS_TARGET "${SDK_FIRMWARE_TARGET}_artifacts")
set(SDK_PRELINK_TARGET "${SDK_FIRMWARE_TARGET}_prelink")
set(SDK_TARGET_PRELINK_OUTPUT_PREFIX "${SDK_TARGET_OUTPUT_PREFIX}_prelink")
set(SDK_V0_PRELINK_TARGET "${SDK_V0_IMAGE_TARGET}_prelink")
set(SDK_V0_PRELINK_OUTPUT_PREFIX "${SDK_V0_OUTPUT_PREFIX}_prelink")

set(SDK_TARGET_SOC_DIR "${SDK_ROOT}/code/soc/${SDK_TARGET_SOC_NAME}")
set(SDK_TARGET_SOC_INCLUDE_DIR "${SDK_TARGET_SOC_DIR}/include")
include("${SDK_ROOT}/code/third_party/newlib/CMakeLists.txt")
if(CONFIG_THIRD_PARTY_CPP17)
    include("${SDK_ROOT}/code/third_party/cpp17/CMakeLists.txt")
endif()
set(SDK_TARGET_ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts")
set(SDK_TARGET_MAP
    "${SDK_TARGET_ARTIFACT_DIR}/${SDK_TARGET_OUTPUT_PREFIX}.map")
set(SDK_TARGET_PRELINK_MAP
    "${SDK_TARGET_ARTIFACT_DIR}/${SDK_TARGET_PRELINK_OUTPUT_PREFIX}.map")
set(SDK_V0_PRELINK_MAP
    "${SDK_TARGET_ARTIFACT_DIR}/${SDK_V0_PRELINK_OUTPUT_PREFIX}.map")
set(SDK_TARGET_BIN
    "${SDK_TARGET_ARTIFACT_DIR}/${SDK_TARGET_OUTPUT_PREFIX}.bin")
set(SDK_TARGET_DISASM
    "${SDK_TARGET_ARTIFACT_DIR}/${SDK_TARGET_OUTPUT_PREFIX}.disasm")
set(SDK_TARGET_DUMP
    "${SDK_TARGET_ARTIFACT_DIR}/${SDK_TARGET_OUTPUT_PREFIX}.dump")
set(SDK_TARGET_PACKED_BIN
    "${SDK_TARGET_ARTIFACT_DIR}/${SDK_TARGET_PACKED_BIN_NAME}")
set(SDK_TARGET_STACKTRACE_SYMBOLS_C
    "${CMAKE_CURRENT_BINARY_DIR}/generated/stacktrace/${SDK_TARGET_STACKTRACE_SYMBOLS_NAME}")
set(SDK_V0_STACKTRACE_SYMBOLS_C
    "${CMAKE_CURRENT_BINARY_DIR}/generated/stacktrace/${SDK_V0_OUTPUT_PREFIX}_stacktrace_symbols.c")
set(SDK_TARGET_STACKTRACE_SCRIPT
    "${SDK_ROOT}/cmake/scripts/generate_stacktrace_symbols.py")
set(SDK_TARGET_OBJDUMP_SCRIPT
    "${SDK_ROOT}/cmake/scripts/generate_objdump.cmake")
set(SDK_TARGET_PACK_SCRIPT
    "${SDK_ROOT}/tools/imde/pack/pack_firmware.py")
if(DEFINED CONFIG_SECURE_IMAGE AND CONFIG_SECURE_IMAGE)
    set(SDK_TARGET_PACK_SCRIPT
        "${SDK_ROOT}/tools/secure_image/secure_image.py")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" -c "import cryptography"
        RESULT_VARIABLE _sdk_crypto_rc
        OUTPUT_QUIET ERROR_QUIET
        TIMEOUT 10)
    if(NOT _sdk_crypto_rc EQUAL 0)
        message(FATAL_ERROR
            "CONFIG_SECURE_IMAGE is enabled but the Python package "
            "'cryptography' is not importable by ${Python3_EXECUTABLE}. "
            "Install the distribution package python3-cryptography, or run "
            "`python3 -m pip install cryptography`, then reconfigure.")
    endif()
endif()

set(SDK_V0_BIN "${SDK_TARGET_BIN}")
if(SDK_TARGET_BUILD_V0_IMAGE)
    set(SDK_V0_MAP
        "${SDK_TARGET_ARTIFACT_DIR}/${SDK_V0_OUTPUT_PREFIX}.map")
    set(SDK_V0_BIN
        "${SDK_TARGET_ARTIFACT_DIR}/${SDK_V0_OUTPUT_PREFIX}.bin")
    set(SDK_V0_DISASM
        "${SDK_TARGET_ARTIFACT_DIR}/${SDK_V0_OUTPUT_PREFIX}.disasm")
    set(SDK_V0_LINKER_SCRIPT
        "${CMAKE_CURRENT_BINARY_DIR}/generated/linker/g32s10_v0.ld")
elseif(SDK_TARGET_EMBED_V0_IMAGE)
    if(NOT DEFINED CONFIG_G32S10_V1_BOOT_V0_BIN_FILE OR
       "${CONFIG_G32S10_V1_BOOT_V0_BIN_FILE}" STREQUAL "")
        message(FATAL_ERROR
            "CONFIG_G32S10_V1_BOOT_V0_BIN_FILE must be set when "
            "G32S10_V1_BOOT_V0 is enabled without BUILD_CORE_V0.")
    endif()

    set(SDK_V0_BIN "${CONFIG_G32S10_V1_BOOT_V0_BIN_FILE}")
    if(NOT IS_ABSOLUTE "${SDK_V0_BIN}")
        set(SDK_V0_BIN "${SDK_ROOT}/${SDK_V0_BIN}")
    endif()
    if(NOT EXISTS "${SDK_V0_BIN}")
        message(FATAL_ERROR
            "CONFIG_G32S10_V1_BOOT_V0_BIN_FILE points to a missing file: "
            "${SDK_V0_BIN}")
    endif()
endif()
set(G32S10_V0_BIN "${SDK_V0_BIN}")

function(sdk_target_normalize_v0_config)
    if(NOT DEFINED CONFIG_G32S10_V0_MEM_START OR
       "${CONFIG_G32S10_V0_MEM_START}" STREQUAL "")
        set(CONFIG_G32S10_V0_MEM_START "0x01000000" PARENT_SCOPE)
    endif()
    if(NOT DEFINED CONFIG_G32S10_V0_MEM_SIZE OR
       "${CONFIG_G32S10_V0_MEM_SIZE}" STREQUAL "")
        set(CONFIG_G32S10_V0_MEM_SIZE "0x01000000" PARENT_SCOPE)
    endif()
    if(NOT DEFINED CONFIG_G32S10_V0_SRAM_START OR
       "${CONFIG_G32S10_V0_SRAM_START}" STREQUAL "")
        set(CONFIG_G32S10_V0_SRAM_START "0x12000000" PARENT_SCOPE)
    endif()
    if(NOT DEFINED CONFIG_G32S10_V0_SRAM_SIZE OR
       "${CONFIG_G32S10_V0_SRAM_SIZE}" STREQUAL "")
        set(CONFIG_G32S10_V0_SRAM_SIZE "0x10000" PARENT_SCOPE)
    endif()
    if(NOT DEFINED CONFIG_G32S10_V0_SRAM_TEXT_SIZE OR
       "${CONFIG_G32S10_V0_SRAM_TEXT_SIZE}" STREQUAL "")
        set(CONFIG_G32S10_V0_SRAM_TEXT_SIZE "0x8000" PARENT_SCOPE)
    endif()
    if(NOT DEFINED CONFIG_G32S10_V0_STACK_SIZE OR
       "${CONFIG_G32S10_V0_STACK_SIZE}" STREQUAL "")
        set(CONFIG_G32S10_V0_STACK_SIZE "8192" PARENT_SCOPE)
    endif()
    if(NOT DEFINED CONFIG_G32S10_V0_UNCACHE_MEM_SIZE OR
       "${CONFIG_G32S10_V0_UNCACHE_MEM_SIZE}" STREQUAL "")
        set(CONFIG_G32S10_V0_UNCACHE_MEM_SIZE "4096" PARENT_SCOPE)
    endif()
endfunction()

function(sdk_target_select_v0_linker_script_template output_var)
    if(CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
        set(_v0_linker_template
            "${SDK_ROOT}/code/soc/g32s10/linker/v0/linker_sram_only.ld.in")
    else()
        set(_v0_linker_template
            "${SDK_ROOT}/code/soc/g32s10/linker/v0/linker.ld.in")
    endif()

    set(${output_var} "${_v0_linker_template}" PARENT_SCOPE)
endfunction()

function(sdk_target_configure_v0_linker linker_template linker_output)
    sdk_target_normalize_v0_config()

    if(CONFIG_DRIVER_PM)
        set(SDK_V0_PM_RESERVED_SIZE 0x400)
        set(SDK_V0_PM_PARTITION_SIZE 0x40)
        set(SDK_V0_RETENTION_STUB_STACK_SIZE 1024)
    else()
        set(SDK_V0_PM_RESERVED_SIZE 0)
        set(SDK_V0_PM_PARTITION_SIZE 0)
        set(SDK_V0_RETENTION_STUB_STACK_SIZE 0)
    endif()

    math(EXPR _uncache_size "${CONFIG_G32S10_V0_UNCACHE_MEM_SIZE}")
    math(EXPR _power2_mask "${_uncache_size} & (${_uncache_size} - 1)")
    math(EXPR _align_mask "${_uncache_size} % 4096")
    if(NOT _power2_mask EQUAL 0 OR NOT _align_mask EQUAL 0)
        message(FATAL_ERROR
            "CONFIG_G32S10_V0_UNCACHE_MEM_SIZE must be a 4 KiB aligned power of two.")
    endif()

    if(CONFIG_G32S10_V0_RUN_IN_SRAM OR CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
        set(_sram_region_start 0x12000000)
        set(_sram_region_end 0x12010000)
        math(EXPR _sram_start "${CONFIG_G32S10_V0_SRAM_START}")
        math(EXPR _sram_size "${CONFIG_G32S10_V0_SRAM_SIZE}")
        math(EXPR _sram_end "${_sram_start} + ${_sram_size}")
        if(NOT _sram_size GREATER 0)
            message(FATAL_ERROR
                "CONFIG_G32S10_V0_SRAM_SIZE must be greater than 0.")
        endif()
        if(_sram_start LESS _sram_region_start OR
           _sram_end GREATER _sram_region_end)
            message(FATAL_ERROR
                "CONFIG_G32S10_V0_SRAM_START/SIZE must stay within "
                "0x12000000-0x1200FFFF; start + size must not exceed "
                "0x12010000.")
        endif()
        if(CONFIG_DRIVER_PM AND _sram_end LESS _sram_region_end)
            message(FATAL_ERROR
                "CONFIG_G32S10_V0_SRAM_START/SIZE must end at 0x12010000 "
                "when PM is enabled so the V0/V1 retained SRAM partitions "
                "refer to the same physical window.")
        endif()
        if(CONFIG_DRIVER_PM AND _sram_size LESS_EQUAL SDK_V0_PM_RESERVED_SIZE)
            message(FATAL_ERROR
                "CONFIG_G32S10_V0_SRAM_SIZE must leave at least 1 KiB "
                "for the PM retention metadata window.")
        endif()
        if(CONFIG_G32S10_V0_RUN_IN_SRAM)
            math(EXPR _sram_text_size "${CONFIG_G32S10_V0_SRAM_TEXT_SIZE}")
            if(NOT _sram_text_size GREATER 0 OR _sram_text_size GREATER _sram_size)
                message(FATAL_ERROR
                    "CONFIG_G32S10_V0_SRAM_TEXT_SIZE must be greater than 0 and "
                    "no larger than CONFIG_G32S10_V0_SRAM_SIZE.")
            endif()
            math(EXPR _sram_data_size
                "${_sram_size} - ${SDK_V0_PM_RESERVED_SIZE}")
            if(CONFIG_DRIVER_PM AND
               _sram_text_size GREATER_EQUAL _sram_data_size)
                message(FATAL_ERROR
                    "CONFIG_G32S10_V0_SRAM_TEXT_SIZE must leave at least 1 KiB "
                    "for the PM retention metadata window.")
            endif()
        endif()
    endif()

    configure_file("${linker_template}" "${linker_output}" @ONLY)
endfunction()

function(sdk_target_configure_v1_linker linker_template linker_output)
    if(NOT DEFINED CONFIG_G32S10_V1_MEM_START OR
       "${CONFIG_G32S10_V1_MEM_START}" STREQUAL "")
        set(CONFIG_G32S10_V1_MEM_START "0x80000000")
    endif()
    if(NOT DEFINED CONFIG_G32S10_V1_MEM_SIZE OR
       "${CONFIG_G32S10_V1_MEM_SIZE}" STREQUAL "")
        set(CONFIG_G32S10_V1_MEM_SIZE "0x01000000")
    endif()

    math(EXPR _v1_mem_start "${CONFIG_G32S10_V1_MEM_START}")
    math(EXPR _v1_mem_size "${CONFIG_G32S10_V1_MEM_SIZE}")

    if(NOT _v1_mem_size GREATER 0)
        message(FATAL_ERROR
            "CONFIG_G32S10_V1_MEM_SIZE must be greater than 0.")
    endif()
    math(EXPR _start_align_mask "${_v1_mem_start} % 4096")
    if(NOT _start_align_mask EQUAL 0)
        message(FATAL_ERROR
            "CONFIG_G32S10_V1_MEM_START must be 4 KiB aligned.")
    endif()
    math(EXPR _size_align_mask "${_v1_mem_size} % 4096")
    if(NOT _size_align_mask EQUAL 0)
        message(FATAL_ERROR
            "CONFIG_G32S10_V1_MEM_SIZE must be 4 KiB aligned.")
    endif()
    if(_v1_mem_start LESS 0x80000000)
        message(FATAL_ERROR
            "CONFIG_G32S10_V1_MEM_START must stay inside the cached memory "
            "window that starts at 0x80000000; V1 runs with caches enabled.")
    endif()

    configure_file("${linker_template}" "${linker_output}" @ONLY)
endfunction()

function(sdk_target_configure_spl)
    set(_prepend_spl OFF)
    set(_pack_image OFF)

    if(DEFINED CONFIG_SECURE_IMAGE AND CONFIG_SECURE_IMAGE AND
       NOT SDK_TARGET_ENABLE_SPL_PACK)
        message(FATAL_ERROR
            "CONFIG_SECURE_IMAGE is not supported by this target because "
            "SPL packaging is disabled.")
    endif()

    if(SDK_TARGET_ENABLE_SPL_PACK AND
       DEFINED CONFIG_SECURE_IMAGE AND CONFIG_SECURE_IMAGE)
        set(_pack_image ON)
    endif()

    if(SDK_TARGET_ENABLE_SPL_PACK AND
       CONFIG_FIRMWARE_PREPEND_SPL)
        set(_pack_image ON)
        if(DEFINED CONFIG_SPL_BIN_FILE AND
           NOT "${CONFIG_SPL_BIN_FILE}" STREQUAL "")
            set(_prepend_spl ON)
        else()
            if(DEFINED CONFIG_SECURE_IMAGE AND CONFIG_SECURE_IMAGE)
                message(FATAL_ERROR
                    "CONFIG_FIRMWARE_PREPEND_SPL is enabled but "
                    "CONFIG_SPL_BIN_FILE is empty.")
            endif()
            set(_pack_image OFF)
            message(STATUS
                "CONFIG_FIRMWARE_PREPEND_SPL is enabled but "
                "CONFIG_SPL_BIN_FILE is empty; using the raw "
                "${SDK_TARGET_OUTPUT_PREFIX}.bin artifact.")
        endif()
    elseif(SDK_TARGET_ENABLE_SPL_PACK AND
           DEFINED CONFIG_SECURE_IMAGE AND CONFIG_SECURE_IMAGE)
        message(STATUS
            "CONFIG_SECURE_IMAGE is enabled without SPL prepending; "
            "the packed image starts with the security header.")
    endif()

    set(SDK_TARGET_PREPEND_SPL "${_prepend_spl}" PARENT_SCOPE)
    set(SDK_TARGET_PACK_IMAGE "${_pack_image}" PARENT_SCOPE)
endfunction()

function(sdk_collect_public_include_dirs output_var)
    file(GLOB_RECURSE _public_header_files
        "${SDK_ROOT}/code/include/*.h")

    set(_include_dirs "")
    foreach(_header_file IN LISTS _public_header_files)
        get_filename_component(_include_dir "${_header_file}" DIRECTORY)
        if(_include_dir MATCHES "/code/include/drivers/g32s10/plic/v[0-9]+$")
            continue()
        endif()
        list(APPEND _include_dirs "${_include_dir}")
    endforeach()

    list(APPEND _include_dirs "${SDK_ROOT}/code/include")
    list(APPEND _include_dirs "${SDK_ROOT}/code/include/soc/g32s10")
    list(REMOVE_DUPLICATES _include_dirs)
    set(${output_var} ${_include_dirs} PARENT_SCOPE)
endfunction()

function(sdk_target_set_elf_properties target_name output_name)
    set_target_properties(${target_name} PROPERTIES
        OUTPUT_NAME "${output_name}"
        SUFFIX ".elf"
        RUNTIME_OUTPUT_DIRECTORY "${SDK_TARGET_ARTIFACT_DIR}")
endfunction()

function(sdk_target_get_config_dir output_var core_name)
    if("${core_name}" STREQUAL "v0")
        set(_config_dir "${SDK_GENERATED_CONFIG_V0_DIR}")
    elseif("${core_name}" STREQUAL "v1")
        set(_config_dir "${SDK_GENERATED_CONFIG_V1_DIR}")
    else()
        message(FATAL_ERROR "Unsupported config core: ${core_name}")
    endif()

    if(NOT EXISTS "${_config_dir}/sdk_config.h")
        message(FATAL_ERROR
            "Missing target generated config: ${_config_dir}/sdk_config.h. "
            "Run `imde configure` to regenerate target-specific configs.")
    endif()

    set(${output_var} "${_config_dir}" PARENT_SCOPE)
endfunction()

# Create the per-image compile flag contexts shared by the image targets and
# all component libraries. Moving these flags out of the image targets is what
# allows component sources to live in their own static libraries.
function(sdk_target_create_flag_contexts)
    __imde_compute_contexts()

    set(_common_compile_options
        -mcmodel=medany
        # GCC treats main() as an ordinary, mangled function in freestanding C++.
        # Keep the C linkage that the SDK startup code expects.
        $<$<NOT:$<COMPILE_LANGUAGE:CXX>>:-ffreestanding>
        -fno-builtin
        -fno-stack-protector
        -fdata-sections
        -ffunction-sections
        # Keep runtime __FILE__ paths relative to the SDK without changing
        # debug information paths used by debuggers.
        "-fmacro-prefix-map=${SDK_ROOT}/="
        -Wall
        -Wextra
        $<$<COMPILE_LANGUAGE:C>:-Werror-implicit-function-declaration>
        $<$<COMPILE_LANGUAGE:C>:-std=gnu11>
        "$<$<COMPILE_LANGUAGE:C,CXX>:${SDK_TARGET_OPTIMIZATION_FLAG}>")
    if(CONFIG_THIRD_PARTY_CPP17)
        list(APPEND _common_compile_options $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    endif()
    if(CONFIG_SDK_GDB_DEBUG_INFO)
        list(APPEND _common_compile_options -ggdb)
    endif()
    if(CONFIG_SDK_KEEP_FRAME_POINTER)
        list(APPEND _common_compile_options
            "$<$<COMPILE_LANGUAGE:C,CXX>:-fno-omit-frame-pointer>")
    endif()

    if(IMDE_V1_CONTEXT)
        add_library(imde_flags_v1 INTERFACE)
        target_compile_options(imde_flags_v1 INTERFACE
            -march=${SDK_TARGET_MARCH}
            -mabi=${SDK_TARGET_MABI}
            ${SDK_TARGET_AIE_VECTOR_FLAGS}
            ${_common_compile_options})
        if(SDK_TARGET_COMPILE_DEFINITIONS)
            target_compile_definitions(imde_flags_v1 INTERFACE
                ${SDK_TARGET_COMPILE_DEFINITIONS})
        endif()
        sdk_target_get_config_dir(_v1_config_dir "v1")
        target_include_directories(imde_flags_v1 BEFORE INTERFACE
            "${SDK_NEWLIB_INCLUDE_DIR}"
            ${SDK_PUBLIC_INCLUDE_DIRS}
            "${SDK_TARGET_SOC_INCLUDE_DIR}"
            "${SDK_ROOT}/code/soc/g32s10/system/interrupt"
            "${_v1_config_dir}")
        if(CONFIG_DRIVER_PLIC_V1)
            target_include_directories(imde_flags_v1 INTERFACE
                "${SDK_ROOT}/code/include/drivers/g32s10/plic/v1")
        endif()
    endif()

    if(IMDE_V0_CONTEXT OR IMDE_V0_SECONDARY)
        add_library(imde_flags_v0 INTERFACE)
        target_compile_options(imde_flags_v0 INTERFACE
            -march=rv32imc
            -mabi=ilp32
            ${_common_compile_options})
        if(CONFIG_G32S10_V0_RUN_IN_SRAM)
            target_compile_definitions(imde_flags_v0 INTERFACE
                APP_libmcu_sram_text_section=1)
        endif()
        sdk_target_get_config_dir(_v0_config_dir "v0")
        target_include_directories(imde_flags_v0 BEFORE INTERFACE
            "${SDK_NEWLIB_NANO_INCLUDE_DIR}"
            "${SDK_NEWLIB_INCLUDE_DIR}"
            ${SDK_PUBLIC_INCLUDE_DIRS}
            "${SDK_TARGET_SOC_INCLUDE_DIR}"
            "${SDK_ROOT}/code/soc/g32s10/system/interrupt"
            "${_v0_config_dir}")
        if(CONFIG_DRIVER_PLIC_V0)
            target_include_directories(imde_flags_v0 INTERFACE
                "${SDK_ROOT}/code/include/drivers/g32s10/plic/v0")
        endif()
    endif()
endfunction()

function(sdk_configure_elf_target target_name map_file linker_script march mabi)
    # Compile options, definitions, and the global include baseline live in
    # the per-image flag contexts (imde_flags_v0/imde_flags_v1) shared by the
    # image target and every component library compiled for that image.
    if("${SDK_TARGET_CORE_NAME}" STREQUAL "v0")
        target_link_libraries(${target_name} PRIVATE imde_flags_v0)
    else()
        target_link_libraries(${target_name} PRIVATE imde_flags_v1)
    endif()

    target_link_options(${target_name} PRIVATE
        -march=${march}
        -mabi=${mabi}
        ${SDK_TARGET_AIE_VECTOR_FLAGS}
        -mcmodel=medany
        -nostdlib
        -nostartfiles
        -static
        -Wl,--build-id=none
        -Wl,--gc-sections
        -Wl,-Map=${map_file}
        -T${linker_script})

    set_target_properties(${target_name} PROPERTIES
        LINK_DEPENDS "${linker_script}")
endfunction()

function(sdk_configure_v0_image_target target_name map_file linker_script)
    target_link_libraries(${target_name} PRIVATE imde_flags_v0)

    target_link_options(${target_name} PRIVATE
        -march=rv32imc
        -mabi=ilp32
        -mcmodel=medany
        -nostdlib
        -nostartfiles
        -static
        -Wl,--build-id=none
        -Wl,--gc-sections
        -Wl,-Map=${map_file}
        -T${linker_script})

    set_target_properties(${target_name} PROPERTIES
        LINK_DEPENDS "${linker_script}")
endfunction()

function(sdk_target_add_firmware_target)
    add_executable(${SDK_FIRMWARE_TARGET})
    sdk_target_set_elf_properties(${SDK_FIRMWARE_TARGET}
        "${SDK_TARGET_OUTPUT_PREFIX}")
    sdk_configure_elf_target(
        ${SDK_FIRMWARE_TARGET}
        "${SDK_TARGET_MAP}"
        "${SDK_TARGET_LINKER_SCRIPT}"
        "${SDK_TARGET_MARCH}"
        "${SDK_TARGET_MABI}")
endfunction()

function(sdk_target_add_v0_image_target)
    if(NOT SDK_TARGET_BUILD_V0_IMAGE)
        return()
    endif()

    add_executable(${SDK_V0_IMAGE_TARGET})
    sdk_target_set_elf_properties(${SDK_V0_IMAGE_TARGET}
        "${SDK_V0_OUTPUT_PREFIX}")
    sdk_configure_v0_image_target(
        ${SDK_V0_IMAGE_TARGET}
        "${SDK_V0_MAP}"
        "${SDK_V0_LINKER_SCRIPT}")
endfunction()

function(sdk_target_replace_source target_name original_source
         replacement_source description)
    if(NOT IS_ABSOLUTE "${replacement_source}")
        set(replacement_source "${SDK_ROOT}/${replacement_source}")
    endif()
    get_filename_component(replacement_source
        "${replacement_source}" ABSOLUTE)
    get_filename_component(original_source "${original_source}" ABSOLUTE)

    if(NOT EXISTS "${replacement_source}")
        message(FATAL_ERROR
            "${description} source does not exist: ${replacement_source}")
    endif()

    get_target_property(_target_sources ${target_name} SOURCES)
    list(FIND _target_sources "${original_source}" _source_index)
    if(_source_index EQUAL -1)
        message(FATAL_ERROR
            "Cannot replace ${description} source; target ${target_name} "
            "does not contain ${original_source}")
    endif()

    list(REMOVE_AT _target_sources ${_source_index})
    list(INSERT _target_sources ${_source_index} "${replacement_source}")
    set_property(TARGET ${target_name} PROPERTY SOURCES ${_target_sources})
    message(STATUS "SDK ${description}: ${replacement_source}")
endfunction()

function(sdk_target_include_sources)
    foreach(_source_list IN LISTS SDK_TARGET_SOURCE_LISTS)
        include("${_source_list}")
    endforeach()

    if(DEFINED SDK_V1_INIT_SOURCE AND
       NOT "${SDK_V1_INIT_SOURCE}" STREQUAL "")
        sdk_target_replace_source(
            ${SDK_FIRMWARE_TARGET}
            "${SDK_ROOT}/main/core_v1/init.c"
            "${SDK_V1_INIT_SOURCE}"
            "V1 initialization")
    endif()

    if(DEFINED SDK_V0_APP_SOURCE AND
       NOT "${SDK_V0_APP_SOURCE}" STREQUAL "" AND
       TARGET ${SDK_V0_IMAGE_TARGET})
        sdk_target_replace_source(
            ${SDK_V0_IMAGE_TARGET}
            "${SDK_ROOT}/main/core_v0/main.c"
            "${SDK_V0_APP_SOURCE}"
            "V0 application")
    endif()
endfunction()

function(sdk_target_add_v1_stacktrace_symbols)
    if(NOT CONFIG_BUILD_CORE_V1 OR NOT CONFIG_STACKTRACE_SYMBOLS)
        return()
    endif()

    get_target_property(_prelink_sources ${SDK_FIRMWARE_TARGET} SOURCES)
    get_property(_prelink_exclude_sources GLOBAL PROPERTY
        SDK_PRELINK_EXCLUDE_SOURCES)
    if(_prelink_exclude_sources)
        list(REMOVE_ITEM _prelink_sources ${_prelink_exclude_sources})
    endif()
    get_property(_prelink_extra_sources GLOBAL PROPERTY
        SDK_PRELINK_EXTRA_SOURCES)
    if(_prelink_extra_sources)
        list(APPEND _prelink_sources ${_prelink_extra_sources})
    endif()

    add_executable(${SDK_PRELINK_TARGET} ${_prelink_sources})
    sdk_target_set_elf_properties(${SDK_PRELINK_TARGET}
        "${SDK_TARGET_PRELINK_OUTPUT_PREFIX}")
    sdk_configure_elf_target(
        ${SDK_PRELINK_TARGET}
        "${SDK_TARGET_PRELINK_MAP}"
        "${SDK_TARGET_LINKER_SCRIPT}"
        "${SDK_TARGET_MARCH}"
        "${SDK_TARGET_MABI}")

    get_target_property(_final_include_dirs
        ${SDK_FIRMWARE_TARGET} INCLUDE_DIRECTORIES)
    if(_final_include_dirs)
        target_include_directories(${SDK_PRELINK_TARGET} PRIVATE
            ${_final_include_dirs})
    endif()

    get_target_property(_final_compile_defs
        ${SDK_FIRMWARE_TARGET} COMPILE_DEFINITIONS)
    if(_final_compile_defs)
        target_compile_definitions(${SDK_PRELINK_TARGET} PRIVATE
            ${_final_compile_defs})
    endif()

    # The prelink executable uses the final firmware's sources to generate
    # stacktrace symbols, so it must carry the same static-library dependencies.
    get_target_property(_final_link_libraries
        ${SDK_FIRMWARE_TARGET} LINK_LIBRARIES)
    if(_final_link_libraries)
        target_link_libraries(${SDK_PRELINK_TARGET} PRIVATE
            ${_final_link_libraries})
    endif()

    get_property(_prelink_extra_link_options GLOBAL PROPERTY
        SDK_PRELINK_EXTRA_LINK_OPTIONS)
    if(_prelink_extra_link_options)
        target_link_options(${SDK_PRELINK_TARGET} PRIVATE
            ${_prelink_extra_link_options})
    endif()

    set_source_files_properties("${SDK_TARGET_STACKTRACE_SYMBOLS_C}"
        PROPERTIES GENERATED TRUE)
    add_custom_command(
        OUTPUT "${SDK_TARGET_STACKTRACE_SYMBOLS_C}"
        COMMAND ${Python3_EXECUTABLE}
                "${SDK_TARGET_STACKTRACE_SCRIPT}"
                --nm "${CMAKE_NM}"
                --elf $<TARGET_FILE:${SDK_PRELINK_TARGET}>
                --output "${SDK_TARGET_STACKTRACE_SYMBOLS_C}"
        DEPENDS ${SDK_PRELINK_TARGET}
                "${SDK_TARGET_STACKTRACE_SCRIPT}"
        VERBATIM)

    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${SDK_TARGET_STACKTRACE_SYMBOLS_C}")
endfunction()

function(sdk_target_add_v0_stacktrace_symbols)
    if(NOT CONFIG_G32S10_V0_STACKTRACE_SYMBOLS OR
       NOT TARGET ${SDK_V0_IMAGE_TARGET})
        return()
    endif()

    get_target_property(_v0_prelink_sources ${SDK_V0_IMAGE_TARGET} SOURCES)
    if(NOT _v0_prelink_sources)
        return()
    endif()
    list(REMOVE_ITEM _v0_prelink_sources "${SDK_V0_STACKTRACE_SYMBOLS_C}")

    set(_v0_prelink_linker_script "${SDK_TARGET_LINKER_SCRIPT}")
    if(SDK_TARGET_BUILD_V0_IMAGE)
        set(_v0_prelink_linker_script "${SDK_V0_LINKER_SCRIPT}")
    endif()

    add_executable(${SDK_V0_PRELINK_TARGET} ${_v0_prelink_sources})
    sdk_target_set_elf_properties(${SDK_V0_PRELINK_TARGET}
        "${SDK_V0_PRELINK_OUTPUT_PREFIX}")
    sdk_configure_v0_image_target(
        ${SDK_V0_PRELINK_TARGET}
        "${SDK_V0_PRELINK_MAP}"
        "${_v0_prelink_linker_script}")

    get_target_property(_v0_include_dirs
        ${SDK_V0_IMAGE_TARGET} INCLUDE_DIRECTORIES)
    if(_v0_include_dirs)
        target_include_directories(${SDK_V0_PRELINK_TARGET} PRIVATE
            ${_v0_include_dirs})
    endif()

    get_target_property(_v0_compile_defs
        ${SDK_V0_IMAGE_TARGET} COMPILE_DEFINITIONS)
    if(_v0_compile_defs)
        target_compile_definitions(${SDK_V0_PRELINK_TARGET} PRIVATE
            ${_v0_compile_defs})
    endif()

    set_source_files_properties("${SDK_V0_STACKTRACE_SYMBOLS_C}"
        PROPERTIES GENERATED TRUE)
    add_custom_command(
        OUTPUT "${SDK_V0_STACKTRACE_SYMBOLS_C}"
        COMMAND ${Python3_EXECUTABLE}
                "${SDK_TARGET_STACKTRACE_SCRIPT}"
                --nm "${CMAKE_NM}"
                --elf $<TARGET_FILE:${SDK_V0_PRELINK_TARGET}>
                --output "${SDK_V0_STACKTRACE_SYMBOLS_C}"
        DEPENDS ${SDK_V0_PRELINK_TARGET}
                "${SDK_TARGET_STACKTRACE_SCRIPT}"
        VERBATIM)

    target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
        "${SDK_V0_STACKTRACE_SYMBOLS_C}")
endfunction()

function(sdk_target_add_binary_artifact)
    add_custom_command(
        OUTPUT "${SDK_TARGET_BIN}"
        COMMAND ${CMAKE_OBJCOPY} -O binary
                $<TARGET_FILE:${SDK_FIRMWARE_TARGET}>
                "${SDK_TARGET_BIN}"
        DEPENDS ${SDK_FIRMWARE_TARGET}
        VERBATIM)

    add_custom_target(${SDK_FIRMWARE_BIN_TARGET} ALL
        DEPENDS "${SDK_TARGET_BIN}")
endfunction()

function(sdk_target_add_disasm_artifact)
    if(NOT CONFIG_SDK_GENERATE_DISASM)
        return()
    endif()

    add_custom_command(
        OUTPUT "${SDK_TARGET_DISASM}"
        COMMAND ${CMAKE_COMMAND}
                -DOBJDUMP=${CMAKE_OBJDUMP}
                -DINPUT=$<TARGET_FILE:${SDK_FIRMWARE_TARGET}>
                -DOUTPUT=${SDK_TARGET_DISASM}
                -P "${SDK_TARGET_OBJDUMP_SCRIPT}"
        DEPENDS ${SDK_FIRMWARE_TARGET}
                "${SDK_TARGET_OBJDUMP_SCRIPT}"
        VERBATIM)
endfunction()

function(sdk_target_add_dump_artifact)
    if(NOT CONFIG_SDK_GENERATE_DUMP)
        return()
    endif()

    add_custom_command(
        OUTPUT "${SDK_TARGET_DUMP}"
        COMMAND ${CMAKE_COMMAND}
                -DOBJDUMP=${CMAKE_OBJDUMP}
                -DOBJDUMP_FLAGS=-d
                -DINPUT=$<TARGET_FILE:${SDK_FIRMWARE_TARGET}>
                -DOUTPUT=${SDK_TARGET_DUMP}
                -P "${SDK_TARGET_OBJDUMP_SCRIPT}"
        DEPENDS ${SDK_FIRMWARE_TARGET}
                "${SDK_TARGET_OBJDUMP_SCRIPT}"
        VERBATIM)
endfunction()

function(sdk_target_add_packed_artifact)
    if(NOT SDK_TARGET_PACK_IMAGE)
        return()
    endif()

    set(_pack_depends
        "${SDK_TARGET_BIN}"
        "${SDK_TARGET_PACK_SCRIPT}"
        "${SDK_DOT_CONFIG}")
    set(_pack_spl_arg "")
    if(SDK_TARGET_PREPEND_SPL AND
       DEFINED CONFIG_SECURE_IMAGE AND CONFIG_SECURE_IMAGE)
        set(_spl_source "${CONFIG_SPL_BIN_FILE}")
        if(NOT IS_ABSOLUTE "${_spl_source}")
            set(_spl_source "${SDK_ROOT}/${_spl_source}")
        endif()

        set(_spl_tool_dir "${SDK_ROOT}/tools/secure_image/spl_head")
        set(_spl_json "${SDK_ROOT}/tools/secure_image/secure_image.json")
        if(DEFINED CONFIG_SECURE_IMAGE_CONFIG AND
           NOT "${CONFIG_SECURE_IMAGE_CONFIG}" STREQUAL "")
            set(_spl_json "${CONFIG_SECURE_IMAGE_CONFIG}")
            if(NOT IS_ABSOLUTE "${_spl_json}")
                set(_spl_json "${SDK_ROOT}/${_spl_json}")
            endif()
        endif()

        # Bootable SPL produced from the configured base image; the pack tool
        # prepends this artifact instead of the raw SPL file.
        set(_spl_secure_bin
            "${SDK_TARGET_ARTIFACT_DIR}/${SDK_TARGET_OUTPUT_PREFIX}-spl-scboot.bin")
        set(_spl_prepare_args
            --base "${_spl_source}"
            --output "${_spl_secure_bin}"
            --config "${SDK_DOT_CONFIG}"
            --json "${_spl_json}")

        add_custom_command(
            OUTPUT "${_spl_secure_bin}"
            COMMAND ${Python3_EXECUTABLE}
                    "${_spl_tool_dir}/spl_prepare.py" ${_spl_prepare_args}
            DEPENDS "${_spl_source}"
                    "${SDK_DOT_CONFIG}"
                    "${_spl_json}"
                    "${_spl_tool_dir}/spl_prepare.py"
                    "${_spl_tool_dir}/spl_crypt.py"
                    "${_spl_tool_dir}/spl_sign.py"
                    "${_spl_tool_dir}/spl_head_config.c"
                    "${_spl_tool_dir}/spl_head_config.h"
            VERBATIM)

        set(_pack_spl_arg --spl "${_spl_secure_bin}")
        list(APPEND _pack_depends "${_spl_secure_bin}")
    endif()

    if(DEFINED CONFIG_SECURE_IMAGE AND CONFIG_SECURE_IMAGE)
        if(DEFINED CONFIG_SECURE_IMAGE_CONFIG AND
           NOT "${CONFIG_SECURE_IMAGE_CONFIG}" STREQUAL "")
            set(_secure_config "${CONFIG_SECURE_IMAGE_CONFIG}")
            if(NOT IS_ABSOLUTE "${_secure_config}")
                set(_secure_config "${SDK_ROOT}/${_secure_config}")
            endif()
        else()
            set(_secure_config
                "${SDK_ROOT}/tools/secure_image/secure_image.json")
        endif()
        if(NOT EXISTS "${_secure_config}")
            message(FATAL_ERROR
                "Secure image parameter JSON does not exist: ${_secure_config}")
        endif()
        list(APPEND _pack_depends "${_secure_config}")
    endif()

    add_custom_command(
        OUTPUT "${SDK_TARGET_PACKED_BIN}"
        COMMAND ${Python3_EXECUTABLE}
                "${SDK_TARGET_PACK_SCRIPT}"
                --payload "${SDK_TARGET_BIN}"
                --output "${SDK_TARGET_PACKED_BIN}"
                --config "${SDK_DOT_CONFIG}"
                --sdk-root "${SDK_ROOT}"
                ${_pack_spl_arg}
        DEPENDS ${_pack_depends}
        VERBATIM)

    add_custom_target(${SDK_FIRMWARE_PACK_TARGET} ALL
        DEPENDS "${SDK_TARGET_PACKED_BIN}")
endfunction()

function(sdk_target_add_v0_image_artifacts)
    if(NOT SDK_TARGET_BUILD_V0_IMAGE)
        return()
    endif()

    add_custom_command(
        OUTPUT "${SDK_V0_BIN}"
        COMMAND ${CMAKE_OBJCOPY} -O binary
                $<TARGET_FILE:${SDK_V0_IMAGE_TARGET}>
                "${SDK_V0_BIN}"
        DEPENDS ${SDK_V0_IMAGE_TARGET}
        VERBATIM)

    add_custom_target(${SDK_V0_IMAGE_TARGET}_bin ALL
        DEPENDS "${SDK_V0_BIN}")

    if(CONFIG_SDK_GENERATE_DISASM)
        add_custom_command(
            OUTPUT "${SDK_V0_DISASM}"
            COMMAND ${CMAKE_COMMAND}
                    -DOBJDUMP=${CMAKE_OBJDUMP}
                    -DINPUT=$<TARGET_FILE:${SDK_V0_IMAGE_TARGET}>
                    -DOUTPUT=${SDK_V0_DISASM}
                    -P "${SDK_TARGET_OBJDUMP_SCRIPT}"
            DEPENDS ${SDK_V0_IMAGE_TARGET}
                    "${SDK_TARGET_OBJDUMP_SCRIPT}"
            VERBATIM)
    endif()

    set(_v0_artifact_depends
        ${SDK_V0_IMAGE_TARGET}
        "${SDK_V0_BIN}")
    if(CONFIG_SDK_GENERATE_DISASM)
        list(APPEND _v0_artifact_depends "${SDK_V0_DISASM}")
    endif()

    add_custom_target(${SDK_V0_IMAGE_TARGET}_artifacts ALL
        DEPENDS ${_v0_artifact_depends})

    if(CONFIG_G32S10_V1_BOOT_V0)
        add_dependencies(${SDK_FIRMWARE_TARGET} ${SDK_V0_IMAGE_TARGET}_bin)
    endif()
endfunction()

function(sdk_target_add_artifacts_target)
    set(_artifact_depends
        ${SDK_FIRMWARE_TARGET}
        "${SDK_TARGET_BIN}")

    if(CONFIG_SDK_GENERATE_DISASM)
        list(APPEND _artifact_depends "${SDK_TARGET_DISASM}")
    endif()
    if(CONFIG_SDK_GENERATE_DUMP)
        list(APPEND _artifact_depends "${SDK_TARGET_DUMP}")
    endif()

    if(SDK_TARGET_PACK_IMAGE)
        list(APPEND _artifact_depends "${SDK_TARGET_PACKED_BIN}")
    endif()

    add_custom_target(${SDK_FIRMWARE_ARTIFACTS_TARGET} ALL
        DEPENDS ${_artifact_depends})
endfunction()

if(SDK_TARGET_BUILD_V0_IMAGE AND
   (NOT DEFINED SDK_V0_LINKER_SCRIPT_TEMPLATE OR
    "${SDK_V0_LINKER_SCRIPT_TEMPLATE}" STREQUAL ""))
    sdk_target_select_v0_linker_script_template(SDK_V0_LINKER_SCRIPT_TEMPLATE)
endif()

if(SDK_TARGET_LINKER_SCRIPT_TEMPLATE)
    if("${SDK_TARGET_CORE_NAME}" STREQUAL "v0")
        sdk_target_configure_v0_linker(
            "${SDK_TARGET_LINKER_SCRIPT_TEMPLATE}"
            "${SDK_TARGET_LINKER_SCRIPT}")
    else()
        sdk_target_configure_v1_linker(
            "${SDK_TARGET_LINKER_SCRIPT_TEMPLATE}"
            "${SDK_TARGET_LINKER_SCRIPT}")
    endif()
endif()
if(SDK_TARGET_BUILD_V0_IMAGE)
    sdk_target_configure_v0_linker(
        "${SDK_V0_LINKER_SCRIPT_TEMPLATE}"
        "${SDK_V0_LINKER_SCRIPT}")
endif()

sdk_target_configure_spl()
sdk_collect_public_include_dirs(SDK_PUBLIC_INCLUDE_DIRS)
sdk_target_create_flag_contexts()
if(CONFIG_THIRD_PARTY_CPP17)
    imde_cpp17_register()
endif()

file(MAKE_DIRECTORY "${SDK_TARGET_ARTIFACT_DIR}")

sdk_target_add_firmware_target()
sdk_target_add_v0_image_target()
sdk_target_include_sources()
imde_link_components()
sdk_target_add_v1_stacktrace_symbols()
sdk_target_add_v0_stacktrace_symbols()
sdk_target_add_v0_image_artifacts()
sdk_target_add_binary_artifact()
sdk_target_add_disasm_artifact()
sdk_target_add_dump_artifact()
sdk_target_add_packed_artifact()
sdk_target_add_artifacts_target()

add_custom_command(TARGET ${SDK_FIRMWARE_TARGET} POST_BUILD
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${SDK_FIRMWARE_TARGET}>
    VERBATIM)
