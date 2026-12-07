"""Dependency-free YAFFS2 image writer using in-band tags."""

from __future__ import annotations

import os
import stat as _stat
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import BinaryIO

from fs_pack.common import (
    FsPackError,
    SourceNode,
    ensure_output_outside_source,
    scan_source_tree,
    tree_stats,
    validate_output,
)

_YAFFS_OBJECT_TYPE_FILE = 1
_YAFFS_OBJECT_TYPE_SYMLINK = 2
_YAFFS_OBJECT_TYPE_DIRECTORY = 3
_YAFFS_OBJECT_TYPE_HARDLINK = 4
_YAFFS_OBJECT_TYPE_SPECIAL = 5
_YAFFS_OBJECTID_ROOT = 1
_YAFFS_FIRST_OBJECT_ID = 257
_YAFFS_SEQUENCE_NUMBER = 0x00001000
_YAFFS_OBJECT_HEADER_SIZE = 512
_YAFFS_PACKED_TAGS_SIZE = 16
_YAFFS_EXTRA_HEADER_INFO_FLAG = 0x80000000
_YAFFS_EXTRA_OBJECT_TYPE_SHIFT = 28
_YAFFS_EXTRA_OBJECT_TYPE_MASK = 0xF0000000
_YAFFS_MAX_NAME = 255
_YAFFS_MAX_ALIAS = 159


@dataclass
class _YaffsNode:
    source: SourceNode
    parent: "_YaffsNode | None"
    object_id: int = 0
    object_type: int = 0
    hardlink_to: int | None = None
    alias: str | None = None
    children: list["_YaffsNode"] | None = None


def _object_type(node: _YaffsNode) -> int:
    if node.hardlink_to is not None:
        return _YAFFS_OBJECT_TYPE_HARDLINK
    if node.source.kind == "file":
        return _YAFFS_OBJECT_TYPE_FILE
    if node.source.kind == "directory":
        return _YAFFS_OBJECT_TYPE_DIRECTORY
    if node.source.kind == "symlink":
        return _YAFFS_OBJECT_TYPE_SYMLINK
    return _YAFFS_OBJECT_TYPE_SPECIAL


def _build_tree(root: SourceNode) -> tuple[_YaffsNode, int]:
    inode_map: dict[tuple[int, int], int] = {}
    next_object_id = _YAFFS_FIRST_OBJECT_ID

    def convert(source: SourceNode, parent: _YaffsNode | None) -> _YaffsNode:
        nonlocal next_object_id
        node = _YaffsNode(source=source, parent=parent)
        if source.kind == "directory":
            node.children = []
        else:
            node.children = None
        if parent is None:
            node.object_id = _YAFFS_OBJECTID_ROOT
            node.object_type = _YAFFS_OBJECT_TYPE_DIRECTORY
            node.children = [convert(child, node) for child in source.children]
            return node
        if source.kind == "file" and source.inode_key is not None:
            existing = inode_map.get(source.inode_key)
            if existing is not None:
                node.hardlink_to = existing
        if source.kind == "symlink":
            try:
                node.alias = os.readlink(source.source)
            except OSError as exc:
                raise FsPackError(f"cannot read symbolic link {source.source}: {exc}") from exc
            if len(node.alias.encode("utf-8")) > _YAFFS_MAX_ALIAS:
                raise FsPackError(
                    f"YAFFS2 symbolic-link target exceeds {_YAFFS_MAX_ALIAS} bytes: "
                    f"{source.source}"
                )
        node.object_id = next_object_id
        next_object_id += 1
        node.object_type = _object_type(node)
        if (
            source.kind == "file"
            and source.inode_key is not None
            and node.hardlink_to is None
        ):
            inode_map[source.inode_key] = node.object_id
        if node.children is not None:
            node.children = [
                convert(child, node)
                for child in source.children
            ]
        return node

    root_node = convert(root, None)
    return root_node, next_object_id - _YAFFS_FIRST_OBJECT_ID


def _pack_name(value: str, maximum: int, *, label: str) -> bytes:
    encoded = value.encode("utf-8")
    if len(encoded) > maximum:
        raise FsPackError(f"YAFFS2 {label} exceeds {maximum} bytes: {value!r}")
    return encoded


