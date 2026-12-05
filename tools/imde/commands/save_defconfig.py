"""Save-defconfig command: write the full resolved config as defconfig."""

from __future__ import annotations

import argparse

from context import CLIError, Context
from kconfig_parser import load_kconfig, write_min_config
from output import OutputFormatter


def cmd_save_defconfig(ctx: Context, args: argparse.Namespace) -> int:
    if not ctx.dot_config.is_file():
        raise CLIError(f"Missing {ctx.dot_config}. Run `imde use-defconfig` first.")

    name: str = args.name
    if not name.endswith("_defconfig"):
        name = f"{name}_defconfig"

    output_path = ctx.defconfig_root / name
    output_path.parent.mkdir(parents=True, exist_ok=True)

    if output_path.is_file() and not args.force:
        raise CLIError(f"Defconfig already exists: {output_path}. Use --force to overwrite.")

    try:
        kconf = load_kconfig(ctx.project_dir, ctx.dot_config, ctx.kconfig_file)
        write_min_config(kconf, output_path)
    except ImportError:
        raise CLIError("kconfiglib is required for save-defconfig.") from None

    f = OutputFormatter()
    f.info(f"{f.ok('✓')} Saved to {f.bold(str(output_path))}")
    return 0
