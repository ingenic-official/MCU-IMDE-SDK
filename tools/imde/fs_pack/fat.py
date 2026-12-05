"""Dependency-free FAT12/FAT16/FAT32 image writer and inspector."""

from __future__ import annotations

import datetime as _datetime
import math
import os
import struct
from dataclasses import dataclass, field
from pathlib import Path
from typing import BinaryIO

from fs_pack.common import (
    FsPackError,
    SourceNode,
    ensure_output_outside_source,
    parse_size,
    require_power_of_two,
    scan_source_tree,
    tree_stats,
    validate_output,
)

_FAT_ATTR_VOLUME_ID = 0x08
_FAT_ATTR_DIRECTORY = 0x10
_FAT_ATTR_ARCHIVE = 0x20
_FAT_ATTR_LFN = 0x0F

_FAT12_MAX_CLUSTERS = 0xFF4
_FAT16_MAX_CLUSTERS = 0xFFF4
_FAT32_MAX_CLUSTERS = 0x0FFFFFF4

_SHORT_NAME_ALLOWED = set(
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789$%'-_@~`!(){}^#&"
)
_SHORT_NAME_FORBIDDEN_INPUT = set('\\/:*?"<>|')


@dataclass
class _FatNode:
    source: SourceNode
    parent: "_FatNode | None" = None
    short_name: bytes = b""
    lfn: bytes = b""
    entries_size: int = 0
    first_cluster: int = 0
    cluster_count: int = 0
    children: list["_FatNode"] = field(default_factory=list)
    is_root: bool = False

    @property
    def is_dir(self) -> bool:
        return self.source.kind == "directory"


@dataclass(frozen=True)
class _Geometry:
    total_sectors: int
    sector_size: int
    sectors_per_cluster: int
    cluster_size: int
    reserved_sectors: int
    fat_count: int
    fat_size_sectors: int
    root_entry_count: int
    root_dir_sectors: int
    total_clusters: int
    fat_type: str

    @property
    def fat_start_sector(self) -> int:
        return self.reserved_sectors

    @property
    def root_start_sector(self) -> int:
        return self.reserved_sectors + self.fat_count * self.fat_size_sectors

    @property
    def data_start_sector(self) -> int:
        return self.root_start_sector + self.root_dir_sectors

    @property
    def cluster_bytes(self) -> int:
        return self.cluster_size


