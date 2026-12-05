"""Public filesystem packaging service used by the IMDE CLI and extensions."""

from __future__ import annotations

import time
from pathlib import Path

from fs_pack.common import FsPackError
from fs_pack.fat import build_fat_image, inspect_fat_image
from fs_pack.yaffs2 import build_yaffs2_image, inspect_yaffs2_image

SCHEMA_VERSION = 1
SUPPORTED_TYPES = ("fat", "yaffs2")


def filesystem_types_payload() -> dict[str, object]:
    common_options = [
        {
            "name": "source",
            "cli": "--source",
            "type": "directory",
            "required": True,
        },
        {
            "name": "output",
            "cli": "--output",
            "type": "file",
            "required": False,
        },
        {
            "name": "force",
            "cli": "--force",
            "type": "boolean",
            "required": False,
            "default": False,
        },
    ]
    return {
        "schemaVersion": SCHEMA_VERSION,
        "filesystems": [
            {
                "type": "fat",
                "name": "FAT",
                "description": "FAT12/FAT16/FAT32 with VFAT long file names",
                "extensions": [".fat", ".img"],
                "defaultOutputName": "fs.fat",
                "requiresHostTools": False,
                "defaults": {
                    "size": "64M",
                    "sectorSize": 4096,
                    "volumeLabel": "IMDE",
                },
                "options": common_options
                + [
                    {
                        "name": "size",
                        "cli": "--size",
                        "type": "size",
                        "default": "64M",
                    },
                    {
                        "name": "sectorSize",
                        "cli": "--sector-size",
                        "type": "integer",
                        "default": 4096,
                        "choices": [512, 1024, 2048, 4096, 8192, 16384, 32768],
                    },
                    {
                        "name": "clusterSize",
                        "cli": "--cluster-size",
                        "type": "integer",
                        "default": None,
                    },
                    {
                        "name": "volumeLabel",
                        "cli": "--volume-label",
                        "type": "string",
                        "default": "IMDE",
                    },
                    {
                        "name": "followSymlinks",
                        "cli": "--follow-symlinks",
                        "type": "boolean",
                        "default": False,
                    },
                ],
            },
            {
                "type": "yaffs2",
                "name": "YAFFS2",
                "description": "YAFFS2 with in-band tags for SPI NAND partitions",
                "extensions": [".yaffs2"],
                "defaultOutputName": "fs.yaffs2",
                "requiresHostTools": False,
                "defaults": {
                    "pageSize": 2048,
                },
                "options": common_options
                + [
                    {
                        "name": "pageSize",
                        "cli": "--page-size",
                        "type": "integer",
                        "default": 2048,
                        "choices": [2048, 4096, 8192, 16384],
                    }
                ],
            },
        ],
    }


def build_filesystem(
    filesystem_type: str,
    source: Path,
    output: Path,
    *,
    size: str | int = "64M",
    sector_size: int = 4096,
    cluster_size: int | None = None,
    volume_label: str = "IMDE",
    page_size: int = 2048,
    force: bool = False,
    follow_symlinks: bool = False,
) -> dict[str, object]:
    started = time.monotonic()
    if filesystem_type == "fat":
        details = build_fat_image(
            source,
            output,
            image_size=size,
            sector_size=sector_size,
            cluster_size=cluster_size,
            volume_label=volume_label,
            force=force,
            follow_symlinks=follow_symlinks,
        )
    elif filesystem_type == "yaffs2":
        details = build_yaffs2_image(
            source,
            output,
            page_size=page_size,
            force=force,
        )
    else:
        raise FsPackError(
            f"unsupported filesystem type {filesystem_type!r}; expected one of "
            f"{', '.join(SUPPORTED_TYPES)}"
        )
    details = dict(details)
    details["schemaVersion"] = SCHEMA_VERSION
    details["ok"] = True
    details["generationTimeMs"] = round((time.monotonic() - started) * 1000, 3)
    return details


def inspect_filesystem(
    path: Path,
    *,
    filesystem_type: str = "auto",
    page_size: int | None = None,
) -> dict[str, object]:
    if filesystem_type == "fat":
        payload = inspect_fat_image(path)
    elif filesystem_type == "yaffs2":
        payload = inspect_yaffs2_image(path, page_size=page_size)
    elif filesystem_type == "auto":
        errors: list[str] = []
        try:
            payload = inspect_fat_image(path)
        except FsPackError as exc:
            errors.append(f"fat: {exc}")
            try:
                payload = inspect_yaffs2_image(path, page_size=page_size)
            except FsPackError as yaffs_exc:
                errors.append(f"yaffs2: {yaffs_exc}")
                raise FsPackError("; ".join(errors)) from yaffs_exc
    else:
        raise FsPackError(
            f"unsupported filesystem type {filesystem_type!r}; expected auto, "
            f"{', '.join(SUPPORTED_TYPES)}"
        )
    payload = dict(payload)
    payload["schemaVersion"] = SCHEMA_VERSION
    payload["ok"] = True
    return payload
