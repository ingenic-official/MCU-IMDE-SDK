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
    local platform script_dir project_root bundled_dir bundled_python
    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
    project_root="${script_dir}"
    while [[ ! -f "${project_root}/imde.json" && "${project_root}" != "/" ]]; do
        project_root="$(dirname -- "${project_root}")"
    done
    if [[ ! -f "${project_root}/imde.json" ]]; then
        return 1
    fi
    platform="$(_imde_completion_platform)"
    bundled_dir="${project_root}/tools/python/${platform}"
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
    local cur prev command subcmd script_dir backend python subcommand_index arg_index source group file_candidate

    COMPREPLY=()
    cur="${COMP_WORDS[COMP_CWORD]}"
    prev=""
    command="${COMP_WORDS[0]}"
    subcommand_index=1
    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
    backend="${script_dir}/imde_complete.py"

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

    if (( COMP_CWORD == subcommand_index )); then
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
        edit-spl)
            case "${prev}" in
                --input|-i|--output|-o)
                    while IFS= read -r file_candidate; do
                        COMPREPLY+=("${file_candidate}")
                    done < <(compgen -f -- "${cur}")
                    compopt -o filenames 2>/dev/null || true
                    ;;
                --cpu-freq|--divider|--smp|--ce|--timing|--descriptor|--field)
                    ;;
                *)
                    COMPREPLY=($(compgen -W "--input -i --output -o --cpu-freq --divider --smp --ce --timing --descriptor --field --force --json --help -h" -- "${cur}"))
                    ;;
            esac
            return 0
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
