"""Render current-session IMDE environment activation commands.

This module never writes Windows registry values, shell profiles, user
configuration directories, or per-SDK state files. The environment scripts
run it on every activation so the current shell receives only the tools that
the current SDK manages.
"""

from __future__ import annotations

import argparse
import json
import ntpath
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import Mapping, Sequence


_PATH_ORDER = ("imde", "cmake", "ninja", "toolchain", "python")
_SHELL_UNSET_SENTINEL = "__IMDE_UNSET__"
_SHELL_VARIABLE_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")


def _normalized_root(value: str) -> str:
    """Normalize a path for duplicate checks without changing its spelling."""
    text = str(value).strip()
    if not text:
        return ""
    if re.match(r"^[A-Za-z]:[\\/]", text) or text.startswith("\\\\"):
        return ntpath.normcase(ntpath.normpath(text))
    return os.path.normcase(os.path.normpath(text))


def _dedupe_strings(values: Sequence[str]) -> list[str]:
    """Deduplicate paths while preserving their first spelling and order."""
    result: list[str] = []
    seen: set[str] = set()
    for value in values:
        text = str(value)
        if not text:
            continue
        normalized = _normalized_root(text)
        if normalized in seen:
            continue
        seen.add(normalized)
        result.append(text)
    return result


def _ordered_entries(entries: Mapping[str, str]) -> dict[str, str]:
    result = {key: entries[key] for key in _PATH_ORDER if key in entries}
    result.update({key: value for key, value in entries.items() if key not in _PATH_ORDER})
    return result


def _shell_quote(value: str) -> str:
    return "'" + value.replace("'", "'\"'\"'") + "'"


def _posix_shell_path(value: str) -> str:
    """Translate a Windows path for Git Bash/MSYS without changing native paths."""
    text = str(value)
    if not re.match(r"^(?:[A-Za-z]:[\\/]|\\\\)", text):
        return text
    try:
        result = subprocess.run(
            ["cygpath", "-u", text],
            text=True,
            capture_output=True,
            check=True,
            timeout=10,
        )
        converted = result.stdout.strip()
        if converted:
            return converted
    except (OSError, subprocess.SubprocessError):
        pass
    drive = re.match(r"^([A-Za-z]):[\\/]*(.*)$", text)
    if drive:
        tail = drive.group(2).replace("\\", "/")
        return f"/{drive.group(1).lower()}/{tail}"
    if text.startswith("\\\\"):
        return "//" + text.lstrip("\\").replace("\\", "/")
    return text


def _remove_path_function_lines(function_name: str = "_imde_remove_path") -> list[str]:
    """Return a shell helper that removes one PATH entry while keeping empty segments."""
    return [
        f"{function_name}()",
        "{",
        "    _imde_remove_target=$1",
        "    _imde_remaining_path=''",
        "    _imde_path_count=0",
        "    _imde_scan_path=${PATH:-}",
        "    while :; do",
        "        if [ -n \"$_imde_scan_path\" ]; then",
        "            case \"$_imde_scan_path\" in",
        "                *:*)",
        "                    _imde_entry=${_imde_scan_path%%:*}",
        "                    _imde_scan_path=${_imde_scan_path#*:}",
        "                    _imde_has_more=1",
        "                    ;;",
        "                *)",
        "                    _imde_entry=$_imde_scan_path",
        "                    _imde_scan_path=''",
        "                    _imde_has_more=0",
        "                    ;;",
        "            esac",
        "        else",
        "            _imde_entry=''",
        "            _imde_has_more=0",
        "        fi",
        "        if [ \"$_imde_entry\" != \"$_imde_remove_target\" ]; then",
        "            if [ \"$_imde_path_count\" -gt 0 ]; then",
        "                _imde_remaining_path=\"${_imde_remaining_path}:\"",
        "            fi",
        "            _imde_remaining_path=\"${_imde_remaining_path}${_imde_entry}\"",
        "            _imde_path_count=$((_imde_path_count + 1))",
        "        fi",
        "        [ \"$_imde_has_more\" -eq 1 ] || break",
        "    done",
        "    PATH=$_imde_remaining_path",
        "}",
    ]