def _object_header(node: _YaffsNode, parent_id: int) -> bytes:
    header = bytearray(b"\xFF" * _YAFFS_OBJECT_HEADER_SIZE)
    object_type = (
        _YAFFS_OBJECT_TYPE_SPECIAL
        if node.object_type > _YAFFS_OBJECT_TYPE_SPECIAL
        else node.object_type
    )
    struct.pack_into("<I", header, 0, object_type)
    struct.pack_into("<i", header, 4, parent_id)
    name = _pack_name(node.source.name, _YAFFS_MAX_NAME, label="object name")
    header[10:265] = b"\x00" * 255
    header[10 : 10 + len(name)] = name
    if node.hardlink_to is not None:
        struct.pack_into("<i", header, 296, node.hardlink_to)
        return bytes(header)
    mode = int(node.source.mode)
    if node.object_type == _YAFFS_OBJECT_TYPE_DIRECTORY:
        mode = _stat.S_IFDIR | (mode & 0o7777)
    elif node.object_type in (_YAFFS_OBJECT_TYPE_FILE, _YAFFS_OBJECT_TYPE_HARDLINK):
        mode = _stat.S_IFREG | (mode & 0o7777)
    elif node.object_type == _YAFFS_OBJECT_TYPE_SYMLINK:
        mode = _stat.S_IFLNK | (mode & 0o7777)
    timestamp = max(0, min(0xFFFFFFFF, int(node.source.mtime)))
    access_timestamp = max(0, min(0xFFFFFFFF, int(node.source.atime)))
    change_timestamp = max(0, min(0xFFFFFFFF, int(node.source.ctime)))
    struct.pack_into("<I", header, 268, mode & 0xFFFFFFFF)
    struct.pack_into("<I", header, 272, node.source.uid)
    struct.pack_into("<I", header, 276, node.source.gid)
    struct.pack_into("<I", header, 280, access_timestamp)
    struct.pack_into("<I", header, 284, timestamp)
    struct.pack_into("<I", header, 288, change_timestamp)
    struct.pack_into("<I", header, 460, 0)

    if node.object_type == _YAFFS_OBJECT_TYPE_FILE:
        struct.pack_into("<I", header, 292, node.source.size & 0xFFFFFFFF)
        struct.pack_into("<I", header, 496, 0xFFFFFFFF)
    elif node.object_type == _YAFFS_OBJECT_TYPE_SYMLINK:
        alias = _pack_name(node.alias or "", _YAFFS_MAX_ALIAS, label="symbolic-link target")
        header[300:460] = b"\x00" * 160
        header[300 : 300 + len(alias)] = alias
    return bytes(header)


def _pack_tags(
    *,
    object_id: int,
    chunk_id: int,
    n_bytes: int,
    object_type: int,
    parent_id: int,
    hardlink_to: int | None,
) -> bytes:
    sequence = _YAFFS_SEQUENCE_NUMBER
    packed_chunk_id = chunk_id
    packed_object_id = object_id
    packed_n_bytes = n_bytes
    if chunk_id == 0:
        packed_chunk_id = _YAFFS_EXTRA_HEADER_INFO_FLAG | (parent_id & 0x0FFFFFFF)
        packed_object_id &= ~_YAFFS_EXTRA_OBJECT_TYPE_MASK
        packed_object_id |= (object_type & 0x0F) << _YAFFS_EXTRA_OBJECT_TYPE_SHIFT
        if object_type == _YAFFS_OBJECT_TYPE_HARDLINK:
            packed_n_bytes = hardlink_to or 0
    return struct.pack(
        "<IIII",
        sequence & 0xFFFFFFFF,
        packed_object_id & 0xFFFFFFFF,
        packed_chunk_id & 0xFFFFFFFF,
        packed_n_bytes & 0xFFFFFFFF,
    )


def _write_page(
    file: BinaryIO,
    payload: bytes,
    *,
    page_size: int,
    object_id: int,
    chunk_id: int,
    n_bytes: int,
    object_type: int,
    parent_id: int,
    hardlink_to: int | None = None,
) -> None:
    data_capacity = page_size - _YAFFS_PACKED_TAGS_SIZE
    if len(payload) > data_capacity:
        raise FsPackError("internal YAFFS2 writer error: page payload exceeds in-band capacity")
    page = bytearray(b"\xFF" * page_size)
    page[: len(payload)] = payload
    page[data_capacity:] = _pack_tags(
        object_id=object_id,
        chunk_id=chunk_id,
        n_bytes=n_bytes,
        object_type=object_type,
        parent_id=parent_id,
        hardlink_to=hardlink_to,
    )
    file.write(page)


def _write_node(
    file: BinaryIO,
    node: _YaffsNode,
    *,
    page_size: int,
    parent_id: int,
) -> tuple[int, int]:
    data_capacity = page_size - _YAFFS_PACKED_TAGS_SIZE
    header = _object_header(node, parent_id)
    _write_page(
        file,
        header,
        page_size=page_size,
        object_id=node.object_id,
        chunk_id=0,
        n_bytes=0,
        object_type=node.object_type,
        parent_id=parent_id,
        hardlink_to=node.hardlink_to,
    )
    pages = 1
    objects = 1
    if node.object_type == _YAFFS_OBJECT_TYPE_FILE:
        try:
            with node.source.source.open("rb") as source_file:
                chunk_id = 0
                total_bytes = 0
                while True:
                    data = source_file.read(data_capacity)
                    if not data:
                        break
                    total_bytes += len(data)
                    if total_bytes > node.source.size:
                        raise FsPackError(
                            f"source file grew during packaging: {node.source.source}"
                        )
                    chunk_id += 1
                    _write_page(
                        file,
                        data,
                        page_size=page_size,
                        object_id=node.object_id,
                        chunk_id=chunk_id,
                        n_bytes=len(data),
                        object_type=node.object_type,
                        parent_id=parent_id,
                        hardlink_to=None,
                    )
                    pages += 1
                if total_bytes != node.source.size:
                    raise FsPackError(
                        f"source file shrank during packaging: {node.source.source}"
                    )
        except OSError as exc:
            raise FsPackError(
                f"cannot read file for YAFFS2 image: {node.source.source}: {exc}"
            ) from exc
    if node.children:
        for child in node.children:
            child_pages, child_objects = _write_node(
                file,
                child,
                page_size=page_size,
                parent_id=node.object_id,
            )
            pages += child_pages
            objects += child_objects
    return pages, objects


