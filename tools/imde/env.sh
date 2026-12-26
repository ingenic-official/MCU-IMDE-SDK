#!/usr/bin/env bash
# Source this file to validate and repair the host tools for this SDK and
# activate the SDK-managed environment in the current shell session. Run it
# again in every new terminal, or to refresh/switch SDKs in the same terminal.

# Guard: this script must be sourced from bash/zsh where the script path is available.
if [ -n "${BASH_SOURCE[0]:-}" ]; then
    _IMDE_ENV_SOURCE="${BASH_SOURCE[0]}"
elif [ -n "${ZSH_VERSION:-}" ]; then
    _IMDE_ENV_SOURCE="${(%):-%x}"
else
    echo "error: env.sh must be sourced from bash or zsh. Run: source tools/imde/env.sh" >&2
    return 1 2>/dev/null || exit 1
fi

# Resolve script directory. Prefer realpath when available (avoids cd+pwd issues).
if command -v realpath >/dev/null 2>&1; then
    _SCRIPT_DIR="$(dirname "$(realpath "${_IMDE_ENV_SOURCE}")")"
else
    _SCRIPT_DIR="$(cd -- "$(dirname -- "${_IMDE_ENV_SOURCE}")" && pwd)"
fi

_PROJECT_ROOT="$(cd -- "${_SCRIPT_DIR}/../.." && pwd)"
_imde_cleanup() {
    unset _IMDE_DOCTOR_JSON _IMDE_ACTIVATION
    unset _IMDE_DOCTOR_RC _IMDE_ACTIVATION_RC
    unset _IMDE_ACTIVATION_PLATFORM _IMDE_ACTIVATION_PYTHON _IMDE_ACTIVATION_PYTHON_OK
    unset _IMDE_SDK_BIN _IMDE_ENV_SOURCE _IMDE_ACTIVATION_PYTHON_ARGS _imde_python_candidate
    unset -f _imde_shell_quote _imde_path_has _imde_python_usable
    unset -f _imde_cleanup
    return "${1:-1}"
}
_imde_shell_quote() {
    printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\"'\\\"'/g")"
}
_imde_path_has() {
    case ":${PATH:-}:" in
        *":$1:"*) return 0 ;;
        *) return 1 ;;
    esac
}
_imde_python_usable() {
    if [ -x "$1" ] || command -v "$1" >/dev/null 2>&1; then
        "$1" -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >/dev/null 2>&1
        return $?
    fi
    return 1
}
_IMDE_SDK_BIN="$(_imde_shell_quote "${_PROJECT_ROOT}/tools/imde/bin")"