def _shell_clean_active_environment_lines(
    remove_function: str = "_imde_remove_path",
) -> list[str]:
    """Restore the previous SDK activation without disturbing user edits."""
    return [
        'if [ -n "${__IMDE_ACTIVE_ENV_ROOTS:-}${__IMDE_ACTIVE_ENV_VAR_NAMES:-}" ]; then',
        "    _imde_previous_roots=${__IMDE_ACTIVE_ENV_ROOTS:-}",
        '    while [ -n "$_imde_previous_roots" ]; do',
        '        case "$_imde_previous_roots" in',
        '            *:*)',
        '                _imde_previous_root=${_imde_previous_roots%%:*}',
        '                _imde_previous_roots=${_imde_previous_roots#*:}',
        '                ;;',
        '            *)',
        '                _imde_previous_root=$_imde_previous_roots',
        '                _imde_previous_roots=""',
        '                ;;',
        '        esac',
        '        if [ -n "$_imde_previous_root" ]; then',
        f'            {remove_function} "$_imde_previous_root"',
        '        fi',
        "    done",
        '    _imde_previous_vars=${__IMDE_ACTIVE_ENV_VAR_NAMES:-}',
        '    while [ -n "$_imde_previous_vars" ]; do',
        '        _imde_previous_var=${_imde_previous_vars%% *}',
        '        case "$_imde_previous_vars" in',
        '            *" "*) _imde_previous_vars=${_imde_previous_vars#* } ;;',
        '            *) _imde_previous_vars="" ;;',
        '        esac',
        '        case "$_imde_previous_var" in',
        "            ''|*[!A-Za-z0-9_]*|[0-9]*) continue ;;",
        '        esac',
        r'        eval "_imde_previous_value=\${$_imde_previous_var-__IMDE_UNSET__}"',
        r'        eval "_imde_previous_expected=\${__IMDE_ACTIVE_ENV_VALUE_${_imde_previous_var}-__IMDE_UNSET__}"',
        '        if [ "$_imde_previous_value" = "$_imde_previous_expected" ]; then',
        r'            eval "_imde_previous_was_set=\${__IMDE_ACTIVE_ENV_PREV_SET_${_imde_previous_var}-0}"',
        r'            eval "_imde_previous_original=\${__IMDE_ACTIVE_ENV_PREV_VALUE_${_imde_previous_var}-}"',
        '            if [ "$_imde_previous_was_set" = "1" ]; then',
        r'                eval "export ${_imde_previous_var}=\"\$_imde_previous_original\""',
        '            else',
        '                unset "$_imde_previous_var"',
        '            fi',
        '        fi',
        '        unset "__IMDE_ACTIVE_ENV_VALUE_${_imde_previous_var}"',
        '        unset "__IMDE_ACTIVE_ENV_PREV_SET_${_imde_previous_var}"',
        '        unset "__IMDE_ACTIVE_ENV_PREV_VALUE_${_imde_previous_var}"',
        "    done",
        "fi",
        "unset __IMDE_ACTIVE_ENV_FILE __IMDE_ACTIVE_ENV_ROOTS __IMDE_ACTIVE_ENV_VAR_NAMES __IMDE_ACTIVE_SDK_ROOT",
        "unset _imde_previous_roots _imde_previous_root _imde_previous_vars _imde_previous_var",
        "unset _imde_previous_value _imde_previous_expected _imde_previous_was_set _imde_previous_original",
    ]


def _posix_environment_script(
    path_entries: Mapping[str, str],
    variables: Mapping[str, str] | None = None,
    *,
    sdk_root: str | None = None,
    backend: str = "posix",
) -> str:
    """Render a sourced shell fragment for the current session only."""
    ordered_entries = _ordered_entries(
        {str(name): str(value) for name, value in path_entries.items()}
    )
    ordered_paths = [
        _posix_shell_path(str(value)) if backend == "windows" else str(value)
        for value in ordered_entries.values()
    ]
    variable_items = {
        str(name): str(value) for name, value in (variables or {}).items()
    }
    variable_names = list(variable_items)
    invalid_names = [
        name for name in variable_names if not _SHELL_VARIABLE_RE.fullmatch(name)
    ]
    if invalid_names:
        raise ValueError(
            "IMDE environment variable names must be shell identifiers: "
            + ", ".join(invalid_names)
        )

    lines = ["_imde_env_file=''"]
    lines.extend(_remove_path_function_lines())
    # Always clean the previous SDK activation, including same-SDK refreshes.
    # The metadata records what IMDE last exported and the pre-activation value
    # so a value changed by hand is preserved while IMDE's own value is restored.
    lines.extend(_shell_clean_active_environment_lines())

    for name in variable_names:
        lines.extend(
            (
                f"if [ -n \"${{{name}+x}}\" ]; then",
                f"    __IMDE_ACTIVE_ENV_PREV_SET_{name}=1",
                f"    __IMDE_ACTIVE_ENV_PREV_VALUE_{name}=\"${{{name}}}\"",
                f"    export __IMDE_ACTIVE_ENV_PREV_SET_{name} __IMDE_ACTIVE_ENV_PREV_VALUE_{name}",
                "else",
                f"    __IMDE_ACTIVE_ENV_PREV_SET_{name}=0",
                f"    __IMDE_ACTIVE_ENV_PREV_VALUE_{name}=''",
                f"    export __IMDE_ACTIVE_ENV_PREV_SET_{name} __IMDE_ACTIVE_ENV_PREV_VALUE_{name}",
                "fi",
            )
        )
    for name, value in variable_items.items():
        lines.append(f"export {name}={_shell_quote(value)}")
    # Keep each managed entry ahead of unrelated user paths and remove stale
    # copies of the same SDK's entries first.
    for path in reversed(ordered_paths):
        quoted = _shell_quote(path)
        lines.extend(
            (
                f"_imde_remove_path {quoted}",
                f"_imde_managed_paths={quoted}:${{_imde_managed_paths:-}}",
            )
        )
    lines.extend(
        (
            'if [ -n "${_imde_managed_paths:-}" ]; then',
            '    if [ -n "${PATH:-}" ]; then PATH="${_imde_managed_paths}${PATH}"; else PATH="${_imde_managed_paths%:}${PATH:-}"; fi',
            "fi",
            "unset _imde_managed_paths _imde_remove_target _imde_remaining_path _imde_scan_path _imde_entry _imde_path_count _imde_has_more",
            "unset -f _imde_remove_path",
        )
    )

    lines.extend(
        (
            "__IMDE_ACTIVE_ENV_ROOTS=" + _shell_quote(":".join(ordered_paths)),
            "__IMDE_ACTIVE_ENV_VAR_NAMES=" + _shell_quote(" ".join(variable_names)),
            "export __IMDE_ACTIVE_ENV_ROOTS __IMDE_ACTIVE_ENV_VAR_NAMES",
        )
    )
    if sdk_root:
        lines.append("__IMDE_ACTIVE_SDK_ROOT=" + _shell_quote(str(sdk_root)))
        lines.append("export __IMDE_ACTIVE_SDK_ROOT")
    for name, value in variable_items.items():
        lines.append(f"__IMDE_ACTIVE_ENV_VALUE_{name}={_shell_quote(value)}")
        lines.append(f"export __IMDE_ACTIVE_ENV_VALUE_{name}")
    lines.extend(("unset _imde_env_file", "export PATH", ""))
    return "\n".join(lines)


