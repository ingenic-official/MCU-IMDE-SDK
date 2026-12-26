"""CMake configure command."""

from __future__ import annotations

import argparse

from bootstrap import ensure_cmake, ensure_ninja
from cmake import _run_configure
from context import CLIError, Context
from generated_config import (
    remove_disabled_generation_artifacts,
    sync_generated_config,
)


def cmd_configure(ctx: Context, args: argparse.Namespace) -> int:
    if not ctx.project_dir.is_dir():
        raise CLIError(f"Project directory not found: {ctx.project_dir}")
    if not ctx.use_preset and ctx.toolchain_file is not None and not ctx.toolchain_file.is_file():
        raise CLIError(f"Toolchain file not found: {ctx.toolchain_file}")
    if not ctx.dot_config.is_file():
        raise CLIError(
            f"Missing {ctx.dot_config}. Run "
            f"`imde list-defconfigs` to see available defconfigs, "
            f"then `imde use-defconfig <source> <config>` to select one."
        )
    ctx.build_dir.mkdir(parents=True, exist_ok=True)
    sync_generated_config(ctx)
    remove_disabled_generation_artifacts(ctx)
    ensure_cmake(ctx)
    ensure_ninja(ctx)
    _run_configure(
        ctx,
        fresh=bool(ctx.use_preset and getattr(args, "fresh", False)),
    )
    return 0
