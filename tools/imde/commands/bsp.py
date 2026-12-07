"""BSP discovery commands."""

from __future__ import annotations

import argparse

from bsp_utils import bsp_source_map, iter_bsp_paths
from context import CLIError, Context
from output import OutputFormatter
from utils import _print_json


def cmd_list_bsps(ctx: Context, _args: argparse.Namespace) -> int:
    paths = iter_bsp_paths(ctx.project_dir, ctx.bsp_roots)
    if not paths:
        roots = ", ".join(str(root) for root in ctx.bsp_roots)
        raise CLIError(f"No BSP directories under configured roots: {roots}")

    source_roots = bsp_source_map(ctx.project_dir, ctx.bsp_roots)
    items = []
    for path in paths:
        relative = path.relative_to(ctx.project_dir).as_posix()
        source = next(
            (name for name, root in source_roots.items() if root in path.parents),
            "unknown",
        )
        items.append({"source": source, "name": path.name, "relativePath": relative, "path": str(path)})

    if ctx.json_output:
        _print_json({
            "projectDir": str(ctx.project_dir),
            "bspRoots": [str(root) for root in ctx.bsp_roots],
            "bsps": items,
        })
        return 0

    formatter = OutputFormatter()
    formatter.header(f"BSPs ({len(items)})")
    for source in ("proj", "test"):
        source_items = [item for item in items if item["source"] == source]
        if not source_items:
            continue
        formatter.section(f"{source} ({len(source_items)})")
        for item in source_items:
            formatter.item(item["relativePath"])
    formatter.blank()
    return 0
