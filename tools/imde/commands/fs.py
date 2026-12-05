"""Filesystem image packaging commands."""

from __future__ import annotations

import argparse

from context import CLIError, Context
from fs_pack.common import FsPackError, format_size, resolve_input_path, resolve_output_path
from fs_pack.service import (
    SUPPORTED_TYPES,
    build_filesystem,
    filesystem_types_payload,
    inspect_filesystem,
)
from output import OutputFormatter
from utils import _print_json


def cmd_fs_list_types(ctx: Context, _args: argparse.Namespace) -> int:
    payload = filesystem_types_payload()
    if ctx.json_output:
        _print_json(payload)
        return 0
    formatter = OutputFormatter()
    formatter.header("Filesystem image types")
    for item in payload["filesystems"]:
        formatter.item(f"{item['type']:<8} {item['name']}: {item['description']}")
    formatter.blank()
    return 0


def cmd_fs_build(ctx: Context, args: argparse.Namespace) -> int:
    source = resolve_input_path(ctx.project_dir, args.source)
    if args.output:
        output = resolve_output_path(ctx.project_dir, args.output)
    else:
        suffix = ".fat" if args.filesystem_type == "fat" else ".yaffs2"
        output = (ctx.artifact_dir / f"fs{suffix}").resolve()
    try:
        payload = build_filesystem(
            args.filesystem_type,
            source,
            output,
            size=args.size,
            sector_size=args.sector_size,
            cluster_size=args.cluster_size,
            volume_label=args.volume_label,
            page_size=args.page_size,
            force=args.force,
            follow_symlinks=args.follow_symlinks,
        )
    except FsPackError as exc:
        raise CLIError(str(exc), code=exc.code) from exc

    if ctx.json_output:
        _print_json(payload)
        return 0

    formatter = OutputFormatter()
    formatter.header("Filesystem image")
    formatter.kv("Type", str(payload["type"]).upper())
    formatter.kv("Source", formatter.dim(str(payload["source"])))
    formatter.kv("Output", str(payload["output"]))
    formatter.kv("Size", format_size(int(payload["imageSize"])))
    if payload["type"] == "fat":
        formatter.kv("FAT type", payload["fatType"])
        formatter.kv(
            "Geometry",
            f"sector={payload['sectorSize']} cluster={payload['clusterSize']}",
        )
    else:
        formatter.kv(
            "Geometry",
            f"page={payload['pageSize']} data={payload['dataBytesPerPage']}",
        )
    formatter.kv(
        "Source tree",
        f"{payload['fileCount']} files, {payload['directoryCount']} dirs, "
        f"{payload['symlinkCount']} symlinks",
    )
    formatter.kv("Payload", format_size(int(payload["payloadBytes"])))
    formatter.blank()
    formatter.success(f"Created {payload['output']}")
    formatter.blank()
    return 0


def cmd_fs_inspect(ctx: Context, args: argparse.Namespace) -> int:
    path = resolve_input_path(ctx.project_dir, args.image)
    try:
        payload = inspect_filesystem(
            path,
            filesystem_type=args.filesystem_type,
            page_size=args.page_size,
        )
    except FsPackError as exc:
        raise CLIError(str(exc), code=exc.code) from exc
    if ctx.json_output:
        _print_json(payload)
        return 0
    formatter = OutputFormatter()
    formatter.header("Filesystem image")
    formatter.kv("Path", payload["path"])
    formatter.kv("Type", str(payload["type"]).upper())
    formatter.kv("Size", format_size(int(payload["imageSize"])))
    if payload["type"] == "fat":
        formatter.kv("FAT type", payload["fatType"])
        formatter.kv("Sector", payload["sectorSize"])
        formatter.kv("Cluster", payload["clusterSize"])
        formatter.kv("Free clusters", payload["freeClusters"])
    else:
        formatter.kv("Page size", payload["pageSize"])
        formatter.kv("Data/page", payload["dataBytesPerPage"])
        formatter.kv("Objects", payload["objects"])
        formatter.kv("Pages", payload["pages"])
    formatter.kv("Valid", formatter.ok("yes"))
    formatter.blank()
    return 0


def validate_type(value: str) -> str:
    normalized = value.strip().lower()
    if normalized not in SUPPORTED_TYPES:
        raise argparse.ArgumentTypeError(
            f"filesystem type must be one of: {', '.join(SUPPORTED_TYPES)}"
        )
    return normalized
