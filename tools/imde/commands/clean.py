"""Clean commands."""

from __future__ import annotations

import argparse
import os
import shutil
from pathlib import Path

from cmake import _cmake_env, _run
from context import CLIError, Context, ensure_path_within
from output import OutputFormatter


def _has_symlinks(path: Path) -> bool:
    for root, dirs, files in os.walk(path, followlinks=False):
        for names in (dirs, files):
            for name in names:
                if os.path.islink(os.path.join(root, name)):
                    return True
    return False


def cmd_clean(ctx: Context, _args: argparse.Namespace) -> int:
    if ctx.use_preset:
        cmd = [
            "cmake",
            "--build",
            "--preset",
            ctx.build_preset,
            "--target",
            "clean",
        ]
    else:
        cmd = [
            "cmake",
            "--build",
            str(ctx.build_dir),
            "--target",
            "clean",
        ]
    _run(cmd, cwd=ctx.project_dir, verbose=ctx.verbose, env=_cmake_env(ctx))
    return 0


def cmd_fullclean(ctx: Context, _args: argparse.Namespace) -> int:
    f = OutputFormatter()
    build_dir = ensure_path_within(
        ctx.build_dir,
        ctx.project_dir,
        "Build directory",
        allow_equal=False,
    )

    if not build_dir.exists():
        f.info(f"Build directory does not exist: {f.dim(str(build_dir))}")
        return 0

    if _has_symlinks(build_dir):
        raise CLIError(
            f"Build directory contains symlinks: {build_dir}. "
            "Remove manually to avoid accidental deletion of linked targets."
        )

    shutil.rmtree(build_dir)
    f.info(f"{f.ok('✓')} Removed {f.bold(str(build_dir))}")
    return 0
