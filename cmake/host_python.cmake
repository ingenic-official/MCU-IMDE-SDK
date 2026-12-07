# Resolve the host Python 3 interpreter used by build-time codegen scripts
# (stacktrace symbol generation, firmware packing). Those scripts are invoked
# through the Python3_EXECUTABLE cache variable.
#
# Resolution order (a developer's own interpreter wins; the bundled one is the
# fallback):
#   1. An already-usable Python3_EXECUTABLE (e.g. -DPython3_EXECUTABLE=...).
#   2. A real Python 3.10+ found on PATH (python3, then python).
#   3. The Python imde is running on, injected as IMDE_PYTHON, or the bundled
#      Python derived under tools/python/<platform> for direct-cmake runs.
#
# The Microsoft Store "python.exe" stub (WindowsApps\python.exe) is rejected:
# it is not a real interpreter, so scripts would run as a no-op and silently
# break codegen steps that expect a generated file to appear.

include_guard(GLOBAL)

function(sdk_python_is_usable candidate out_result)
    set(${out_result} FALSE PARENT_SCOPE)
    if(NOT candidate OR NOT EXISTS "${candidate}")
        return()
    endif()

    # Reject the Microsoft Store stub outright. Use CMAKE_HOST_WIN32 (the build
    # host) rather than WIN32, which reflects the cross-compiled *target*.
    if(CMAKE_HOST_WIN32 AND "${candidate}" MATCHES "WindowsApps")
        return()
    endif()

    # Must be a real Python 3.10+ (matches imde's own minimum).
    execute_process(
        COMMAND "${candidate}" -c
                "import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)"
        RESULT_VARIABLE _sdk_py_rc
        OUTPUT_VARIABLE _sdk_py_out
        ERROR_VARIABLE _sdk_py_err
        TIMEOUT 10)

    if(_sdk_py_rc EQUAL 0)
        set(${out_result} TRUE PARENT_SCOPE)
    endif()
endfunction()

# 1. Respect an existing usable value.
if(DEFINED Python3_EXECUTABLE AND NOT "${Python3_EXECUTABLE}" STREQUAL "")
    sdk_python_is_usable("${Python3_EXECUTABLE}" _sdk_existing_usable)
    if(_sdk_existing_usable)
        return()
    endif()
endif()

# 2. A real system Python 3 on PATH (python3 first, then python). A shared
#    cache variable would leak across loop iterations, so it is unset after
#    each probe.
set(_sdk_system_python "")
foreach(_sdk_python_name IN ITEMS python3 python)
    find_program(_sdk_probe NAMES ${_sdk_python_name})
    if(_sdk_probe AND NOT _sdk_probe MATCHES "-NOTFOUND$")
        sdk_python_is_usable("${_sdk_probe}" _sdk_name_usable)
        if(_sdk_name_usable)
            set(_sdk_system_python "${_sdk_probe}")
            break()
        endif()
    endif()
    unset(_sdk_probe)
    unset(_sdk_probe CACHE)
endforeach()

# 3. Interpreter fallback. imde injects IMDE_PYTHON (the interpreter it is
#    running on, always a real Python 3.10+); when cmake is invoked directly
#    (bypassing imde), derive the bundled Python under tools/python/<platform>.
#    Keep the derived paths in sync with imde.json.
set(_sdk_bundled_python "")
if(DEFINED IMDE_PYTHON AND NOT "${IMDE_PYTHON}" STREQUAL "")
    set(_sdk_bundled_python "${IMDE_PYTHON}")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
    set(_sdk_bundled_python "${SDK_ROOT}/tools/python/windows/python.exe")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
        set(_sdk_bundled_python "${SDK_ROOT}/tools/python/macos-arm64/bin/python3")
    else()
        set(_sdk_bundled_python "${SDK_ROOT}/tools/python/macos/bin/python3")
    endif()
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(_sdk_bundled_python "${SDK_ROOT}/tools/python/linux/bin/python3")
endif()

set(_sdk_resolved_python "")
if(_sdk_system_python)
    set(_sdk_resolved_python "${_sdk_system_python}")
elseif(NOT "${_sdk_bundled_python}" STREQUAL "")
    sdk_python_is_usable("${_sdk_bundled_python}" _sdk_bundled_usable)
    if(_sdk_bundled_usable)
        set(_sdk_resolved_python "${_sdk_bundled_python}")
    endif()
endif()

if("${_sdk_resolved_python}" STREQUAL "")
    message(FATAL_ERROR
        "No usable Python 3.10+ interpreter found for build-time codegen. "
        "Install Python 3.10+ or run `imde doctor` to provision the bundled "
        "Python, then reconfigure.")
endif()

set(Python3_EXECUTABLE "${_sdk_resolved_python}" CACHE FILEPATH
    "Host Python 3 interpreter used for build-time codegen" FORCE)
message(STATUS "Host Python for codegen: ${Python3_EXECUTABLE}")