# If this shell still has another IMDE SDK activated, strip IMDE's previous
# managed paths and restore pre-activation variable values before validation.
# This keeps the previous SDK from making `imde doctor` validate the wrong
# environment, while preserving empty PATH segments and manual user edits.
if [ -n "${__IMDE_ACTIVE_ENV_ROOTS:-}${__IMDE_ACTIVE_ENV_VAR_NAMES:-}" ]; then
    _imde_doctor_previous_roots=${__IMDE_ACTIVE_ENV_ROOTS:-}
    _imde_doctor_remaining_path=''
    _imde_doctor_path_seen=0
    _imde_doctor_path_scan=${PATH:-}
    _imde_doctor_path_has_more=1
    while [ "$_imde_doctor_path_has_more" = 1 ]; do
        case "$_imde_doctor_path_scan" in
            *:*)
                _imde_doctor_entry=${_imde_doctor_path_scan%%:*}
                _imde_doctor_path_scan=${_imde_doctor_path_scan#*:}
                _imde_doctor_path_has_more=1
                ;;
            *)
                _imde_doctor_entry=$_imde_doctor_path_scan
                _imde_doctor_path_scan=''
                _imde_doctor_path_has_more=0
                ;;
        esac
        _imde_doctor_managed=
        _imde_doctor_roots_scan=$_imde_doctor_previous_roots
        while [ -n "$_imde_doctor_roots_scan" ]; do
            case "$_imde_doctor_roots_scan" in
                *:*)
                    _imde_doctor_root=${_imde_doctor_roots_scan%%:*}
                    _imde_doctor_roots_scan=${_imde_doctor_roots_scan#*:}
                    ;;
                *)
                    _imde_doctor_root=$_imde_doctor_roots_scan
                    _imde_doctor_roots_scan=''
                    ;;
            esac
            if [ -n "$_imde_doctor_entry" ] && [ "$_imde_doctor_entry" = "$_imde_doctor_root" ]; then
                _imde_doctor_managed=1
                break
            fi
        done
        if [ -z "$_imde_doctor_managed" ]; then
            if [ "$_imde_doctor_path_seen" = 1 ]; then
                _imde_doctor_remaining_path="${_imde_doctor_remaining_path}:"
            fi
            _imde_doctor_remaining_path="${_imde_doctor_remaining_path}${_imde_doctor_entry}"
            _imde_doctor_path_seen=1
        fi
    done
    PATH=$_imde_doctor_remaining_path
    export PATH

    _imde_doctor_vars=${__IMDE_ACTIVE_ENV_VAR_NAMES:-}
    while [ -n "$_imde_doctor_vars" ]; do
        _imde_doctor_var=${_imde_doctor_vars%% *}
        case "$_imde_doctor_vars" in
            *" "*) _imde_doctor_vars=${_imde_doctor_vars#* } ;;
            *) _imde_doctor_vars='' ;;
        esac
        case "$_imde_doctor_var" in
            ''|*[!A-Za-z0-9_]*|[0-9]*) continue ;;
        esac
        eval "_imde_doctor_current=\${$_imde_doctor_var-__IMDE_UNSET__}"
        _imde_doctor_expected_var="__IMDE_ACTIVE_ENV_VALUE_${_imde_doctor_var}"
        eval "_imde_doctor_expected=\${${_imde_doctor_expected_var}-__IMDE_UNSET__}"
        if [ "$_imde_doctor_current" = "$_imde_doctor_expected" ]; then
            _imde_doctor_prev_set_var="__IMDE_ACTIVE_ENV_PREV_SET_${_imde_doctor_var}"
            _imde_doctor_prev_value_var="__IMDE_ACTIVE_ENV_PREV_VALUE_${_imde_doctor_var}"
            eval "_imde_doctor_was_set=\${${_imde_doctor_prev_set_var}-0}"
            eval "_imde_doctor_original=\${${_imde_doctor_prev_value_var}-}"
            if [ "$_imde_doctor_was_set" = "1" ]; then
                eval "export ${_imde_doctor_var}=\"\$_imde_doctor_original\""
            else
                unset "$_imde_doctor_var"
            fi
        fi
        unset "__IMDE_ACTIVE_ENV_VALUE_${_imde_doctor_var}"
        unset "__IMDE_ACTIVE_ENV_PREV_SET_${_imde_doctor_var}"
        unset "__IMDE_ACTIVE_ENV_PREV_VALUE_${_imde_doctor_var}"
    done
    unset __IMDE_ACTIVE_ENV_FILE __IMDE_ACTIVE_ENV_ROOTS __IMDE_ACTIVE_ENV_VAR_NAMES
    unset __IMDE_ACTIVE_SDK_ROOT
    unset _imde_doctor_previous_roots _imde_doctor_remaining_path _imde_doctor_path_seen
    unset _imde_doctor_path_scan _imde_doctor_path_has_more _imde_doctor_entry
    unset _imde_doctor_managed _imde_doctor_roots_scan _imde_doctor_root
    unset _imde_doctor_vars _imde_doctor_var _imde_doctor_current _imde_doctor_expected
    unset _imde_doctor_was_set _imde_doctor_original _imde_doctor_prev_set_var _imde_doctor_prev_value_var _imde_doctor_expected_var
fi

imde() {
    bash "${_PROJECT_ROOT}/tools/imde/bin/imde" "$@"
}
if [ -n "${BASH_VERSION:-}" ]; then
    export -f imde 2>/dev/null || true
fi

# Keep the launcher available while validation runs. The activation script
# produced from doctor JSON will place it first among the SDK-managed paths.
_IMDE_DOCTOR_JSON=''
_IMDE_DOCTOR_RC=0
if ! _imde_path_has "${_PROJECT_ROOT}/tools/imde/bin"; then
    eval "PATH=${_IMDE_SDK_BIN}:\"\${PATH:-}\""; export PATH
fi

_IMDE_DOCTOR_JSON="$(imde doctor --json)" || _IMDE_DOCTOR_RC=$?
if [ "${_IMDE_DOCTOR_RC}" -ne 0 ] && [ -z "${_IMDE_DOCTOR_JSON}" ]; then
    echo "error: IMDE host validation failed with exit code ${_IMDE_DOCTOR_RC}" >&2
    _imde_cleanup "$_IMDE_DOCTOR_RC"
    _imde_cleanup_rc=$?
    return "$_imde_cleanup_rc" 2>/dev/null || exit "$_imde_cleanup_rc"
fi
if [ "${_IMDE_DOCTOR_RC}" -ne 0 ]; then
    echo "IMDE: host validation reported incomplete tools; activating the usable environment anyway." >&2
fi

