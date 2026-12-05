"""Menuconfig frontend discovery helpers.

All platforms use the same Python curses TUI (vendored kconfiglib menuconfig).
No platform-native binaries are used.
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

from cmake import _cmake_env
from context import Context
from utils import _run

from .tui.deps import prepend_menuconfig_pythonpath


def _menuconfig_env(ctx: Context) -> dict[str, str]:
    env = _cmake_env(ctx)
    env["KCONFIG_CONFIG"] = str(ctx.dot_config)
    env["srctree"] = str(ctx.project_dir)
    env.setdefault("TERM", "xterm-256color")
    # Ensure vendored modules (kconfiglib, windows-curses) are importable
    prepend_menuconfig_pythonpath(env, prepare_windows_curses=True)
    return env


def _find_menuconfig_command(ctx: Context) -> list[str] | None:
    """Return the unified Python curses menuconfig command for all platforms."""
    runner = Path(__file__).resolve().parent / "tui" / "runner.py"
    if not runner.is_file():
        return None
    try:
        _run(
            [sys.executable, str(runner), "--check"],
            cwd=ctx.repo_root,
            capture=True,
            verbose=False,
            env=_menuconfig_env(ctx),
        )
        return [sys.executable, str(runner)]
    except subprocess.CalledProcessError:
        return None
