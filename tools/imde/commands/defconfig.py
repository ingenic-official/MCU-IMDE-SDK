"""Defconfig management commands."""

from __future__ import annotations

import argparse
import json
import shutil
from itertools import groupby
from pathlib import Path

from commands.registry import USER_COMMANDS
from context import CLIError, Context
from defconfig_utils import (
    defconfig_group_tokens,
    defconfig_source_map,
    defconfig_source_groups,
    defconfig_source_tokens,
    defconfig_token_map as _defconfig_token_map,
)
from bsp_utils import bsp_source_map, bsp_source_tokens
from defconfig_utils import (
    get_defconfig_relpath,
    iter_defconfig_paths,
    resolve_defconfig_group_selection,
    resolve_defconfig_path,
    resolve_defconfig_selection,
)
from kconfig_parser import kconfig_completion_payload
from output import OutputFormatter
from utils import _print_json


def iter_defconfigs(ctx: Context) -> list[Path]:
    return iter_defconfig_paths(ctx.project_dir, ctx.defconfig_roots)


def defconfig_rel(ctx: Context, path: Path) -> str:
    return get_defconfig_relpath(ctx.project_dir, path)


def defconfig_token_map(ctx: Context) -> list[dict[str, str | Path]]:
    return _defconfig_token_map(ctx.project_dir, ctx.defconfig_roots)


def resolve_defconfig(ctx: Context, raw: str) -> Path:
    try:
        return resolve_defconfig_path(ctx.project_dir, raw, ctx.defconfig_roots)
    except (FileNotFoundError, ValueError) as exc:
        raise CLIError(str(exc)) from exc


def resolve_defconfig_args(ctx: Context, values: list[str]) -> Path:
    if len(values) == 1:
        return resolve_defconfig(ctx, values[0])
    if len(values) == 2:
        try:
            return resolve_defconfig_selection(
                ctx.project_dir,
                values[0],
                values[1],
                ctx.defconfig_roots,
            )
        except (FileNotFoundError, ValueError) as exc:
            raise CLIError(str(exc)) from exc
    if len(values) == 3 and values[0] == "test":
        try:
            return resolve_defconfig_group_selection(
                ctx.project_dir,
                values[0],
                values[1],
                values[2],
                ctx.defconfig_roots,
            )
        except (FileNotFoundError, ValueError) as exc:
            raise CLIError(str(exc)) from exc
    raise CLIError(
        "use-defconfig expects `<source> <config>`, "
        "`test <chip> <config>`, or one legacy token."
    )