def _fat_date_time(timestamp: float) -> tuple[int, int]:
    try:
        value = _datetime.datetime.fromtimestamp(timestamp)
    except (OverflowError, OSError, ValueError):
        value = _datetime.datetime(1980, 1, 1)
    if value.year < 1980:
        value = _datetime.datetime(1980, 1, 1)
    if value.year > 2107:
        value = _datetime.datetime(2107, 12, 31, 23, 59, 58)
    fat_date = ((value.year - 1980) << 9) | (value.month << 5) | value.day
    fat_time = (value.hour << 11) | (value.minute << 5) | (value.second // 2)
    return fat_date, fat_time


def _sanitize_short_component(value: str) -> str:
    result = []
    for char in value.upper():
        if char in _SHORT_NAME_ALLOWED:
            result.append(char)
        else:
            result.append("_")
    return "".join(result)


def _split_short_name(name: str) -> tuple[str, str]:
    stripped = name.rstrip(" .")
    if not stripped:
        return "_", ""
    dot = stripped.rfind(".")
    if dot <= 0:
        return stripped, ""
    return stripped[:dot], stripped[dot + 1 :]


def _is_exact_83(base: str, extension: str) -> bool:
    def valid_component(value: str, maximum: int) -> bool:
        return (
            len(value) <= maximum
            and all(char in _SHORT_NAME_ALLOWED or char == " " for char in value)
            and not value.endswith(" ")
        )

    return valid_component(base, 8) and valid_component(extension, 3)


def _assign_short_names(node: _FatNode) -> None:
    if not node.is_dir:
        raise FsPackError("internal FAT writer error: short names assigned to a file")

    used: set[bytes] = set()
    used_long_names: set[str] = set()
    for child in node.children:
        _validate_fat_name(child.source.name)
        folded_name = child.source.name.casefold()
        if folded_name in used_long_names:
            raise FsPackError(
                f"FAT file names collide ignoring case in "
                f"{node.source.relative_path}: {child.source.name!r}"
            )
        used_long_names.add(folded_name)
        base_raw, ext_raw = _split_short_name(child.source.name)
        base = _sanitize_short_component(base_raw)
        extension = _sanitize_short_component(ext_raw)
        needs_lfn = not (
            child.source.name == child.source.name.upper()
            and _is_exact_83(base_raw, ext_raw)
            and base_raw == base
            and ext_raw == extension
        )

        if _is_exact_83(base, extension) and not needs_lfn:
            candidate = _pack_short_name(base, extension)
            if candidate in used:
                needs_lfn = True
            else:
                child.short_name = candidate
                used.add(candidate)
                if child.is_dir:
                    _assign_short_names(child)
                continue

        base = base[:8] or "_"
        extension = extension[:3]
        counter = 1
        while True:
            suffix = f"~{counter}"
            short_base = f"{base[: max(0, 8 - len(suffix))]}{suffix}"
            candidate = _pack_short_name(short_base, extension)
            if candidate not in used:
                break
            counter += 1
            if counter > 999999:
                raise FsPackError(
                    f"too many FAT short-name collisions in directory {node.source.relative_path}"
                )
        child.short_name = candidate
        child.lfn = _build_lfn_entries(child.source.name, candidate)
        used.add(candidate)
        if child.is_dir:
            _assign_short_names(child)


def _validate_fat_name(name: str) -> None:
    if not name or name in (".", ".."):
        raise FsPackError(f"invalid FAT entry name: {name!r}")
    if name != name.rstrip(" ."):
        raise FsPackError(f"FAT file names cannot end with a space or period: {name!r}")
    if any(char in name for char in _SHORT_NAME_FORBIDDEN_INPUT) or any(
        ord(char) < 0x20 for char in name
    ):
        raise FsPackError(f"file name is not representable in FAT: {name!r}")
    encoded = name.encode("utf-16le")
    if len(encoded) // 2 > 255:
        raise FsPackError(f"FAT long file name exceeds 255 UTF-16 code units: {name!r}")


def _pack_short_name(base: str, extension: str) -> bytes:
    return f"{base:<8.8}{extension:<3.3}".encode("ascii")


def _short_name_checksum(short_name: bytes) -> int:
    checksum = 0
    for value in short_name:
        checksum = (((checksum & 1) << 7) | (checksum >> 1)) + value
        checksum &= 0xFF
    return checksum


def _build_lfn_entries(name: str, short_name: bytes) -> bytes:
    units = list(struct.unpack(f"<{len(name.encode('utf-16le')) // 2}H", name.encode("utf-16le")))
    if len(units) > 255:
        raise FsPackError(f"FAT long file name exceeds 255 UTF-16 code units: {name!r}")
    units.append(0)
    while len(units) % 13:
        units.append(0xFFFF)
    count = len(units) // 13
    checksum = _short_name_checksum(short_name)
    records: list[bytes] = []
    for ordinal in range(count, 0, -1):
        chunk = units[(ordinal - 1) * 13 : ordinal * 13]
        sequence = ordinal | (0x40 if ordinal == count else 0)
        record = bytearray(32)
        record[0] = sequence
        record[1:11] = struct.pack("<5H", *chunk[0:5])
        record[11] = _FAT_ATTR_LFN
        record[12] = 0
        record[13] = checksum
        record[14:26] = struct.pack("<6H", *chunk[5:11])
        record[26:28] = b"\x00\x00"
        record[28:32] = struct.pack("<2H", *chunk[11:13])
        records.append(bytes(record))
    return b"".join(records)


def _directory_records(node: _FatNode, *, is_root: bool) -> bytes:
    records: list[bytes] = []
    if not is_root:
        records.append(
            _short_entry(
                b".          ",
                _FAT_ATTR_DIRECTORY,
                first_cluster=node.first_cluster,
                size=0,
                mtime=node.source.mtime,
            )
        )
        parent_cluster = (
            0
            if node.parent is None or node.parent.is_root
            else node.parent.first_cluster
        )
        records.append(
            _short_entry(
                b"..         ",
                _FAT_ATTR_DIRECTORY,
                first_cluster=parent_cluster,
                size=0,
                mtime=node.parent.source.mtime if node.parent is not None else node.source.mtime,
            )
        )
    for child in node.children:
        if child.lfn:
            records.append(child.lfn)
        attr = _FAT_ATTR_DIRECTORY if child.is_dir else _FAT_ATTR_ARCHIVE
        records.append(
            _short_entry(
                child.short_name,
                attr,
                first_cluster=child.first_cluster,
                size=0 if child.is_dir else child.source.size,
                mtime=child.source.mtime,
            )
        )
    return b"".join(records)


def _short_entry(
    short_name: bytes,
    attributes: int,
    *,
    first_cluster: int,
    size: int,
    mtime: float,
) -> bytes:
    record = bytearray(32)
    record[0:11] = short_name
    record[11] = attributes
    date, time = _fat_date_time(mtime)
    struct.pack_into("<H", record, 14, time)
    struct.pack_into("<H", record, 16, date)
    struct.pack_into("<H", record, 18, date)
    struct.pack_into("<H", record, 22, time)
    struct.pack_into("<H", record, 24, date)
    struct.pack_into("<H", record, 20, (first_cluster >> 16) & 0xFFFF)
    struct.pack_into("<H", record, 26, first_cluster & 0xFFFF)
    struct.pack_into("<I", record, 28, size & 0xFFFFFFFF)
    return bytes(record)


def _build_fat_tree(root: SourceNode) -> _FatNode:
    def convert(source: SourceNode, parent: _FatNode | None) -> _FatNode:
        node = _FatNode(source=source, parent=parent, is_root=parent is None)
        node.children = [convert(child, node) for child in source.children]
        return node

    fat_root = convert(root, None)
    _assign_short_names(fat_root)
    return fat_root


def _count_directory_entries(node: _FatNode) -> int:
    count = 0 if node.is_root else 2
    for child in node.children:
        count += len(child.lfn) // 32 + 1
    return count


def _compute_geometry(
    image_size: int,
    sector_size: int,
    cluster_size: int,
    root_entry_count: int,
) -> _Geometry:
    if sector_size not in (512, 1024, 2048, 4096, 8192, 16384, 32768):
        raise FsPackError(
            "FAT sector size must be one of 512, 1024, 2048, 4096, 8192, 16384, 32768"
        )
    if image_size % sector_size:
        raise FsPackError(
            f"FAT image size ({image_size}) must be a multiple of sector size ({sector_size})"
        )
    if cluster_size % sector_size:
        raise FsPackError(
            f"FAT cluster size ({cluster_size}) must be a multiple of sector size ({sector_size})"
        )
    sectors_per_cluster = cluster_size // sector_size
    if sectors_per_cluster > 128 or sectors_per_cluster & (sectors_per_cluster - 1):
        raise FsPackError("FAT sectors per cluster must be a power of two from 1 to 128")

    total_sectors = image_size // sector_size
    if total_sectors > 0xFFFFFFFF:
        raise FsPackError("FAT image exceeds the 32-bit sector-count limit")
    fat_count = 2

    def layout_for(fat_type: str, reserved_extra: int = 0) -> _Geometry:
        reserved_sectors = (32 if fat_type == "FAT32" else 1) + reserved_extra
        root_dir_sectors = (
            0
            if fat_type == "FAT32"
            else math.ceil(root_entry_count * 32 / sector_size)
        )
        entry_size = {"FAT12": 1.5, "FAT16": 2.0, "FAT32": 4.0}[fat_type]
        fat_size_sectors = 1
        for _ in range(64):
            data_sectors = (
                total_sectors
                - reserved_sectors
                - root_dir_sectors
                - fat_count * fat_size_sectors
            )
            if data_sectors <= 0:
                raise FsPackError("FAT image is too small for the requested layout")
            total_clusters = data_sectors // sectors_per_cluster
            if total_clusters <= 0:
                raise FsPackError("FAT image is too small for one data cluster")
            new_fat_size = max(
                1,
                math.ceil((total_clusters + 2) * entry_size / sector_size),
            )
            if new_fat_size == fat_size_sectors:
                break
            fat_size_sectors = new_fat_size
        else:
            raise FsPackError("could not derive a stable FAT geometry")
        return _Geometry(
            total_sectors=total_sectors,
            sector_size=sector_size,
            sectors_per_cluster=sectors_per_cluster,
            cluster_size=sector_size * sectors_per_cluster,
            reserved_sectors=reserved_sectors,
            fat_count=fat_count,
            fat_size_sectors=fat_size_sectors,
            root_entry_count=root_entry_count,
            root_dir_sectors=root_dir_sectors,
            total_clusters=total_clusters,
            fat_type=fat_type,
        )

    rough_clusters = max(0, (total_sectors - 1) // sectors_per_cluster)
    fat_type = (
        "FAT12"
        if rough_clusters < 4085
        else "FAT16"
        if rough_clusters < 65525
        else "FAT32"
    )
    geometry = layout_for(fat_type)
    total_clusters = geometry.total_clusters

    if fat_type == "FAT12" and total_clusters >= 4085:
        geometry = layout_for("FAT16")
        total_clusters = geometry.total_clusters
    elif fat_type == "FAT16" and total_clusters < 4085:
        geometry = layout_for("FAT12")
        total_clusters = geometry.total_clusters
    elif fat_type == "FAT32" and total_clusters < 65525:
        # FAT layout overhead can move a boundary-sized volume just below the
        # FAT32 minimum. Fall back to FAT16 and pad only the required reserved
        # sectors so the final cluster count stays below the FAT16 maximum.
        reserved_extra = 0
        while True:
            geometry = layout_for("FAT16", reserved_extra)
            total_clusters = geometry.total_clusters
            if 4085 <= total_clusters < 65525:
                break
            if total_clusters < 4085:
                raise FsPackError("cannot select a valid FAT type for this image size")
            reserved_extra += max(
                1,
                math.ceil(
                    (total_clusters - 65524) * sectors_per_cluster / sector_size
                ),
            )
            if reserved_extra > total_sectors // 4:
                raise FsPackError("cannot pad FAT reserved sectors for this image size")

    fat_type = geometry.fat_type

    if fat_type == "FAT12" and total_clusters > _FAT12_MAX_CLUSTERS:
        raise FsPackError("FAT12 cluster count exceeds the format limit")
    if fat_type == "FAT16" and total_clusters > _FAT16_MAX_CLUSTERS:
        raise FsPackError("FAT16 cluster count exceeds the format limit")
    if fat_type == "FAT32" and total_clusters > _FAT32_MAX_CLUSTERS:
        raise FsPackError("FAT32 cluster count exceeds the format limit")

    return geometry


def _allocate_clusters(
    node: _FatNode,
    next_cluster: int,
    used: list[int],
    cluster_size: int,
) -> int:
    if node.is_dir:
        entries = _count_directory_entries(node)
        if node.is_root:
            if entries * 32 > node.entries_size:
                raise FsPackError("FAT root directory has too many entries")
        else:
            node.cluster_count = max(1, math.ceil(entries * 32 / cluster_size))
            node.first_cluster = next_cluster
            used.extend(range(next_cluster, next_cluster + node.cluster_count))
            next_cluster += node.cluster_count
        for child in node.children:
            next_cluster = _allocate_clusters(child, next_cluster, used, cluster_size)
        return next_cluster
    if node.source.kind != "file":
        raise FsPackError(f"internal FAT writer error: unsupported file type {node.source.kind}")
    node.cluster_count = math.ceil(node.source.size / cluster_size) if node.source.size else 0
    if node.cluster_count:
        node.first_cluster = next_cluster
        used.extend(range(next_cluster, next_cluster + node.cluster_count))
        next_cluster += node.cluster_count
    return next_cluster


def _cluster_offset(geometry: _Geometry, cluster: int) -> int:
    sector = geometry.data_start_sector + (cluster - 2) * geometry.sectors_per_cluster
    return sector * geometry.sector_size


def _set_fat_entry(table: bytearray, fat_type: str, index: int, value: int) -> None:
    if fat_type == "FAT12":
        offset = index * 3 // 2
        if index & 1:
            table[offset] = (table[offset] & 0x0F) | ((value << 4) & 0xF0)
            table[offset + 1] = (value >> 4) & 0xFF
        else:
            table[offset] = value & 0xFF
            table[offset + 1] = (table[offset + 1] & 0xF0) | ((value >> 8) & 0x0F)
    elif fat_type == "FAT16":
        struct.pack_into("<H", table, index * 2, value & 0xFFFF)
    else:
        struct.pack_into("<I", table, index * 4, value & 0x0FFFFFFF)


def _tree_nodes(node: _FatNode):
    yield node
    for child in node.children:
        yield from _tree_nodes(child)


def _chain_entries(root: _FatNode) -> dict[int, int]:
    chains: dict[int, int] = {}
    for node in _tree_nodes(root):
        if not node.cluster_count:
            continue
        end = node.first_cluster + node.cluster_count
        for cluster in range(node.first_cluster, end):
            chains[cluster] = cluster + 1 if cluster + 1 < end else 0
    return chains


def _write_fat_table(
    file: BinaryIO,
    geometry: _Geometry,
    chains: dict[int, int],
) -> bytearray:
    table = bytearray(geometry.fat_size_sectors * geometry.sector_size)
    eoc = {"FAT12": 0xFFF, "FAT16": 0xFFFF, "FAT32": 0x0FFFFFFF}[geometry.fat_type]
    reserved = {"FAT12": 0xFF8, "FAT16": 0xFFF8, "FAT32": 0x0FFFFFF8}[geometry.fat_type]
    _set_fat_entry(table, geometry.fat_type, 0, reserved)
    _set_fat_entry(table, geometry.fat_type, 1, eoc)
    for cluster, following in chains.items():
        _set_fat_entry(
            table,
            geometry.fat_type,
            cluster,
            eoc if following == 0 else following,
        )
    for index in range(geometry.fat_count):
        file.seek(
            (geometry.fat_start_sector + index * geometry.fat_size_sectors)
            * geometry.sector_size
        )
        file.write(table)
    return table


def _write_boot_sectors(
    file: BinaryIO,
    geometry: _Geometry,
    *,
    label: str,
    volume_id: int,
    free_clusters: int,
    next_free: int,
) -> None:
    boot = bytearray(geometry.sector_size)
    boot[0:3] = b"\xEB\x3C\x90"
    boot[3:11] = b"MSWIN4.1"
    struct.pack_into("<H", boot, 11, geometry.sector_size)
    boot[13] = geometry.sectors_per_cluster
    struct.pack_into("<H", boot, 14, geometry.reserved_sectors)
    boot[16] = geometry.fat_count
    struct.pack_into(
        "<H",
        boot,
        17,
        0 if geometry.fat_type == "FAT32" else geometry.root_entry_count,
    )
    if geometry.total_sectors < 0x10000 and geometry.fat_type != "FAT32":
        struct.pack_into("<H", boot, 19, geometry.total_sectors)
        struct.pack_into("<I", boot, 32, 0)
    else:
        struct.pack_into("<H", boot, 19, 0)
        struct.pack_into("<I", boot, 32, geometry.total_sectors)
    boot[21] = 0xF8
    struct.pack_into(
        "<H",
        boot,
        22,
        0 if geometry.fat_type == "FAT32" else geometry.fat_size_sectors,
    )
    struct.pack_into("<H", boot, 24, 63)
    struct.pack_into("<H", boot, 26, 255)
    struct.pack_into("<I", boot, 28, 0)
    if geometry.fat_type == "FAT32":
        struct.pack_into("<I", boot, 36, geometry.fat_size_sectors)
        struct.pack_into("<H", boot, 40, 0)
        struct.pack_into("<H", boot, 42, 0)
        struct.pack_into("<I", boot, 44, 2)
        struct.pack_into("<H", boot, 48, 1)
        struct.pack_into("<H", boot, 50, 6)
        struct.pack_into("<H", boot, 64, 0x80)
        boot[66] = 0x29
        struct.pack_into("<I", boot, 67, volume_id)
        boot[71:82] = label.encode("ascii", "replace")[:11].ljust(11, b" ")
        boot[82:90] = b"FAT32   "
    else:
        boot[36] = 0x80
        boot[38] = 0x29
        struct.pack_into("<I", boot, 39, volume_id)
        boot[43:54] = label.encode("ascii", "replace")[:11].ljust(11, b" ")
        boot[54:62] = geometry.fat_type.encode("ascii").ljust(8, b" ")
    boot[510:512] = b"\x55\xAA"
    file.seek(0)
    file.write(boot)

    if geometry.fat_type == "FAT32":
        fsinfo = bytearray(geometry.sector_size)
        struct.pack_into("<I", fsinfo, 0, 0x41615252)
        struct.pack_into("<I", fsinfo, 484, 0x61417272)
        struct.pack_into("<I", fsinfo, 488, free_clusters & 0xFFFFFFFF)
        struct.pack_into("<I", fsinfo, 492, next_free & 0xFFFFFFFF)
        struct.pack_into("<I", fsinfo, 508, 0xAA550000)
        file.seek(geometry.sector_size)
        file.write(fsinfo)
        file.seek(6 * geometry.sector_size)
        file.write(boot)
        file.seek(7 * geometry.sector_size)
        file.write(fsinfo)


def _write_directory(
    file: BinaryIO,
    geometry: _Geometry,
    node: _FatNode,
) -> None:
    records = _directory_records(node, is_root=node.is_root)
    if node.is_root:
        if geometry.fat_type == "FAT32":
            file.seek(_cluster_offset(geometry, node.first_cluster))
        else:
            file.seek(geometry.root_start_sector * geometry.sector_size)
    else:
        file.seek(_cluster_offset(geometry, node.first_cluster))
    expected_size = (
        node.cluster_count * geometry.cluster_size
        if not node.is_root
        else node.entries_size
    )
    if len(records) > expected_size:
        raise FsPackError(f"directory overflow: {node.source.relative_path}")
    file.write(records)


def _write_node_contents(file: BinaryIO, geometry: _Geometry, node: _FatNode) -> None:
    if node.is_dir:
        _write_directory(file, geometry, node)
        for child in node.children:
            _write_node_contents(file, geometry, child)
        return
    with node.source.source.open("rb") as source_file:
        file.seek(_cluster_offset(geometry, node.first_cluster) if node.first_cluster else 0)
        remaining = node.source.size
        while remaining:
            chunk = source_file.read(min(1024 * 1024, remaining))
            if not chunk:
                raise FsPackError(
                    f"source file shrank during packaging: {node.source.source}"
                )
            file.write(chunk)
            remaining -= len(chunk)
        if source_file.read(1):
            raise FsPackError(
                f"source file grew during packaging: {node.source.source}"
            )


def build_fat_image(
    source: Path,
    output: Path,
    *,
    image_size: str | int = "64M",
    sector_size: int = 4096,
    cluster_size: int | None = None,
    volume_label: str = "IMDE",
    force: bool = False,
    follow_symlinks: bool = False,
) -> dict[str, object]:
    """Build a FAT12/FAT16/FAT32 image without mounting it."""

    source = source.expanduser().resolve()
    output = output.expanduser().resolve()
    ensure_output_outside_source(output, source)
    validate_output(output, force=force)
    volume_label = volume_label.strip().upper()
    if len(volume_label) > 11 or any(
        ord(char) < 0x20 or ord(char) > 0x7E for char in volume_label
    ):
        raise FsPackError(
            "FAT volume label must be at most 11 printable ASCII characters"
        )
    require_power_of_two(sector_size, label="FAT sector size")
    total_bytes = parse_size(image_size, label="FAT image size")
    if total_bytes % sector_size:
        raise FsPackError(
            f"FAT image size ({total_bytes}) must be a multiple of sector size ({sector_size})"
        )
    if cluster_size is None:
        cluster_size = max(4096, sector_size)
    require_power_of_two(cluster_size, label="FAT cluster size")

    root = scan_source_tree(
        source,
        follow_symlinks=follow_symlinks,
        allow_symlinks=False,
    )
    stats = tree_stats(root)
    oversized = [
        node.relative_path
        for node in root.walk()
        if node.kind == "file" and node.size > 0xFFFFFFFF
    ]
    if oversized:
        raise FsPackError(
            f"FAT does not support files larger than 4 GiB: {oversized[0]}"
        )
    fat_root = _build_fat_tree(root)
    root_entries_needed = 1 + sum(
        len(child.lfn) // 32 + 1 for child in fat_root.children
    )
    entry_count_granularity = max(1, sector_size // 32)
    root_entry_count = max(
        512,
        math.ceil(root_entries_needed / entry_count_granularity) * entry_count_granularity,
    )
    geometry = _compute_geometry(total_bytes, sector_size, cluster_size, root_entry_count)
    if geometry.fat_type != "FAT32" and root_entry_count > 0xFFFF:
        raise FsPackError("FAT12/16 root directory exceeds 65535 entries")
    fat_root.entries_size = geometry.root_entry_count * 32

    used: list[int] = []
    if geometry.fat_type == "FAT32":
        root_entry_bytes = max(1, root_entries_needed) * 32
        fat_root.cluster_count = max(1, math.ceil(root_entry_bytes / geometry.cluster_size))
        fat_root.first_cluster = 2
        used.extend(range(2, 2 + fat_root.cluster_count))
        next_cluster = 2 + fat_root.cluster_count
    else:
        next_cluster = 2
    next_cluster = _allocate_clusters(fat_root, next_cluster, used, geometry.cluster_size)
    if len(used) > geometry.total_clusters:
        raise FsPackError(
            f"source payload does not fit in a {total_bytes}-byte FAT image "
            f"({len(used)} clusters required, {geometry.total_clusters} available)"
        )

    chains = _chain_entries(fat_root)
    free_clusters = geometry.total_clusters - len(used)
    next_free = next(
        (
            cluster
            for cluster in range(2, geometry.total_clusters + 2)
            if cluster not in chains
        ),
        0xFFFFFFFF,
    )

    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_name(f".{output.name}.tmp-{os.getpid()}")
    if temp.exists():
        temp.unlink()
    try:
        with temp.open("wb") as image_file:
            image_file.truncate(total_bytes)
            _write_boot_sectors(
                image_file,
                geometry,
                label=volume_label,
                volume_id=0x494D4445,
                free_clusters=free_clusters,
                next_free=next_free,
            )
            if volume_label:
                # The volume label is a root-directory entry, not file data.
                label_record = _short_entry(
                    f"{volume_label.upper()[:11]:<11}".encode("ascii", "replace"),
                    _FAT_ATTR_VOLUME_ID,
                    first_cluster=0,
                    size=0,
                    mtime=0,
                )
                if geometry.fat_type == "FAT32":
                    label_offset = _cluster_offset(geometry, fat_root.first_cluster)
                else:
                    label_offset = geometry.root_start_sector * geometry.sector_size
                image_file.seek(label_offset)
                image_file.write(label_record)
                _write_directory_skip_label(image_file, geometry, fat_root)
            else:
                _write_directory(image_file, geometry, fat_root)
            for child in fat_root.children:
                _write_node_contents(image_file, geometry, child)
            _write_fat_table(image_file, geometry, chains)
        os.replace(temp, output)
    except Exception:
        try:
            temp.unlink()
        except FileNotFoundError:
            pass
        raise

    return {
        "type": "fat",
        "source": str(source),
        "output": str(output),
        "imageSize": total_bytes,
        "fatType": geometry.fat_type,
        "sectorSize": sector_size,
        "clusterSize": geometry.cluster_size,
        "totalClusters": geometry.total_clusters,
        "usedClusters": len(used),
        "freeClusters": free_clusters,
        "volumeLabel": volume_label,
        "fileCount": stats.files,
        "directoryCount": stats.directories,
        "symlinkCount": stats.symlinks,
        "payloadBytes": stats.payload_bytes,
    }


def _write_directory_skip_label(file: BinaryIO, geometry: _Geometry, node: _FatNode) -> None:
    records = _directory_records(node, is_root=node.is_root)
    if node.is_root:
        offset = (
            _cluster_offset(geometry, node.first_cluster)
            if geometry.fat_type == "FAT32"
            else geometry.root_start_sector * geometry.sector_size
        )
    else:
        offset = _cluster_offset(geometry, node.first_cluster)
    file.seek(offset + 32)
    file.write(records)


def inspect_fat_image(path: Path) -> dict[str, object]:
    """Read the FAT boot sector and return stable metadata for CLI consumers."""

    if not path.is_file():
        raise FsPackError(f"image does not exist: {path}")
    with path.open("rb") as image_file:
        header = image_file.read(512)
        if len(header) < 512 or header[510:512] != b"\x55\xAA":
            raise FsPackError(f"not a FAT image (missing boot signature): {path}")
        sector_size = struct.unpack_from("<H", header, 11)[0]
        sectors_per_cluster = header[13]
        reserved = struct.unpack_from("<H", header, 14)[0]
        fat_count = header[16]
        root_entries = struct.unpack_from("<H", header, 17)[0]
        total16 = struct.unpack_from("<H", header, 19)[0]
        fat16 = struct.unpack_from("<H", header, 22)[0]
        total32 = struct.unpack_from("<I", header, 32)[0]
        fat32 = struct.unpack_from("<I", header, 36)[0]
        total_sectors = total16 or total32
        fat_size = fat16 or fat32
        if not sector_size or not sectors_per_cluster or not total_sectors or not fat_size:
            raise FsPackError(f"invalid FAT BPB: {path}")
        root_sectors = math.ceil(root_entries * 32 / sector_size)
        data_sectors = total_sectors - reserved - root_sectors - fat_count * fat_size
        clusters = data_sectors // sectors_per_cluster
        fat_type = "FAT12" if clusters < 4085 else "FAT16" if clusters < 65525 else "FAT32"
        label = header[43:54] if fat_type != "FAT32" else header[71:82]
        image_file.seek((reserved + fat_size) * sector_size)
        fat = image_file.read(fat_size * sector_size)
        if len(fat) != fat_size * sector_size:
            raise FsPackError(f"truncated FAT table: {path}")
    image_size = path.stat().st_size
    if image_size < total_sectors * sector_size:
        raise FsPackError(f"truncated FAT image: {path}")
    fat_entry_bytes = 1.5 if fat_type == "FAT12" else 2 if fat_type == "FAT16" else 4
    if math.ceil((clusters + 2) * fat_entry_bytes) > len(fat):
        raise FsPackError(f"FAT table is too small for the declared volume: {path}")

    def entry(cluster: int) -> int:
        if fat_type == "FAT12":
            offset = cluster * 3 // 2
            value = fat[offset] | (fat[offset + 1] << 8)
            return value >> 4 if cluster & 1 else value & 0x0FFF
        if fat_type == "FAT16":
            return struct.unpack_from("<H", fat, cluster * 2)[0]
        return struct.unpack_from("<I", fat, cluster * 4)[0] & 0x0FFFFFFF

    free_clusters = sum(entry(cluster) == 0 for cluster in range(2, clusters + 2))
    return {
        "type": "fat",
        "path": str(path.resolve()),
        "valid": True,
        "imageSize": image_size,
        "fatType": fat_type,
        "sectorSize": sector_size,
        "clusterSize": sector_size * sectors_per_cluster,
        "totalClusters": clusters,
        "freeClusters": free_clusters,
        "volumeLabel": label.decode("ascii", "replace").rstrip(),
    }
