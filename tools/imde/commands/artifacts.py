"""Artifact listing command."""

from __future__ import annotations

import argparse

from context import Context
from output import OutputFormatter
from utils import _artifact_payload, _print_json


def cmd_artifacts(ctx: Context, _args: argparse.Namespace) -> int:
    payload = _artifact_payload(ctx)
    if ctx.json_output:
        _print_json(payload)
        return 0
    f = OutputFormatter()
    f.header("Artifacts")
    f.kv("Dir", f.dim(payload["artifactDir"]))
    for key, meta in payload["artifacts"].items():
        exists = meta["exists"]
        enabled = meta.get("enabled", True)
        icon = f.check(exists) if enabled else f.dim("-")
        label = f.ok(key) if exists else f.dim(key)
        state = "" if enabled else f.dim(" (disabled)")
        f.info(f"  {icon} {label:<16} {f.dim(meta['path'])}{state}")
    f.blank()
    return 0