def _completion_targets(ctx: Context) -> list[str]:
    targets = ["clean"]
    try:
        presets = json.loads(ctx.presets_file.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return targets

    build_presets = presets.get("buildPresets", [])
    if not isinstance(build_presets, list):
        return targets

    for preset in build_presets:
        if not isinstance(preset, dict):
            continue
        if preset.get("name") != ctx.build_preset:
            continue
        raw_targets = preset.get("targets", [])
        if isinstance(raw_targets, list):
            for target in raw_targets:
                text = str(target)
                if text not in targets:
                    targets.append(text)
        break
    return targets


def _board_family(item: dict[str, str | Path]) -> str:
    return str(item.get("family", ""))


def _group_key(item: dict[str, str | Path]) -> tuple[str, str]:
    return str(item["root"]), _board_family(item)


def cmd_list_defconfigs(ctx: Context, _args: argparse.Namespace) -> int:
    items = defconfig_token_map(ctx)
    if not items:
        roots = ", ".join(str(root) for root in ctx.defconfig_roots)
        raise CLIError(f"No defconfig files under configured roots: {roots}")

    if ctx.json_output:
        payload = {
            "projectDir": str(ctx.project_dir),
            "defconfigRoot": str(ctx.defconfig_root),
            "defconfigRoots": [str(root) for root in ctx.defconfig_roots],
            "defconfigs": [
                {
                    "token": str(item["token"]),
                    "name": str(item["basename"]),
                    "relativePath": str(item["relative"]),
                    "path": str(Path(item["path"])),
                    "sourceRoot": str(item["root"]),
                    "rootRelativePath": str(item["rootRelative"]),
                    "boardFamily": _board_family(item),
                    "microchip": str(item["microchip"]),
                    "board": str(item["board"]),
                }
                for item in items
            ],
        }
        _print_json(payload)
    else:
        f = OutputFormatter()
        f.header(f"Defconfigs ({len(items)})")
        items_sorted = sorted(items, key=lambda item: (*_group_key(item), str(item["relative"])))
        for (source_root, family), group in groupby(items_sorted, key=_group_key):
            group_list = list(group)
            f.section(f"{source_root}/{family}" if family else source_root)
            for item in group_list:
                token = str(item["token"])
                rel = str(item["relative"])
                if token == item.get("basename", ""):
                    f.item(f"{token:<30}{f.dim(rel)}")
                else:
                    f.item(f"{token:<30}{f.dim(rel)}")
        f.blank()
    return 0


def cmd_use_defconfig(ctx: Context, args: argparse.Namespace) -> int:
    defconfig_path = resolve_defconfig_args(ctx, list(args.defconfig))
    ctx.dot_config.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(defconfig_path, ctx.dot_config)
    f = OutputFormatter()
    try:
        selected = defconfig_rel(ctx, defconfig_path)
    except ValueError:
        # Copying already succeeded; a defconfig that is outside config/
        # only lacks a display-relative path.
        selected = str(defconfig_path)
    f.info(f"{f.ok('✓')} Selected {f.bold(selected)}")
    f.info(f"  Written to {f.dim(str(ctx.dot_config))}")
    if args.reconfigure:
        from commands.configure import cmd_configure

        return cmd_configure(ctx, args)
    return 0


def cmd_complete(ctx: Context, args: argparse.Namespace) -> int:
    values = list(getattr(args, "values", []))
    prefix = values[0] if values else ""
    if args.kind == "subcommand":
        values = USER_COMMANDS
    elif args.kind == "defconfig-source":
        values = sorted(defconfig_source_map(ctx.project_dir, ctx.defconfig_roots))
    elif args.kind == "bsp-source":
        values = sorted(bsp_source_map(ctx.project_dir, ctx.bsp_roots))
    elif args.kind == "bsp":
        source = values[0] if len(values) > 1 else ""
        prefix = values[1] if len(values) > 1 else prefix
        values = bsp_source_tokens(ctx.project_dir, source, ctx.bsp_roots) if source else []
    elif args.kind == "defconfig-group":
        source = values[0] if len(values) > 1 else ""
        prefix = values[1] if len(values) > 1 else prefix
        values = defconfig_source_groups(ctx.project_dir, source, ctx.defconfig_roots)
    elif args.kind == "defconfig":
        source = values[0] if len(values) > 1 else ""
        group = values[1] if len(values) > 2 else ""
        prefix = values[2] if len(values) > 2 else values[1] if len(values) > 1 else prefix
        values = (
            defconfig_group_tokens(ctx.project_dir, source, group, ctx.defconfig_roots)
            if group
            else defconfig_source_tokens(ctx.project_dir, source, ctx.defconfig_roots)
            if source
            else [str(item["token"]) for item in defconfig_token_map(ctx)]
        )
    elif args.kind == "property":
        try:
            values = [
                item["name"]
                for item in kconfig_completion_payload(ctx.project_dir, ctx.dot_config, prefix, ctx.kconfig_file)[
                    "symbols"
                ]
            ]
        except ImportError:
            values = []
    elif args.kind == "target":
        values = _completion_targets(ctx)
    elif args.kind == "filesystem-type":
        values = ["fat", "yaffs2"]
    else:
        values = []

    normalized = prefix.upper() if args.kind == "property" else prefix
    seen: set[str] = set()
    for value in values:
        if value in seen:
            continue
        seen.add(value)
        if not normalized or value.startswith(normalized):
            print(value)
    return 0
