"""Internal command passthrough (sync-config, pack-firmware)."""

from __future__ import annotations

import argparse
import sys

from cmake import _cmake_env
from context import CLIError, Context
from utils import _run


def _run_imde_tool(ctx: Context, relative_script: str, tool_args: list[str]) -> int:
    script = ctx.project_dir / "tools" / "imde" / relative_script
    if not script.is_file():
        raise CLIError(f"IMDE tool script not found: {script}")
    cmd = [sys.executable, str(script), *tool_args]
    _run(cmd, cwd=ctx.project_dir, verbose=ctx.verbose, env=_cmake_env(ctx))
    return 0


def cmd_sync_config(ctx: Context, args: argparse.Namespace) -> int:
    return _run_imde_tool(ctx, "config/sync_config.py", getattr(args, "remaining", []))


def cmd_pack_firmware(ctx: Context, args: argparse.Namespace) -> int:
    return _run_imde_tool(ctx, "pack/pack_firmware.py", getattr(args, "remaining", []))