def _activation_script(
    state: Mapping[str, object],
    *,
    sdk_root: str | None = None,
    backend: str | None = None,
) -> str:
    """Render activation commands from doctor JSON or a session environment."""
    session: Mapping[str, object] = state
    nested = state.get("sessionEnvironment")
    if isinstance(nested, Mapping):
        session = nested

    scope = session.get("scope")
    if scope is not None and str(scope) != "current-shell":
        raise ValueError(
            f"IMDE session environment has an unsupported scope: {scope!r}"
        )
    variables = session.get("variables", {})
    path_entries = session.get("pathEntries", {})
    if not isinstance(variables, Mapping) or not isinstance(path_entries, Mapping):
        raise ValueError("IMDE session environment has an invalid shape")

    resolved_backend = backend or str(session.get("backend") or "posix")
    if resolved_backend not in ("posix", "windows"):
        raise ValueError(f"Unsupported IMDE environment backend: {resolved_backend}")

    return "\n".join(
        (
            "# Generated from the current IMDE host validation for this shell session.",
            _posix_environment_script(
                {str(name): str(value) for name, value in path_entries.items()},
                {str(name): str(value) for name, value in variables.items()},
                sdk_root=sdk_root,
                backend=resolved_backend,
            ),
        )
    )


def render_session_environment(
    path_entries: Mapping[str, str],
    variables: Mapping[str, str] | None = None,
    *,
    sdk_root: str | None = None,
    backend: str = "posix",
) -> str:
    """Public helper for tests and callers that render a current-session fragment."""
    return _activation_script(
        {
            "scope": "current-shell",
            "backend": backend,
            "pathEntries": dict(path_entries),
            "variables": dict(variables or {}),
        },
        sdk_root=sdk_root,
    )


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-dir", type=Path, required=True)
    parser.add_argument(
        "--platform",
        choices=("windows", "linux", "macos", "macos-arm64"),
        help="Override host platform detection for diagnostics and tests.",
    )
    parser.add_argument(
        "--session-json",
        help="Read doctor JSON from this path, or '-' for standard input.",
    )
    parser.add_argument(
        "command",
        choices=("shell-script",),
        help="Emit shell commands that activate the current session.",
    )
    args = parser.parse_args(argv)
    try:
        project_dir = args.project_dir.expanduser().resolve()
        backend_override = (
            "windows"
            if args.platform == "windows"
            else ("posix" if args.platform else None)
        )
        if args.session_json:
            if args.session_json == "-":
                raw = sys.stdin.read()
            else:
                raw = Path(args.session_json).expanduser().read_text(
                    encoding="utf-8-sig"
                )
            payload = json.loads(raw)
            if not isinstance(payload, dict):
                raise ValueError("IMDE session JSON must be an object")
            script = _activation_script(
                payload,
                sdk_root=str(project_dir),
                backend=backend_override,
            )
        else:
            script = render_session_environment(
                {
                    "imde": str(
                        (project_dir / "tools" / "imde" / "bin").resolve()
                    )
                },
                sdk_root=str(project_dir),
                backend=backend_override or "posix",
            )
        sys.stdout.write(script)
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
