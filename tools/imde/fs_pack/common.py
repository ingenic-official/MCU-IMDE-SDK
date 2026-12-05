"""Shared source-tree and output helpers for filesystem image generation."""

from __future__ import annotations

import os
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterator


class FsPackError(ValueError):
    """A user-facing filesystem packaging error."""

    def __init__(
        self,
        message: str,
        *,
        code: str = "filesystem_pack_error",
    ) -> None:
        super().__init__(message)
        self.code = code


@dataclass
class SourceNode:
    """One source-tree object included in a filesystem image."""

    name: str
    source: Path
    relative_path: str
    kind: str
    mode: int
    uid: int
    gid: int
    mtime: float
    atime: float
    ctime: float
    size: int
    inode_key: tuple[int, int] | None = None
    children: list["SourceNode"] = field(default_factory=list)

    def walk(self) -> Iterator["SourceNode"]:
        yield self
        for child in self.children:
            yield from child.walk()


@dataclass(frozen=True)
class TreeStats:
    files: int
    directories: int
    symlinks: int
    payload_bytes: int
    objects: int


_SIZE_PATTERN = re.compile(r"^\s*(\d+)\s*([kmgt]?i?b?)?\s*$", re.IGNORECASE)
_SIZE_MULTIPLIERS = {
    "": 1,
    "b": 1,
    "k": 1024,
    "kb": 1024,
    "ki": 1024,
    "kib": 1024,
    "m": 1024**2,
    "mb": 1024**2,
    "mi": 1024**2,
    "mib": 1024**2,
    "g": 1024**3,
    "gb": 1024**3,
    "gi": 1024**3,
    "gib": 1024**3,
    "t": 1024**4,
    "tb": 1024**4,
    "ti": 1024**4,
    "tib": 1024**4,
}


def parse_size(value: str | int, *, label: str = "size") -> int:
    """Parse a byte count with optional K/M/G/T and KiB/MiB suffixes."""

    if isinstance(value, int):
        if value <= 0:
            raise FsPackError(f"{label} must be greater than zero")
        return value
    match = _SIZE_PATTERN.match(value)
    if match is None:
        raise FsPackError(
            f"invalid {label} {value!r}; use bytes or a suffix such as 64M, 512MiB"
        )
    number = int(match.group(1))
    multiplier = _SIZE_MULTIPLIERS.get((match.group(2) or "").lower())
    if multiplier is None or number <= 0:
        raise FsPackError(f"invalid {label} {value!r}")
    return number * multiplier


def format_size(value: int) -> str:
    for suffix, unit in (("GiB", 1024**3), ("MiB", 1024**2), ("KiB", 1024)):
        if value >= unit:
            return f"{value / unit:.2f} {suffix}"
    return f"{value} B"


def scan_source_tree(
    source: Path,
    *,
    follow_symlinks: bool = False,
    allow_symlinks: bool = True,
) -> SourceNode:
    """Scan a source directory without depending on host filesystem semantics."""

    source = source.expanduser().resolve()
    if not source.is_dir():
        raise FsPackError(f"source directory does not exist: {source}")

    try:
        root_stat = source.stat()
    except OSError as exc:
        raise FsPackError(f"cannot stat source directory {source}: {exc}") from exc

    root = SourceNode(
        name="",
        source=source,
        relative_path=".",
        kind="directory",
        mode=root_stat.st_mode,
        uid=0,
        gid=0,
        mtime=root_stat.st_mtime,
        atime=root_stat.st_atime,
        ctime=root_stat.st_ctime,
        size=0,
    )
    active_directories: set[Path] = set()
    _scan_children(
        root,
        active_directories,
        follow_symlinks=follow_symlinks,
        allow_symlinks=allow_symlinks,
    )
    return root


