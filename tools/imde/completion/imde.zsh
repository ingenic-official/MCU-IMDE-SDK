# Zsh argument completion for IMDE.
# Usage: source tools/imde/completion/imde.zsh

if [[ -z "${ZSH_VERSION:-}" ]]; then
    return 0 2>/dev/null || exit 0
fi

_imde_zsh_completion_source="${(%):-%x}"
_imde_zsh_completion_dir="${_imde_zsh_completion_source:A:h}"
_imde_zsh_project_root="${_imde_zsh_completion_dir:h:h:h}"
_imde_zsh_backend="${_imde_zsh_completion_dir}/imde_complete.py"

_imde_zsh_platform()
{
    case "$(uname -s 2>/dev/null)" in
        Linux) print -r -- linux ;;
        Darwin)
            if [[ "$(uname -m 2>/dev/null)" == arm64 ]]; then
                print -r -- macos-arm64
            else
                print -r -- macos
            fi
            ;;
        MINGW*|MSYS*|CYGWIN*) print -r -- windows ;;
        *) print -r -- unknown ;;
    esac
}

_imde_zsh_completion_python()
{
    local platform bundled_dir bundled_python

    platform="$(_imde_zsh_platform)"
    bundled_dir="${_imde_zsh_project_root}/tools/python/${platform}"
    if [[ "${platform}" == windows ]]; then
        bundled_python="${bundled_dir}/python.exe"
    else
        bundled_python="${bundled_dir}/bin/python3"
    fi

    if [[ -x "${bundled_python}" || -f "${bundled_python}" ]]; then
        print -r -- "${bundled_python}"
    elif command -v python3 >/dev/null 2>&1; then
        print -r -- python3
    elif command -v python >/dev/null 2>&1; then
        print -r -- python
    else
        return 1
    fi
}

_imde_zsh_completion_values()
{
    local kind="$1"
    local prefix="${2:-}"
    local source="${3:-}"
    local group="${4:-}"
    local python

    python="$(_imde_zsh_completion_python)" || return 1
    if [[ -n "${source}" ]]; then
        if [[ -n "${group}" ]]; then
            "${python}" "${_imde_zsh_backend}" kind "${kind}" "${source}" "${group}" "${prefix}" 2>/dev/null
        else
            "${python}" "${_imde_zsh_backend}" kind "${kind}" "${source}" "${prefix}" 2>/dev/null
        fi
    else
        "${python}" "${_imde_zsh_backend}" kind "${kind}" "${prefix}" 2>/dev/null
    fi
}

_imde_zsh_complete()
{
    emulate -L zsh
    setopt localoptions noshwordsplit

    local cur prev command subcmd subcommand_index arg_index source group
    local -a matches

    cur="${words[CURRENT]}"
    prev=""
    if (( CURRENT > 1 )); then
        prev="${words[CURRENT - 1]}"
    fi

    command="${words[1]:t}"
    subcommand_index=2
    case "${command}" in
        python|python.exe|python3|python3.exe|py|py.exe)
            if [[ "${words[2]:t}" != imde.py ]]; then
                return 1
            fi
            subcommand_index=3
            ;;
    esac

    if (( CURRENT <= subcommand_index )); then
        matches=("${(@f)$(_imde_zsh_completion_values subcommand "${cur}")}")
        compadd -- "${matches[@]}"
        return 0
    fi

    subcmd="${words[subcommand_index]}"
    case "${subcmd}" in
        use-defconfig)
            arg_index=$((CURRENT - subcommand_index - 1))
            if (( arg_index <= 0 )); then
                matches=("${(@f)$(_imde_zsh_completion_values defconfig-source "${cur}")}")
            else
                source="${words[subcommand_index + 1]}"
                if [[ "${source}" == test && ${arg_index} -eq 1 ]]; then
                    matches=("${(@f)$(_imde_zsh_completion_values defconfig-group "${cur}" "${source}")}")
                elif [[ "${source}" == test && ${arg_index} -eq 2 ]]; then
                    group="${words[subcommand_index + 2]}"
                    matches=("${(@f)$(_imde_zsh_completion_values defconfig "${cur}" "${source}" "${group}")}")
                elif [[ "${source}" != test ]]; then
                    matches=("${(@f)$(_imde_zsh_completion_values defconfig "${cur}" "${source}")}")
                fi
            fi
            compadd -- "${matches[@]}"
            return 0
            ;;
        build)
            if [[ "${prev}" == --target ]]; then
                matches=("${(@f)$(_imde_zsh_completion_values target "${cur}")}")
                compadd -- "${matches[@]}"
                return 0
            fi
            ;;
        properties)
            if [[ "${prev}" == --prefix ]]; then
                matches=("${(@f)$(_imde_zsh_completion_values property "${cur}")}")
                compadd -- "${matches[@]}"
                return 0
            fi
            ;;
        edit-spl)
            case "${prev}" in
                --input|-i|--output|-o)
                    _files
                    ;;
                --divider|--smp|--ce|--timing|--descriptor|--field)
                    ;;
                *)
                    matches=(--input -i --output -o --divider --smp --ce --timing --descriptor --field --force --json --help -h)
                    compadd -- "${matches[@]}"
                    ;;
            esac
            return 0
            ;;
        fs)
            arg_index=$((CURRENT - subcommand_index - 1))
            fs_command="${words[subcommand_index + 2]:-}"
            if (( arg_index <= 0 )); then
                matches=(build inspect list-types)
            elif [[ "${prev}" == --type ]]; then
                if [[ "${fs_command}" == inspect ]]; then
                    matches=(auto fat yaffs2)
                else
                    matches=(fat yaffs2)
                fi
            elif [[ "${prev}" == --page-size ]]; then
                matches=(2048 4096 8192 16384)
            elif [[ "${prev}" == --sector-size ]]; then
                matches=(512 1024 2048 4096 8192 16384 32768)
            else
                matches=(--type --source --output --size --sector-size --cluster-size --volume-label --page-size --follow-symlinks --force --json)
            fi
            compadd -- "${matches[@]}"
            return 0
            ;;
    esac

    return 1
}

if ! whence -w compdef >/dev/null 2>&1; then
    autoload -Uz compinit
    compinit -i >/dev/null 2>&1 || return 0
fi

compdef _imde_zsh_complete imde imde.py
