"""Menuconfig command."""

from __future__ import annotations

import argparse

from cmake import _run_configure
from context import CLIError, Context
from menuconfig.utils import _find_menuconfig_command, _menuconfig_env
from utils import _run


def cmd_menuconfig(ctx: Context, args: argparse.Namespace) -> int:
    if not ctx.dot_config.is_file():
        raise CLIError("No .config found. Run `imde use-defconfig <source> <config>` first.")

    if args.configure_if_needed:
        if not ctx.cmake_cache.is_file():
            _run_configure(ctx)
    else:
        if not ctx.cmake_cache.is_file():
            raise CLIError(
                "Build dir is not configured. Use --configure-if-needed or run `configure` first."
            )

    cmd = _find_menuconfig_command(ctx)
    if cmd is None:
        msg = (
            "Python curses menuconfig is not available. "
            "On Windows, install a matching windows-curses wheel from "
"tools/imde/wheels/."
        )
        raise CLIError(msg)

    kconfig = ctx.kconfig_file
    if not kconfig.is_file():
        raise CLIError(f"Kconfig not found: {kconfig}")

    print("\033[90mUsing Python curses TUI frontend (terminal UI).\033[0m")

    # Snapshot .config mtime before menuconfig to detect changes
    config_mtime = ctx.dot_config.stat().st_mtime if ctx.dot_config.is_file() else 0

    _run(cmd + [str(kconfig)], cwd=ctx.project_dir, verbose=ctx.verbose, env=_menuconfig_env(ctx))

    # Only sync + reconfigure if .config was actually modified
    if ctx.dot_config.is_file() and ctx.dot_config.stat().st_mtime != config_mtime:
        import subprocess as _sp, sys as _sys
        script = ctx.project_dir / "tools" / "imde" / "config" / "sync_config.py"
        generated_cmake = ctx.build_dir / "generated" / "config" / "sdk_config.cmake"
        _sp.run([
            _sys.executable, str(script),
            "--sdk-root", str(ctx.project_dir),
            "--dot-config", str(ctx.dot_config),
            "--kconfig", str(ctx.kconfig_file),
            "--out-header", str(ctx.build_dir / "generated" / "config" / "sdk_config.h"),
            "--out-cmake", str(generated_cmake),
            "--quiet",
        ], check=True, timeout=300)
        from bootstrap import ensure_cmake, ensure_ninja
        ensure_cmake(ctx)
        ensure_ninja(ctx)
        _run_configure(ctx)
        print("\033[90mIMDE: synced .config → sdk_config.h/cmake, re-ran cmake configure. Ready to build.\033[0m", file=_sys.stderr)
    return 0