def _scan_children(
    parent: SourceNode,
    active_directories: set[Path],
    *,
    follow_symlinks: bool,
    allow_symlinks: bool,
) -> None:
    parent_resolved = parent.source.resolve()
    if parent.kind == "directory":
        if parent_resolved in active_directories:
            raise FsPackError(f"symbolic-link directory cycle detected at {parent_resolved}")
        active_directories.add(parent_resolved)

    try:
        entries = sorted(
            os.scandir(parent.source),
            key=lambda item: (item.name.casefold(), item.name),
        )
    except OSError as exc:
        raise FsPackError(f"cannot read source directory {parent.source}: {exc}") from exc

    try:
        for entry in entries:
            if entry.name in (".", ".."):
                continue
            child_path = Path(entry.path)
            relative_path = (
                entry.name
                if parent.relative_path == "."
                else f"{parent.relative_path}/{entry.name}"
            )
            try:
                stat_result = entry.stat(follow_symlinks=False)
            except OSError as exc:
                raise FsPackError(f"cannot stat source object {child_path}: {exc}") from exc

            kind: str
            source_path = child_path
            if entry.is_symlink():
                if allow_symlinks and not follow_symlinks:
                    kind = "symlink"
                elif not follow_symlinks:
                    raise FsPackError(
                        f"symbolic link is not supported for this image type: {child_path}"
                    )
                else:
                    try:
                        source_path = child_path.resolve(strict=True)
                    except OSError as exc:
                        raise FsPackError(
                            f"cannot resolve symbolic link {child_path}: {exc}"
                        ) from exc
                    if source_path.is_dir():
                        kind = "directory"
                    elif source_path.is_file():
                        kind = "file"
                    else:
                        raise FsPackError(
                            f"symbolic link does not resolve to a regular file or directory: "
                            f"{child_path}"
                        )
                    try:
                        stat_result = source_path.stat()
                    except OSError as exc:
                        raise FsPackError(f"cannot stat {source_path}: {exc}") from exc
            elif entry.is_dir(follow_symlinks=False):
                kind = "directory"
            elif entry.is_file(follow_symlinks=False):
                kind = "file"
            else:
                raise FsPackError(f"unsupported source object type: {child_path}")

            inode_key = None
            if (
                os.name != "nt"
                and kind == "file"
                and getattr(stat_result, "st_nlink", 1) > 1
                and getattr(stat_result, "st_ino", 0)
            ):
                inode_key = (int(stat_result.st_dev), int(stat_result.st_ino))

            node = SourceNode(
                name=entry.name,
                source=source_path,
                relative_path=relative_path,
                kind=kind,
                mode=stat_result.st_mode,
                uid=0,
                gid=0,
                mtime=stat_result.st_mtime,
                atime=stat_result.st_atime,
                ctime=stat_result.st_ctime,
                size=stat_result.st_size if kind == "file" else 0,
                inode_key=inode_key,
            )
            parent.children.append(node)
            if kind == "directory":
                _scan_children(
                    node,
                    active_directories,
                    follow_symlinks=follow_symlinks,
                    allow_symlinks=allow_symlinks,
                )
    finally:
        if parent.kind == "directory":
            active_directories.discard(parent_resolved)


def tree_stats(root: SourceNode) -> TreeStats:
    files = 0
    directories = 0
    symlinks = 0
    payload_bytes = 0
    for node in root.walk():
        if node is root:
            continue
        if node.kind == "file":
            files += 1
            payload_bytes += node.size
        elif node.kind == "directory":
            directories += 1
        elif node.kind == "symlink":
            symlinks += 1
    return TreeStats(
        files=files,
        directories=directories,
        symlinks=symlinks,
        payload_bytes=payload_bytes,
        objects=files + directories + symlinks,
    )


def require_power_of_two(value: int, *, label: str) -> int:
    if value <= 0 or value & (value - 1):
        raise FsPackError(f"{label} must be a positive power of two: {value}")
    return value


def resolve_input_path(project_dir: Path, raw: str) -> Path:
    path = Path(raw).expanduser()
    if not path.is_absolute():
        path = project_dir / path
    return path.resolve()


def resolve_output_path(project_dir: Path, raw: str) -> Path:
    path = Path(raw).expanduser()
    if not path.is_absolute():
        path = project_dir / path
    return path.resolve()


def ensure_output_outside_source(output: Path, source: Path) -> None:
    output_parent = output.parent.resolve()
    source_resolved = source.resolve()
    try:
        output_parent.relative_to(source_resolved)
    except ValueError:
        return
    raise FsPackError(
        f"output must not be inside the source directory: {output} (source: {source_resolved})"
    )


def validate_output(output: Path, *, force: bool) -> None:
    if output.exists() and not force:
        raise FsPackError(f"output already exists: {output}; use --force to overwrite")
    if output.exists() and output.is_dir():
        raise FsPackError(f"output path is a directory: {output}")
