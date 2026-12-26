#!/usr/bin/env python3
"""
IMDE unified CLI for SDK config/build workflows.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys

if sys.version_info < (3, 10):
    print(
        "error: IMDE requires Python 3.10+. Run `source tools/imde/env.sh` "
        "or `tools/imde/bin/imde ...` to use the bundled Python.",
        file=sys.stderr,
    )
    raise SystemExit(2)

from bootstrap import ensure_first_run_bootstrap
from commands.artifacts import cmd_artifacts
from output import OutputFormatter
from commands.build import cmd_build
from commands.bsp import cmd_list_bsps
from commands.clean import cmd_clean, cmd_fullclean
from commands.configure import cmd_configure
from commands.defconfig import cmd_complete, cmd_list_defconfigs, cmd_use_defconfig
from commands.disasm import cmd_disasm
from commands.doctor import cmd_doctor
from commands.edit_spl import register_edit_spl
from commands.fs import (
    cmd_fs_build,
    cmd_fs_inspect,
    cmd_fs_list_types,
    validate_type as validate_filesystem_type,
)
from commands.internal import cmd_pack_firmware, cmd_sync_config
from commands.menuconfig_cmd import cmd_menuconfig
from commands.properties import cmd_properties
from commands.save_defconfig import cmd_save_defconfig
from commands.setup_toolchain_cmd import cmd_setup_toolchain
from commands.status import cmd_status
from context import CLIError, create_context


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="imde",
        description="Ingenic MCU Development Environment",
    )
    parser.add_argument(
        "-C",
        "--project-dir",
        default=None,
        help="SDK project directory (default: auto-detected)",
    )
    parser.add_argument(
        "-B",
        "--build-dir",
        default="build",
        help="Build directory, relative to project dir when not absolute (default: build)",
    )
    parser.add_argument(
        "-D",
        dest="cmake_definitions",
        action="append",
        default=[],
        help="Extra CMake cache definition in KEY=VALUE form (repeatable).",
    )
    parser.add_argument(
        "--toolchain-root",
        help="Override toolchain root environment variable (see manifest toolchain.envVar).",
    )
    parser.add_argument(
        "--toolchain-file",
        default=None,
        help="Override CMAKE_TOOLCHAIN_FILE; normally selected by Kconfig.",
    )
    parser.add_argument(
        "--generator",
        help="CMake generator (Ninja only; reserved for advanced use).",
    )
    parser.add_argument(
        "--no-preset",
        action="store_true",
        help="Disable preset mode and run raw CMake -S/-B commands.",
    )
    parser.add_argument(
        "--configure-preset",
        default="default",
        help="Configure preset name (default: default).",
    )
    parser.add_argument(
        "--build-preset",
        default="default",
        help="Build preset name (default: default).",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="Emit JSON for commands that support structured output.",
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Print executed subcommands.",
    )
    parser.add_argument(
        "--extension",
        action="append",
        default=[],
        metavar="PATH",
        help="Enable an optional configuration extension manifest (repeatable).",
    )
    sub = parser.add_subparsers(dest="command", required=True)
    register_edit_spl(sub)

    p_doctor = sub.add_parser(
        "doctor",
        help="Check Repo workspace, host environment, and toolchain readiness.",
    )
    p_doctor.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_doctor.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_doctor.set_defaults(handler=cmd_doctor)

    p_status = sub.add_parser("status", help="Show current SDK/build/config status.")
    p_status.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_status.add_argument("object_positional", nargs="?", help=argparse.SUPPRESS)
    p_status.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_status.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_status.set_defaults(handler=cmd_status)

    p_props = sub.add_parser(
        "properties",
        help="List Kconfig CONFIG_* properties for completion providers.",
    )
    p_props.add_argument(
        "--prefix",
        default="",
        help="Only show CONFIG_* properties matching this prefix.",
    )
    p_props.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_props.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_props.set_defaults(handler=cmd_properties)

    p_list = sub.add_parser("list-defconfigs", help="List available defconfig files.")
    p_list.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_list.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_list.set_defaults(handler=cmd_list_defconfigs)

    p_bsp = sub.add_parser("list-bsps", help="List BSP directories from project and test roots.")
    p_bsp.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_bsp.add_argument("--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS)
    p_bsp.set_defaults(handler=cmd_list_bsps)

    p_use = sub.add_parser("use-defconfig", help="Copy one defconfig to project .config.")
    p_use.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_use.add_argument(
        "defconfig",
        nargs="+",
        help="`<source> <config>`, `test <chip> <config>`, or one legacy token/path.",
    )
    p_use.add_argument(
        "--reconfigure",
        action="store_true",
        help="Run configure right after writing .config.",
    )
    p_use.add_argument("--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS)
    p_use.set_defaults(handler=cmd_use_defconfig)

    p_save = sub.add_parser(
        "save-defconfig", help="Generate a minimal defconfig from current .config."
    )
    p_save.add_argument("name", help="Defconfig name (without _defconfig suffix).")
    p_save.add_argument(
        "--force",
        action="store_true",
        help="Overwrite existing defconfig file.",
    )
    p_save.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_save.set_defaults(handler=cmd_save_defconfig)

    p_configure = sub.add_parser("configure", help="Run CMake configure.")
    p_configure.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_configure.add_argument("object_positional", nargs="?", help=argparse.SUPPRESS)
    p_configure.add_argument(
        "--fresh",
        action="store_true",
        help="Use CMake --fresh in preset mode to recreate cache.",
    )
    p_configure.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_configure.set_defaults(handler=cmd_configure)

    p_build = sub.add_parser("build", help="Build default artifacts target.")
    p_build.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_build.add_argument("object_positional", nargs="?", help=argparse.SUPPRESS)
    p_build.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_build.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_build.add_argument(
        "--target",
        default=None,
        help="CMake build target. If omitted, use the preset-defined targets or the generator default target.",
    )
    p_build.add_argument(
        "-j",
        "--jobs",
        type=int,
        help="Parallel build jobs. If omitted, build runs in parallel by default.",
    )
    p_build.add_argument(
        "--no-parallel",
        action="store_true",
        help="Disable default parallel build and run single-job mode.",
    )
    p_build.add_argument(
        "--no-configure",
        action="store_true",
        help="Do not auto-run configure if CMake cache is missing.",
    )
    p_build.set_defaults(handler=cmd_build)

    p_clean = sub.add_parser("clean", help="Build-system clean target.")
    p_clean.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_clean.add_argument("object_positional", nargs="?", help=argparse.SUPPRESS)
    p_clean.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_clean.set_defaults(handler=cmd_clean)

    p_fullclean = sub.add_parser(
        "fullclean",
        help="Remove the build directory recursively.",
    )
    p_fullclean.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_fullclean.add_argument("object_positional", nargs="?", help=argparse.SUPPRESS)
    p_fullclean.add_argument(
        "-y",
        "--yes",
        action="store_true",
        help="Accepted for backward compatibility; fullclean never prompts.",
    )
    p_fullclean.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_fullclean.set_defaults(handler=cmd_fullclean)

    p_menu = sub.add_parser("menuconfig", help="Open Kconfig menu UI directly.")
    p_menu.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_menu.add_argument("object_positional", nargs="?", help=argparse.SUPPRESS)
    p_menu.add_argument(
        "--configure-if-needed",
        action="store_true",
        help="Auto-run configure if build directory is not configured.",
    )
    p_menu.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_menu.set_defaults(handler=cmd_menuconfig)

    p_artifacts = sub.add_parser("artifacts", help="Show known artifact paths and existence.")
    p_artifacts.add_argument("--object", default="default", help=argparse.SUPPRESS)
    p_artifacts.add_argument("object_positional", nargs="?", help=argparse.SUPPRESS)
    p_artifacts.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_artifacts.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_artifacts.set_defaults(handler=cmd_artifacts)

    p_disasm = sub.add_parser(
        "disasm",
        help="Generate .disasm and/or .dump from an existing ELF.",
    )
    p_disasm.add_argument(
        "elf",
        nargs="?",
        help="Input ELF path. Defaults to the current primary firmware ELF.",
    )
    p_disasm.add_argument(
        "--format",
        choices=("all", "disasm", "dump"),
        default="all",
        help="Output format (default: all).",
    )
    p_disasm.add_argument(
        "--output-dir",
        default=None,
        help="Output directory. Relative paths use the project directory.",
    )
    p_disasm.add_argument(
        "--json",
        action="store_true",
        dest="cmd_json",
        help="Emit machine-readable JSON output.",
    )
    p_disasm.set_defaults(handler=cmd_disasm)

    p_fs = sub.add_parser(
        "fs",
        help="Build and inspect FAT or YAFFS2 filesystem images.",
    )
    fs_sub = p_fs.add_subparsers(dest="fs_command", required=True)

    p_fs_types = fs_sub.add_parser(
        "list-types",
        help="List supported filesystem image types.",
    )
    p_fs_types.add_argument(
        "--json",
        action="store_true",
        dest="cmd_json",
        help="Emit machine-readable JSON output.",
    )
    p_fs_types.set_defaults(handler=cmd_fs_list_types)

    p_fs_build = fs_sub.add_parser(
        "build",
        help="Build a FAT or YAFFS2 image from a directory.",
    )
    p_fs_build.add_argument(
        "--type",
        dest="filesystem_type",
        required=True,
        type=validate_filesystem_type,
        metavar="{fat,yaffs2}",
        help="Filesystem image type.",
    )
    p_fs_build.add_argument(
        "--source",
        required=True,
        help="Source directory whose contents become the filesystem root.",
    )
    p_fs_build.add_argument(
        "--output",
        help=(
            "Output image path. Relative paths use the project directory. "
            "Default: <build-dir>/artifacts/fs.fat or fs.yaffs2."
        ),
    )
    p_fs_build.add_argument(
        "--size",
        default="64M",
        help="FAT image size in bytes or with K/M/G/KiB/MiB/GiB suffix (default: 64M).",
    )
    p_fs_build.add_argument(
        "--sector-size",
        type=int,
        default=4096,
        help="FAT logical sector size (default: 4096).",
    )
    p_fs_build.add_argument(
        "--cluster-size",
        type=int,
        default=None,
        help="FAT cluster size in bytes (default: auto, at least 4096).",
    )
    p_fs_build.add_argument(
        "--volume-label",
        default="IMDE",
        help="FAT volume label (default: IMDE).",
    )
    p_fs_build.add_argument(
        "--page-size",
        type=int,
        choices=(2048, 4096, 8192, 16384),
        default=2048,
        help="YAFFS2 NAND page size (default: 2048).",
    )
    p_fs_build.add_argument(
        "--follow-symlinks",
        action="store_true",
        help="FAT only: follow symbolic links and package their targets.",
    )
    p_fs_build.add_argument(
        "--force",
        action="store_true",
        help="Overwrite an existing output image.",
    )
    p_fs_build.add_argument(
        "--json",
        action="store_true",
        dest="cmd_json",
        help="Emit machine-readable JSON output.",
    )
    p_fs_build.set_defaults(handler=cmd_fs_build)

    p_fs_inspect = fs_sub.add_parser(
        "inspect",
        help="Inspect and validate a FAT or YAFFS2 image.",
    )
    p_fs_inspect.add_argument("image", help="Image path relative to the project or absolute.")
    p_fs_inspect.add_argument(
        "--type",
        dest="filesystem_type",
        choices=("auto", "fat", "yaffs2"),
        default="auto",
        help="Image type (default: auto).",
    )
    p_fs_inspect.add_argument(
        "--page-size",
        type=int,
        choices=(2048, 4096, 8192, 16384),
        default=None,
        help="YAFFS2 page size override.",
    )
    p_fs_inspect.add_argument(
        "--json",
        action="store_true",
        dest="cmd_json",
        help="Emit machine-readable JSON output.",
    )
    p_fs_inspect.set_defaults(handler=cmd_fs_inspect)

    p_toolchain = sub.add_parser(
        "setup-toolchain",
        help="Detect platform and prepare toolchain under a fixed local path.",
    )
    p_toolchain.add_argument("--dest-root", help="Toolchain root directory (default: toolchains).")
    p_toolchain.add_argument(
        "--toolchain-name", help="Override platform default toolchain folder name."
    )
    p_toolchain.add_argument("--archive-name", help="Override archive filename.")
    p_toolchain.add_argument(
        "--base-url",
        help="Base URL hosting toolchain archives (<base>/<platform>/<archive>).",
    )
    p_toolchain.add_argument(
        "--url-template",
        help="Full URL template with {platform}, {toolchain_name}, {archive_name}.",
    )
    p_toolchain.add_argument(
        "--skip-download",
        action="store_true",
        help="Skip download and only verify existing local toolchain.",
    )
    p_toolchain.add_argument(
        "--force-reinstall",
        action="store_true",
        help="Reinstall even if target directory exists.",
    )
    p_toolchain.add_argument(
        "--shell",
        dest="shell_name",
        choices=("auto", "powershell", "bash", "zsh", "cmd"),
        default="auto",
        help="Shell syntax for env output.",
    )
    p_toolchain.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_toolchain.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_toolchain.set_defaults(handler=cmd_setup_toolchain)

    p_sync = sub.add_parser("sync-config", help=argparse.SUPPRESS)
    p_sync.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_sync.add_argument("remaining", nargs="*", default=[], help=argparse.SUPPRESS)
    p_sync.set_defaults(handler=cmd_sync_config)

    p_pack = sub.add_parser("pack-firmware", help=argparse.SUPPRESS)
    p_pack.add_argument(
        "--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS
    )
    p_pack.add_argument("remaining", nargs="*", default=[], help=argparse.SUPPRESS)
    p_pack.set_defaults(handler=cmd_pack_firmware)

    # Legacy command aliases (registered as hidden subparsers)
    p_alias_list = sub.add_parser("list-configs", help=argparse.SUPPRESS)
    p_alias_list.add_argument("--json", action="store_true", dest="cmd_json", help=argparse.SUPPRESS)
    p_alias_list.set_defaults(handler=cmd_list_defconfigs)

    p_alias_select = sub.add_parser("select-defconfig", help=argparse.SUPPRESS)
    p_alias_select.add_argument("defconfig", nargs="+", help=argparse.SUPPRESS)
    p_alias_select.add_argument("--reconfigure", action="store_true", help=argparse.SUPPRESS)
    p_alias_select.set_defaults(handler=cmd_use_defconfig)

    p_alias_tb = sub.add_parser("toolchain-bootstrap", help=argparse.SUPPRESS)
    p_alias_tb.add_argument("--verbose", action="store_true", dest="cmd_verbose", help=argparse.SUPPRESS)
    p_alias_tb.set_defaults(handler=cmd_setup_toolchain)

    p_complete = sub.add_parser("__complete", help=argparse.SUPPRESS)
    p_complete.add_argument(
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
    p_complete.add_argument("values", nargs="*", help=argparse.SUPPRESS)
    p_complete.set_defaults(handler=cmd_complete)

    return parser


def main() -> int:
    parser = _build_parser()
    args = parser.parse_args()
    json_requested = bool(
        getattr(args, "json", False) or getattr(args, "cmd_json", False)
    )
    try:
        ctx = create_context(args)
        if args.command != "__complete":
            ensure_first_run_bootstrap(ctx, args.command)
        return int(args.handler(ctx, args))
    except CLIError as exc:
        if ("ctx" in locals() and ctx.json_output) or json_requested:
            print(
                json.dumps(
                    {
                        "schemaVersion": 1,
                        "ok": False,
                        "error": {
                            "code": exc.code,
                            "message": str(exc),
                        },
                    },
                    indent=2,
                    ensure_ascii=False,
                )
            )
            return 2
        print(f"\n  {OutputFormatter.fail('error:')} {exc}", file=sys.stderr)
        return 2
    except subprocess.CalledProcessError as exc:
        cmd_str = " ".join(exc.cmd) if exc.cmd else "unknown command"
        print(f"\n  {OutputFormatter.fail('error:')} command failed (exit {exc.returncode}): {cmd_str}", file=sys.stderr)
        return exc.returncode
    except KeyboardInterrupt:
        print(f"\n  {OutputFormatter.warn('Interrupted.')}", file=sys.stderr)
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
