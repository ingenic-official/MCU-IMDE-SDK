"""Clean commands."""

from __future__ import annotations

import argparse
import os
import shutil
import stat
import time
from pathlib import Path

from bootstrap import ensure_cmake
from cmake import _cmake_command_path, _cmake_env, _run
from context import CLIError, Context, ensure_path_within
from output import OutputFormatter


def _has_symlinks(path: Path) -> bool:
    for root, dirs, files in os.walk(path, followlinks=False):
        for names in (dirs, files):
            for name in names:
                if os.path.islink(os.path.join(root, name)):
                    return True
    return False


def _remove_readonly_windows_file(function, path: str, _exc_info: object) -> None:
    """Retry a Windows deletion after clearing a read-only file attribute."""
    if os.name != "nt":
        raise PermissionError(path)
    try:
        os.chmod(path, stat.S_IWRITE)
        function(path)
    except OSError:
        # Virus scanners and indexers can hold a handle briefly after CMake or
        # Ninja exits. Give the handle time to close before reporting failure.
        last_error: OSError | None = None
        for _attempt in range(5):
            time.sleep(0.2)
            try:
                function(path)
                return
            except OSError as exc:
                last_error = exc
        if last_error is not None:
            raise last_error


def _remove_build_directory(path: Path) -> None:
    if os.name == "nt":
        shutil.rmtree(path, onerror=_remove_readonly_windows_file)
        return
    shutil.rmtree(path)


def cmd_clean(ctx: Context, _args: argparse.Namespace) -> int:
    ensure_cmake(ctx)
    if ctx.use_preset:
        cmd = [
            _cmake_command_path(ctx),
            "--build",
            "--preset",
            ctx.build_preset,
            "--target",
            "clean",
        ]
    else:
        cmd = [
            _cmake_command_path(ctx),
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

    try:
        _remove_build_directory(build_dir)
    except OSError as exc:
        raise CLIError(
            f"Failed to remove build directory {build_dir}: {exc}. "
            "Close build tools or terminals that still hold files in this directory, then retry."
        ) from exc
    f.info(f"{f.ok('✓')} Removed {f.bold(str(build_dir))}")
    return 0