# Activate the validated environment in this shell only. Each new terminal
# needs to source this script again; no registry, profile, or user environment
# variables are modified. Keep this mapping aligned with context.detect_platform()
# in the Python launcher: ``macos-arm64`` selects native Python while the
# CMake/Ninja/toolchain packages use their shared ``macos`` manifest entries.
_IMDE_ACTIVATION_PLATFORM="unknown"
case "$(uname -s 2>/dev/null)" in
    Linux*) _IMDE_ACTIVATION_PLATFORM="linux" ;;
    Darwin*)
        case "$(uname -m 2>/dev/null)" in
            arm64|aarch64) _IMDE_ACTIVATION_PLATFORM="macos-arm64" ;;
            *) _IMDE_ACTIVATION_PLATFORM="macos" ;;
        esac
        ;;
    MINGW*|MSYS*|CYGWIN*) _IMDE_ACTIVATION_PLATFORM="windows" ;;
esac
if [ "${_IMDE_ACTIVATION_PLATFORM}" = "windows" ]; then
    _IMDE_ACTIVATION_PYTHON="${_PROJECT_ROOT}/tools/python/${_IMDE_ACTIVATION_PLATFORM}/python.exe"
else
    _IMDE_ACTIVATION_PYTHON="${_PROJECT_ROOT}/tools/python/${_IMDE_ACTIVATION_PLATFORM}/bin/python3"
fi
_IMDE_ACTIVATION_PYTHON_OK=0
_IMDE_ACTIVATION_PYTHON_ARGS=''
for _imde_python_candidate in "${_IMDE_ACTIVATION_PYTHON}" python3 python; do
    if [ -z "$_imde_python_candidate" ]; then
        continue
    fi
    if _imde_python_usable "$_imde_python_candidate"; then
        _IMDE_ACTIVATION_PYTHON=$_imde_python_candidate
        _IMDE_ACTIVATION_PYTHON_OK=1
        break
    fi
done
if [ "$_IMDE_ACTIVATION_PYTHON_OK" != 1 ] && [ "${_IMDE_ACTIVATION_PLATFORM}" = "windows" ] && command -v py >/dev/null 2>&1; then
    if py -3 -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >/dev/null 2>&1; then
        _IMDE_ACTIVATION_PYTHON='py'
        _IMDE_ACTIVATION_PYTHON_ARGS='-3'
        _IMDE_ACTIVATION_PYTHON_OK=1
    fi
fi
unset _imde_python_candidate
if [ "$_IMDE_ACTIVATION_PYTHON_OK" != 1 ]; then
    echo "error: no usable Python 3.10+ interpreter was found for IMDE environment activation" >&2
    _imde_cleanup 1
    return 1 2>/dev/null || exit 1
fi
_IMDE_ACTIVATION="$(
    if [ -n "${_IMDE_ACTIVATION_PYTHON_ARGS}" ]; then
        "${_IMDE_ACTIVATION_PYTHON}" ${_IMDE_ACTIVATION_PYTHON_ARGS} \
            "${_SCRIPT_DIR}/user_environment.py" \
            --project-dir "${_PROJECT_ROOT}" \
            --platform "${_IMDE_ACTIVATION_PLATFORM}" \
            --session-json - \
            shell-script <<< "${_IMDE_DOCTOR_JSON}"
    else
        "${_IMDE_ACTIVATION_PYTHON}" \
            "${_SCRIPT_DIR}/user_environment.py" \
            --project-dir "${_PROJECT_ROOT}" \
            --platform "${_IMDE_ACTIVATION_PLATFORM}" \
            --session-json - \
            shell-script <<< "${_IMDE_DOCTOR_JSON}"
    fi
)" 2>/dev/null || {
    _IMDE_ACTIVATION_RC=$?
    echo "error: failed to build the IMDE current-shell activation script" >&2
    _imde_cleanup "$_IMDE_ACTIVATION_RC"
    _imde_cleanup_rc=$?
    return "$_imde_cleanup_rc" 2>/dev/null || exit "$_imde_cleanup_rc"
}
if [ -z "${_IMDE_ACTIVATION}" ]; then
    echo "error: IMDE did not produce a current-shell activation script" >&2
    _imde_cleanup 1
    return 1 2>/dev/null || exit 1
fi
eval "${_IMDE_ACTIVATION}"
export PATH

# Show the host validation summary after activation, as the previous env.sh
# did with a trailing `imde doctor`. The JSON call above only activates the
# environment; this run reports the result to the user.
imde doctor

_imde_cleanup 0

# --- Tab completion ---
if [ -n "${BASH_VERSION:-}" ]; then
    if [ -f "${_SCRIPT_DIR}/completion/imde.bash" ]; then
        source "${_SCRIPT_DIR}/completion/imde.bash"
    fi
elif [ -n "${ZSH_VERSION:-}" ]; then
    if [ -f "${_SCRIPT_DIR}/completion/imde.zsh" ]; then
        source "${_SCRIPT_DIR}/completion/imde.zsh"
    fi
fi
