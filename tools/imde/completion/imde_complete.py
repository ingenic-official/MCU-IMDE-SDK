#!/usr/bin/env python3
"""Shell completion backend for the IMDE CLI."""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

SCRIPT_PATH = Path(__file__).resolve()


def _discover_project_root(start: Path) -> Path:
    for ancestor in [start, *start.parents]:
        if (ancestor / "CMakeLists.txt").is_file() and (ancestor / "Kconfig").is_file():
            return ancestor
    # Fallback for the canonical location: <project>/tools/imde/completion.
    return SCRIPT_PATH.parents[3]


PROJECT_ROOT = _discover_project_root(SCRIPT_PATH.parent)
IMDE_DIR = PROJECT_ROOT / "tools" / "imde"
if str(IMDE_DIR) not in sys.path:
    sys.path.insert(0, str(IMDE_DIR))
IMDE_SCRIPT = PROJECT_ROOT / "tools" / "imde" / "imde.py"

from commands.registry import USER_COMMANDS
from context import detect_platform


def _imde_python() -> str:
    platform_key = detect_platform()
    python_root = PROJECT_ROOT / "tools" / "python" / platform_key
    binary = python_root / ("python.exe" if platform_key == "windows" else "bin/python3")
    if binary.is_file():
        return str(binary)
    return sys.executable


def _run_imde_complete(
    kind: str,
    prefix: str = "",
    source: str = "",
    group: str = "",
) -> list[str]:
    if not IMDE_SCRIPT.is_file():
        return []
    cmd = [_imde_python(), str(IMDE_SCRIPT), "__complete", kind]
    if source:
        cmd.append(source)
        if group:
            cmd.append(group)
    if prefix or source:
        cmd.append(prefix)
    env = dict(os.environ)
    try:
        cp = subprocess.run(
            cmd,
            cwd=str(PROJECT_ROOT),
            check=True,
            text=True,
            capture_output=True,
            env=env,
        )
    except (OSError, subprocess.CalledProcessError):
        return []
    return [line.strip() for line in cp.stdout.splitlines() if line.strip()]


def _startswith(value: str, prefix: str, *, case_insensitive: bool = False) -> bool:
    if not prefix:
        return True
    if case_insensitive:
        return value.lower().startswith(prefix.lower())
    return value.startswith(prefix)


def complete_kind(kind: str, prefix: str, source: str = "", group: str = "") -> list[str]:
    if kind == "filesystem-type":
        return [
            value
            for value in ("fat", "yaffs2")
            if _startswith(value, prefix, case_insensitive=True)
        ]
    values = (
        USER_COMMANDS
        if kind == "subcommand"
        else _run_imde_complete(kind, prefix, source, group)
    )

    case_insensitive = kind == "property"
    return [
        value for value in values if _startswith(value, prefix, case_insensitive=case_insensitive)
    ]


def complete_words(words: list[str], current: str) -> list[str]:
    # Supports both `imde b` and `python imde.py b` forms.
    if not words:
        return complete_kind("subcommand", current)

    command = Path(words[0]).name.lower()
    subcommand_index = 1
    if command in {"python", "python.exe", "python3", "python3.exe", "py", "py.exe"}:
        if len(words) < 2 or Path(words[1]).name.lower() != "imde.py":
            return []
        subcommand_index = 2

    if len(words) <= subcommand_index:
        return complete_kind("subcommand", current)

    if len(words) == subcommand_index + 1 and current != "":
        return complete_kind("subcommand", current)

    subcommand = words[subcommand_index]
    previous = words[-1] if current == "" else words[-2] if len(words) >= 2 else ""

    if subcommand == "use-defconfig":
        defconfig_words = words[subcommand_index + 1 :]
        if not defconfig_words or (len(defconfig_words) == 1 and current != ""):
            return complete_kind("defconfig-source", current)
        source = defconfig_words[0]
        if source != "test":
            return complete_kind("defconfig", current, source)
        remaining = defconfig_words[1:]
        if not remaining or (len(remaining) == 1 and current != ""):
            return complete_kind("defconfig-group", current, source)
        if len(remaining) > 1 and current == "":
            return []
        return complete_kind("defconfig", current, source, remaining[0])
    if subcommand == "save-defconfig":
        return []
    if subcommand == "list-bsps":
        return [
            option
            for option in ("--json", "--verbose")
            if _startswith(option, current)
        ]
    if subcommand == "build" and previous == "--target":
        return complete_kind("target", current)
    if subcommand == "disasm" and previous == "--format":
        return [
            value
            for value in ("all", "disasm", "dump")
            if _startswith(value, current)
        ]
    if subcommand == "properties" and previous == "--prefix":
        return complete_kind("property", current)
    if subcommand == "edit-spl":
        if previous in {
            "--input", "-i", "--output", "-o", "--cpu-freq",
            "--divider", "--smp", "--ce",
            "--timing", "--descriptor", "--field",
        }:
            return []
        return [
            option
            for option in (
                "--input", "-i", "--output", "-o", "--cpu-freq",
                "--divider", "--smp", "--ce",
                "--timing", "--descriptor", "--field", "--force", "--json", "--help", "-h",
            )
            if _startswith(option, current)
        ]
    if subcommand == "fs":
        fs_words = words[subcommand_index + 1 :]
        if not fs_words or (len(fs_words) == 1 and current != ""):
            return [
                value
                for value in ("build", "inspect", "list-types")
                if _startswith(value, current)
            ]
        fs_command = fs_words[0]
        if previous == "--type":
            if fs_command == "inspect":
                return [
                    value
                    for value in ("auto", "fat", "yaffs2")
                    if _startswith(value, current)
                ]
            return complete_kind("filesystem-type", current)
        if previous == "--page-size":
            return [
                value
                for value in ("2048", "4096", "8192", "16384")
                if _startswith(value, current)
            ]
        if previous == "--sector-size":
            return [
                value
                for value in ("512", "1024", "2048", "4096", "8192", "16384", "32768")
                if _startswith(value, current)
            ]
        if fs_command == "build":
            options = (
                "--type",
                "--source",
                "--output",
                "--size",
                "--sector-size",
                "--cluster-size",
                "--volume-label",
                "--page-size",
                "--follow-symlinks",
                "--force",
                "--json",
            )
        elif fs_command == "inspect":
            options = ("--type", "--page-size", "--json")
        else:
            options = ("--json",)
        return [option for option in options if _startswith(option, current)]
    return []


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="IMDE shell completion backend")
    sub = parser.add_subparsers(dest="command", required=True)

    p_kind = sub.add_parser("kind")
    p_kind.add_argument(
        "kind",
        choices=(
            "subcommand",
            "defconfig-source",
            "defconfig-group",
            "defconfig",
            "bsp-source",
            "bsp",
            "property",
            "target",
            "filesystem-type",
        ),
    )
    p_kind.add_argument("values", nargs="*", default=[])

    p_words = sub.add_parser("words")
    p_words.add_argument("--current", default="")
    p_words.add_argument("words", nargs="*")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if args.command == "kind":
        source = ""
        group = ""
        prefix = args.values[0] if args.values else ""
        if args.kind in {"defconfig", "defconfig-group", "bsp"} and len(args.values) > 1:
            source, prefix = args.values[0], args.values[1]
        if args.kind == "defconfig" and len(args.values) > 2:
            source, group, prefix = args.values[0], args.values[1], args.values[2]
        values = complete_kind(args.kind, prefix, source, group)
    else:
        values = complete_words(args.words, args.current)
    for value in values:
        print(value)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
