"""Kconfig property listing command."""

from __future__ import annotations

import argparse

from context import CLIError, Context
from kconfig_parser import kconfig_completion_payload
from utils import _print_json


def cmd_properties(ctx: Context, args: argparse.Namespace) -> int:
    try:
        payload = kconfig_completion_payload(ctx.project_dir, ctx.dot_config, args.prefix or "", ctx.kconfig_file)
    except ImportError as exc:
        raise CLIError(str(exc)) from exc

    if ctx.json_output:
        _print_json(payload)
        return 0

    for item in payload["symbols"]:
        type_name = item.get("type") or "-"
        prompt = item.get("prompt") or ""
        current = item.get("current")
        current_text = f" = {current}" if current is not None else ""
        print(f"{item['name']:<42} {type_name:<8} {prompt}{current_text}")
    return 0
