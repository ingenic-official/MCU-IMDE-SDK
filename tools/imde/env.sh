#!/usr/bin/env bash
# Source this file to add the 'imde' function to the current shell session.
# Usage: source tools/imde/env.sh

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
_TOOLCHAIN_ENV_SH="${_PROJECT_ROOT}/tools/imde/.toolchain_env.sh"
_NINJA_ENV_SH="${_PROJECT_ROOT}/tools/imde/.ninja_env.sh"
_CMAKE_ENV_SH="${_PROJECT_ROOT}/tools/imde/.cmake_env.sh"

if [ -f "${_TOOLCHAIN_ENV_SH}" ]; then
    source "${_TOOLCHAIN_ENV_SH}"
fi
if [ -f "${_NINJA_ENV_SH}" ]; then
    source "${_NINJA_ENV_SH}"
fi
if [ -f "${_CMAKE_ENV_SH}" ]; then
    source "${_CMAKE_ENV_SH}"
fi

if [ ! -f "${_TOOLCHAIN_ENV_SH}" ] || [ ! -f "${_NINJA_ENV_SH}" ]; then
    echo "IMDE: run \`imde doctor\` to check and set up host tools." >&2
fi

imde() {
    bash "${_PROJECT_ROOT}/tools/imde/bin/imde" "$@"
    local exit_code=$?
    if [ -z "${_IMDE_ENV_SOURCED:-}" ]; then
        if [ -f "${_TOOLCHAIN_ENV_SH}" ]; then
            source "${_TOOLCHAIN_ENV_SH}"
        fi
        if [ -f "${_NINJA_ENV_SH}" ]; then
            source "${_NINJA_ENV_SH}"
        fi
        if [ -f "${_CMAKE_ENV_SH}" ]; then
            source "${_CMAKE_ENV_SH}"
        fi
        _IMDE_ENV_SOURCED=1
    fi
    return $exit_code
}
if [ -n "${BASH_VERSION:-}" ]; then
    export -f imde 2>/dev/null || true
fi

imde doctor

# --- Tab completion ---
if [ -n "${BASH_VERSION:-}" ]; then
_imde_completion_platform()
{
    case "$(uname -s 2>/dev/null)" in
        Linux) printf '%s\n' linux ;;
        Darwin)
            if [ "$(uname -m 2>/dev/null)" = "arm64" ]; then
                printf '%s\n' macos-arm64
            else
                printf '%s\n' macos
            fi
            ;;
        MINGW*|MSYS*|CYGWIN*) printf '%s\n' windows ;;
        *) printf '%s\n' unknown ;;
    esac
}

_imde_completion_python()
{
    local platform bundled_dir bundled_python
    platform="$(_imde_completion_platform)"
    bundled_dir="${_PROJECT_ROOT}/tools/python/${platform}"
    if [ "${platform}" = "windows" ]; then
        bundled_python="${bundled_dir}/python.exe"
    else
        bundled_python="${bundled_dir}/bin/python3"
    fi

    if [ -f "${bundled_python}" ]; then
        printf '%s\n' "${bundled_python}"
    elif command -v python3 >/dev/null 2>&1; then
        printf '%s\n' python3
    elif command -v python >/dev/null 2>&1; then
        printf '%s\n' python
    else
        return 1
    fi
}

_imde_complete()
{
    local cur prev command subcmd backend python subcommand_index arg_index source group

    COMPREPLY=()
    cur="${COMP_WORDS[COMP_CWORD]}"
    prev=""
    command="${COMP_WORDS[0]}"
    subcommand_index=1
    backend="${_SCRIPT_DIR}/completion/imde_complete.py"

    python="$(_imde_completion_python)" || return 0

    if (( COMP_CWORD > 0 )); then
        prev="${COMP_WORDS[COMP_CWORD - 1]}"
    fi

    case "$(basename -- "${command}")" in
        python|python3|py)
            if [[ "${COMP_WORDS[1]:-}" != "imde.py" ]]; then
                return 0
            fi
            subcommand_index=2
            ;;
    esac

    if (( COMP_CWORD <= subcommand_index )); then
        COMPREPLY=($(compgen -W "$(${python} "${backend}" kind subcommand "${cur}" 2>/dev/null)" -- "${cur}"))
        return 0
    fi

    subcmd="${COMP_WORDS[${subcommand_index}]}"
    case "${subcmd}" in
        use-defconfig)
            arg_index=$((COMP_CWORD - subcommand_index - 1))
            if (( arg_index <= 0 )); then
                COMPREPLY=($(compgen -W "$(${python} "${backend}" kind defconfig-source "${cur}" 2>/dev/null)" -- "${cur}"))
            else
                source="${COMP_WORDS[subcommand_index + 1]}"
                if [[ "${source}" == "test" && ${arg_index} -eq 1 ]]; then
                    COMPREPLY=($(compgen -W "$(${python} "${backend}" kind defconfig-group "${source}" "${cur}" 2>/dev/null)" -- "${cur}"))
                elif [[ "${source}" == "test" && ${arg_index} -eq 2 ]]; then
                    group="${COMP_WORDS[subcommand_index + 2]}"
                    COMPREPLY=($(compgen -W "$(${python} "${backend}" kind defconfig "${source}" "${group}" "${cur}" 2>/dev/null)" -- "${cur}"))
                elif [[ "${source}" != "test" ]]; then
                    COMPREPLY=($(compgen -W "$(${python} "${backend}" kind defconfig "${source}" "${cur}" 2>/dev/null)" -- "${cur}"))
                fi
            fi
            return 0
            ;;
        build)
            if [[ "${prev}" == "--target" ]]; then
                COMPREPLY=($(compgen -W "$(${python} "${backend}" kind target "${cur}" 2>/dev/null)" -- "${cur}"))
                return 0
            fi
            ;;
        properties)
            if [[ "${prev}" == "--prefix" ]]; then
                COMPREPLY=($(compgen -W "$(${python} "${backend}" kind property "${cur}" 2>/dev/null)" -- "${cur}"))
                return 0
            fi
            ;;
        fs)
            arg_index=$((COMP_CWORD - subcommand_index - 1))
            fs_command="${COMP_WORDS[subcommand_index + 1]:-}"
            if (( arg_index <= 0 )); then
                COMPREPLY=($(compgen -W "build inspect list-types" -- "${cur}"))
            elif [[ "${prev}" == "--type" ]]; then
                if [[ "${fs_command}" == "inspect" ]]; then
                    COMPREPLY=($(compgen -W "auto fat yaffs2" -- "${cur}"))
                else
                    COMPREPLY=($(compgen -W "fat yaffs2" -- "${cur}"))
                fi
            elif [[ "${prev}" == "--page-size" ]]; then
                COMPREPLY=($(compgen -W "2048 4096 8192 16384" -- "${cur}"))
            elif [[ "${prev}" == "--sector-size" ]]; then
                COMPREPLY=($(compgen -W "512 1024 2048 4096 8192 16384 32768" -- "${cur}"))
            else
                COMPREPLY=($(compgen -W "--type --source --output --size --sector-size --cluster-size --volume-label --page-size --follow-symlinks --force --json" -- "${cur}"))
            fi
            return 0
            ;;
    esac

    return 0
}

complete -F _imde_complete imde
complete -F _imde_complete imde.py
complete -F _imde_complete python
complete -F _imde_complete python3
complete -F _imde_complete py
elif [ -n "${ZSH_VERSION:-}" ]; then
    if [ -f "${_SCRIPT_DIR}/completion/imde.zsh" ]; then
        source "${_SCRIPT_DIR}/completion/imde.zsh"
    fi
fi