def build_yaffs2_image(
    source: Path,
    output: Path,
    *,
    page_size: int = 2048,
    force: bool = False,
) -> dict[str, object]:
    """Build a YAFFS2 image with in-band tags, matching the legacy mkyaffs2 layout."""

    if page_size not in (2048, 4096, 8192, 16384):
        raise FsPackError("YAFFS2 page size must be 2048, 4096, 8192, or 16384 bytes")
    source = source.expanduser().resolve()
    output = output.expanduser().resolve()
    ensure_output_outside_source(output, source)
    validate_output(output, force=force)
    root = scan_source_tree(source, follow_symlinks=False, allow_symlinks=True)
    stats = tree_stats(root)
    root_node, object_count = _build_tree(root)

    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_name(f".{output.name}.tmp-{os.getpid()}")
    if temp.exists():
        temp.unlink()
    pages = 0
    objects_written = 0
    try:
        with temp.open("wb") as image_file:
            for child in root_node.children or []:
                child_pages, child_objects = _write_node(
                    image_file,
                    child,
                    page_size=page_size,
                    parent_id=_YAFFS_OBJECTID_ROOT,
                )
                pages += child_pages
                objects_written += child_objects
        os.replace(temp, output)
    except Exception:
        try:
            temp.unlink()
        except FileNotFoundError:
            pass
        raise

    return {
        "type": "yaffs2",
        "source": str(source),
        "output": str(output),
        "imageSize": output.stat().st_size,
        "pageSize": page_size,
        "dataBytesPerPage": page_size - _YAFFS_PACKED_TAGS_SIZE,
        "inbandTags": True,
        "fileCount": stats.files,
        "directoryCount": stats.directories,
        "symlinkCount": stats.symlinks,
        "payloadBytes": stats.payload_bytes,
        "objects": object_count,
        "imageObjects": objects_written,
        "pages": pages,
    }


def inspect_yaffs2_image(path: Path, *, page_size: int | None = None) -> dict[str, object]:
    """Validate the in-band tag layout and summarize a YAFFS2 image."""

    if not path.is_file():
        raise FsPackError(f"image does not exist: {path}")
    image_size = path.stat().st_size
    candidates = [page_size] if page_size else [2048, 4096, 8192, 16384]
    last_error = "no recognized YAFFS2 page layout"
    for candidate in candidates:
        if candidate is None or image_size % candidate:
            continue
        pages = image_size // candidate
        if pages == 0:
            return {
                "type": "yaffs2",
                "path": str(path.resolve()),
                "valid": True,
                "imageSize": 0,
                "pageSize": candidate,
                "dataBytesPerPage": candidate - _YAFFS_PACKED_TAGS_SIZE,
                "inbandTags": True,
                "pages": 0,
                "objects": 0,
                "dataChunks": 0,
            }
        object_ids: set[int] = set()
        data_chunks = 0
        valid_pages = 0
        with path.open("rb") as image_file:
            for index in range(pages):
                image_file.seek(index * candidate + candidate - _YAFFS_PACKED_TAGS_SIZE)
                raw = image_file.read(_YAFFS_PACKED_TAGS_SIZE)
                sequence, packed_object_id, chunk_id, _n_bytes = struct.unpack("<IIII", raw)
                if sequence != _YAFFS_SEQUENCE_NUMBER:
                    last_error = f"invalid YAFFS2 sequence number at page {index}"
                    break
                object_id = packed_object_id & ~_YAFFS_EXTRA_OBJECT_TYPE_MASK
                if not object_id:
                    last_error = f"invalid YAFFS2 object id at page {index}"
                    break
                object_ids.add(object_id)
                if not (chunk_id & _YAFFS_EXTRA_HEADER_INFO_FLAG):
                    data_chunks += 1
                valid_pages += 1
        if valid_pages == pages:
            return {
                "type": "yaffs2",
                "path": str(path.resolve()),
                "valid": True,
                "imageSize": image_size,
                "pageSize": candidate,
                "dataBytesPerPage": candidate - _YAFFS_PACKED_TAGS_SIZE,
                "inbandTags": True,
                "pages": pages,
                "objects": len(object_ids),
                "dataChunks": data_chunks,
            }
    raise FsPackError(f"not a recognized in-band-tags YAFFS2 image: {path} ({last_error})")
