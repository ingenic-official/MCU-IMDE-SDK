"""BSP discovery shared by IMDE commands and completion providers."""

from __future__ import annotations

from collections.abc import Iterable
from pathlib import Path
import re

__all__ = ["DEFAULT_BSP_ROOTS", "get_bsp_roots", "iter_bsp_paths", "bsp_source_map", "bsp_source_tokens"]


# Keep the project-owned template and test-owned board implementations separate.
DEFAULT_BSP_ROOTS = ("code/bsp",)


def _natural_key(path: Path | str) -> tuple[object, ...]:
    return tuple(
        int(part) if part.isdigit() else part.casefold()
        for token in Path(path).parts
        for part in re.split(r"(\d+)", token)
        if part
    )


def get_bsp_roots(sdk_root: Path, roots: Iterable[Path | str] | None = None) -> list[Path]:
    resolved: list[Path] = []
    seen: set[Path] = set()
    for raw in roots if roots is not None else DEFAULT_BSP_ROOTS:
        path = Path(raw)
        if not path.is_absolute():
            path = sdk_root / path
        path = path.resolve()
        if path not in seen:
            seen.add(path)
            resolved.append(path)
    return resolved


def iter_bsp_paths(sdk_root: Path, roots: Iterable[Path | str] | None = None) -> list[Path]:
    """Return concrete BSP directories from all configured roots.

    A directory is considered a BSP when it contains both its Kconfig and
    CMake description. Template directories are excluded from the result.
    """
    result: set[Path] = set()
    for root in get_bsp_roots(sdk_root, roots):
        if not root.is_dir():
            continue
        for cmake in root.rglob("CMakeLists.txt"):
            directory = cmake.parent
            if directory.name == "example" or not (directory / "Kconfig").is_file():
                continue
            if any(directory.glob("board_*.c")) or any(directory.glob("include/board_*.h")):
                result.add(directory)
    return sorted(result, key=_natural_key)


def bsp_source_map(sdk_root: Path, roots: Iterable[Path | str] | None = None) -> dict[str, Path]:
    """Map ``proj`` and ``test`` source names to their BSP roots."""
    result: dict[str, Path] = {}
    for root in get_bsp_roots(sdk_root, roots):
        if root.is_dir():
            try:
                relative_parts = root.relative_to(sdk_root.resolve()).parts
            except ValueError:
                relative_parts = ()
            source = "test" if relative_parts[:1] == ("test",) else "proj"
            result.setdefault(source, root)
    return result


def bsp_source_tokens(sdk_root: Path, source: str, roots: Iterable[Path | str] | None = None) -> list[str]:
    root = bsp_source_map(sdk_root, roots).get(source)
    if root is None:
        return []
    return sorted(
        [
            path.relative_to(root).as_posix()
            for path in iter_bsp_paths(sdk_root, roots)
            if root in path.parents
        ],
        key=_natural_key,
    )
