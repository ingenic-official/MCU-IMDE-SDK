"""Setup-toolchain command."""

from __future__ import annotations

import argparse
import sys

from context import CLIError, Context
from utils import _run


def cmd_setup_toolchain(ctx: Context, args: argparse.Namespace) -> int:
    setup_script = ctx.project_dir / "tools" / "imde" / "setup_toolchain.py"
    if not setup_script.is_file():
        raise CLIError(f"Toolchain setup script not found: {setup_script}")

    cmd = [
        sys.executable,
        str(setup_script),
        "--repo-root",
        str(ctx.project_dir),
    ]
    if args.dest_root:
        cmd.extend(["--dest-root", args.dest_root])
    if args.toolchain_name:
        cmd.extend(["--toolchain-name", args.toolchain_name])
    if args.archive_name:
        cmd.extend(["--archive-name", args.archive_name])
    if args.base_url:
        cmd.extend(["--base-url", args.base_url])
    if args.url_template:
        cmd.extend(["--url-template", args.url_template])
    if args.skip_download:
        cmd.append("--skip-download")
    if args.force_reinstall:
        cmd.append("--force-reinstall")
    if args.shell_name:
        cmd.extend(["--shell", args.shell_name])
    if ctx.json_output or args.cmd_json:
        cmd.append("--json")

    _run(cmd, cwd=ctx.project_dir, verbose=ctx.verbose)
    return 0
