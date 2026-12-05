"""Shared defconfig discovery and resolution helpers."""

from __future__ import annotations

import re
from collections.abc import Iterable
from pathlib import Path

from kconfig_parser import _config_key as _config_key
from kconfig_parser import (
    kconfig_effective_config_values as kconfig_effective_config_values,
)
from kconfig_parser import semantic_config_values as semantic_config_values

__all__ = [
    "_config_key",
    "defconfig_source_map",
    "defconfig_source_groups",
    "defconfig_group_tokens",
    "defconfig_source_tokens",
    "defconfig_token_map",
    "get_defconfig_identity",
    "get_defconfig_roots",
    "get_defconfig_relpath",
    "get_defconfig_root",
    "iter_defconfig_paths",
    "kconfig_effective_config_values",
    "resolve_defconfig_path",
    "resolve_defconfig_group_selection",
    "resolve_defconfig_selection",
    "semantic_config_values",
]


DEFAULT_DEFCONFIG_ROOTS = ("config", "code/middleware")
_SOC_SYMBOL_PATTERN = re.compile(r"^CONFIG_SOC_SERIES_([A-Za-z0-9_]+)=(?:y|m)$")
_BOARD_SYMBOL_PATTERN = re.compile(r"^CONFIG_BOARD_([A-Za-z0-9_]+)=(?:y|m)$")


def get_defconfig_root(sdk_root: Path) -> Path:
    return sdk_root / "config"


def get_defconfig_roots(
    sdk_root: Path,
    roots: Iterable[Path | str] | None = None,
) -> list[Path]:
    configured = roots if roots is not None else DEFAULT_DEFCONFIG_ROOTS
    resolved: list[Path] = []
    seen: set[Path] = set()
    for root in configured:
        candidate = Path(root)
        if not candidate.is_absolute():
            candidate = sdk_root / candidate
        candidate = candidate.resolve()
        if candidate in seen:
            continue
        seen.add(candidate)
        resolved.append(candidate)
    return resolved


def iter_defconfig_paths(
    sdk_root: Path,
    roots: Iterable[Path | str] | None = None,
) -> list[Path]:
    paths: set[Path] = set()
    for defconfig_root in get_defconfig_roots(sdk_root, roots):
        if defconfig_root.is_dir():
            paths.update(path for path in defconfig_root.rglob("*_defconfig") if path.is_file())
    return sorted(paths, key=lambda path: path.as_posix().casefold())


def get_defconfig_relpath(sdk_root: Path, defconfig_path: Path) -> str:
    return defconfig_path.resolve().relative_to(sdk_root.resolve()).as_posix()


def get_defconfig_identity(defconfig_path: Path) -> tuple[str, str]:
    microchip = ""
    board = ""
    try:
        lines = defconfig_path.read_text(encoding="utf-8").splitlines()
    except OSError:
        return microchip, board

    for raw_line in lines:
        line = raw_line.strip()
        if not microchip:
            soc_match = _SOC_SYMBOL_PATTERN.match(line)
            if soc_match:
                microchip = soc_match.group(1).lower()
        if not board:
            board_match = _BOARD_SYMBOL_PATTERN.match(line)
            if board_match:
                board = board_match.group(1).lower()
        if microchip and board:
            break
    return microchip, board


def _defconfig_root_for_path(
    sdk_root: Path,
    defconfig_path: Path,
    roots: Iterable[Path | str] | None = None,
) -> Path:
    resolved_path = defconfig_path.resolve()
    matching_roots = [
        root for root in get_defconfig_roots(sdk_root, roots)
        if resolved_path == root or root in resolved_path.parents
    ]
    if not matching_roots:
        raise ValueError(f"Defconfig is outside configured roots: {defconfig_path}")
    return max(matching_roots, key=lambda root: len(root.parts))


def defconfig_source_map(
    sdk_root: Path,
    roots: Iterable[Path | str] | None = None,
) -> dict[str, Path]:
    """Return the two-level source names used by ``use-defconfig``.

    Directories below ``config/`` are chip-family sources. Other configured
    roots use their directory name, such as ``test`` or ``middleware``.
    Nested roots ending in ``config`` keep their full path, for example
    ``app/config``, to avoid ambiguity with the project ``config/`` root.
    """
    project_root = sdk_root.resolve()
    result: dict[str, Path] = {}
    for root in get_defconfig_roots(project_root, roots):
        if not root.is_dir():
            continue
        root_name = root.relative_to(project_root).as_posix()
        if root_name == "config":
            for family in sorted(root.iterdir(), key=lambda path: path.name.casefold()):
                if family.is_dir() and family.name not in result:
                    result[family.name] = family
            continue
        source = root_name if root.name == "config" else root.name
        if source not in result:
            result[source] = root
    return result


def _defconfig_source_root(
    sdk_root: Path,
    source: str,
    roots: Iterable[Path | str] | None = None,
) -> Path | None:
    source_map = defconfig_source_map(sdk_root, roots)
    source_root = source_map.get(source)
    if source_root is None and source == "config":
        # Backward compatibility for the old name exposed by app/config.
        source_root = source_map.get("app/config")
    return source_root


def defconfig_source_tokens(
    sdk_root: Path,
    source: str,
    roots: Iterable[Path | str] | None = None,
) -> list[str]:
    """Return config tokens relative to one two-level source."""
    source_root = _defconfig_source_root(sdk_root, source, roots)
    if source_root is None:
        return []
    paths = sorted(
        (path for path in source_root.rglob("*_defconfig") if path.is_file()),
        key=lambda path: path.as_posix().casefold(),
    )
    relative = [path.relative_to(source_root).as_posix() for path in paths]
    is_chip_source = source_root.parent.name == "config"
    if not is_chip_source:
        return relative

    basename_counts: dict[str, int] = {}
    for token in relative:
        basename_counts[Path(token).name] = basename_counts.get(Path(token).name, 0) + 1
    return [
        Path(token).name if basename_counts[Path(token).name] == 1 else token
        for token in relative
    ]


def defconfig_source_groups(
    sdk_root: Path,
    source: str,
    roots: Iterable[Path | str] | None = None,
) -> list[str]:
    """Return first-level directories containing configs within a source."""
    source_root = _defconfig_source_root(sdk_root, source, roots)
    if source_root is None:
        return []
    paths = [path for path in source_root.rglob("*_defconfig") if path.is_file()]
    if source == "test":
        groups = {
            microchip
            for path in paths
            for microchip, _board in [get_defconfig_identity(path)]
            if microchip
        }
    else:
        groups = {
            path.relative_to(source_root).parts[0]
            for path in paths
            if len(path.relative_to(source_root).parts) > 1
        }
    return sorted(groups, key=str.casefold)


def defconfig_group_tokens(
    sdk_root: Path,
    source: str,
    group: str,
    roots: Iterable[Path | str] | None = None,
) -> list[str]:
    """Return config paths relative to one source group."""
    source_root = _defconfig_source_root(sdk_root, source, roots)
    raw_group = Path(group)
    if source_root is None or raw_group.is_absolute() or ".." in raw_group.parts:
        return []
    if source == "test":
        tokens: list[str] = []
        for path in source_root.rglob("*_defconfig"):
            if not path.is_file() or get_defconfig_identity(path)[0] != group:
                continue
            relative = path.relative_to(source_root)
            if len(relative.parts) > 1 and relative.parts[0].casefold() == group.casefold():
                relative = Path(*relative.parts[1:])
            tokens.append(relative.as_posix())
        return sorted(tokens, key=str.casefold)

    group_root = (source_root / raw_group).resolve()
    if not group_root.is_dir() or source_root not in group_root.parents:
        return []
    return sorted(
        (
            path.relative_to(group_root).as_posix()
            for path in group_root.rglob("*_defconfig")
            if path.is_file()
        ),
        key=str.casefold,
    )


def defconfig_token_map(
    sdk_root: Path,
    roots: Iterable[Path | str] | None = None,
) -> list[dict[str, str | Path]]:
    paths = iter_defconfig_paths(sdk_root, roots)
    basename_counts: dict[str, int] = {}
    for path in paths:
        basename_counts[path.name] = basename_counts.get(path.name, 0) + 1

    items: list[dict[str, str | Path]] = []
    for path in paths:
        rel = get_defconfig_relpath(sdk_root, path)
        root = _defconfig_root_for_path(sdk_root, path, roots)
        root_relative = path.resolve().relative_to(root).as_posix()
        root_name = root.relative_to(sdk_root.resolve()).as_posix()
        root_parts = root_relative.split("/")
        microchip, board = get_defconfig_identity(path)
        basename = path.name
        token = basename if basename_counts[basename] == 1 else rel
        items.append(
            {
                "path": path,
                "relative": rel,
                "root": root_name,
                "rootRelative": root_relative,
                "family": root_parts[0] if len(root_parts) > 1 else "",
                "microchip": microchip,
                "board": board,
                "basename": basename,
                "token": token,
            }
        )
    return items


def resolve_defconfig_path(
    sdk_root: Path,
    defconfig: str,
    roots: Iterable[Path | str] | None = None,
) -> Path:
    raw_path = Path(defconfig)

    if raw_path.is_absolute():
        if raw_path.is_file():
            return raw_path.resolve()
        raise FileNotFoundError(f"Defconfig not found: {raw_path}")

    candidates: list[Path] = []
    if "/" in defconfig or "\\" in defconfig:
        candidates.append(sdk_root / raw_path)
        candidates.extend(root / raw_path for root in get_defconfig_roots(sdk_root, roots))
        matching = list(dict.fromkeys(candidate.resolve() for candidate in candidates if candidate.is_file()))
        if len(matching) > 1:
            rels = ", ".join(get_defconfig_relpath(sdk_root, path) for path in matching)
            raise ValueError(f"Ambiguous defconfig `{defconfig}`. Use one of: {rels}")
        if matching:
            return matching[0]
        raise FileNotFoundError(f"Defconfig not found: {defconfig}")

    items = defconfig_token_map(sdk_root, roots)
    matched = [Path(item["path"]) for item in items if item["basename"] == defconfig]
    if len(matched) > 1:
        rels = ", ".join(get_defconfig_relpath(sdk_root, path) for path in matched)
        raise ValueError(f"Ambiguous defconfig `{defconfig}`. Use one of: {rels}")
    if len(matched) == 1:
        return matched[0].resolve()

    matching = [
        (root / raw_path).resolve()
        for root in get_defconfig_roots(sdk_root, roots)
        if (root / raw_path).is_file()
    ]
    if len(matching) > 1:
        rels = ", ".join(get_defconfig_relpath(sdk_root, path) for path in matching)
        raise ValueError(f"Ambiguous defconfig `{defconfig}`. Use one of: {rels}")
    if matching:
        return matching[0]
    raise FileNotFoundError(f"Defconfig not found: {defconfig}")


def resolve_defconfig_selection(
    sdk_root: Path,
    source: str,
    defconfig: str,
    roots: Iterable[Path | str] | None = None,
) -> Path:
    """Resolve ``use-defconfig <source> <defconfig>`` within one source."""
    source_root = _defconfig_source_root(sdk_root, source, roots)
    if source_root is None:
        available = ", ".join(sorted(defconfig_source_map(sdk_root, roots)))
        suffix = f" Available sources: {available}" if available else ""
        raise FileNotFoundError(f"Defconfig source not found: {source}.{suffix}")

    raw_path = Path(defconfig)
    if raw_path.is_absolute() or any(part == ".." for part in raw_path.parts):
        raise ValueError(f"Defconfig must be relative to source `{source}`: {defconfig}")

    direct = (source_root / raw_path).resolve()
    if direct.is_file() and direct.parent == source_root:
        return direct
    if direct.is_file() and source_root in direct.parents:
        return direct

    matches = [
        path.resolve()
        for path in source_root.rglob("*_defconfig")
        if path.is_file() and path.name == defconfig
    ]
    if len(matches) > 1:
        rels = ", ".join(path.relative_to(source_root).as_posix() for path in matches)
        raise ValueError(f"Ambiguous defconfig `{defconfig}` in source `{source}`. Use one of: {rels}")
    if matches:
        return matches[0]
    raise FileNotFoundError(f"Defconfig not found in source `{source}`: {defconfig}")


def resolve_defconfig_group_selection(
    sdk_root: Path,
    source: str,
    group: str,
    defconfig: str,
    roots: Iterable[Path | str] | None = None,
) -> Path:
    """Resolve a config token within one source group."""
    source_root = _defconfig_source_root(sdk_root, source, roots)
    if source_root is None:
        raise FileNotFoundError(f"Defconfig source not found: {source}")

    tokens = defconfig_group_tokens(sdk_root, source, group, roots)
    matches: list[Path] = []
    for path in source_root.rglob("*_defconfig"):
        if not path.is_file():
            continue
        relative = path.relative_to(source_root)
        token = relative.as_posix()
        if source == "test":
            if get_defconfig_identity(path)[0] != group:
                continue
            if len(relative.parts) > 1 and relative.parts[0].casefold() == group.casefold():
                token = Path(*relative.parts[1:]).as_posix()
        if token == defconfig and token in tokens:
            matches.append(path.resolve())

    if len(matches) > 1:
        rels = ", ".join(path.relative_to(source_root).as_posix() for path in matches)
        raise ValueError(
            f"Ambiguous defconfig `{defconfig}` in `{source} {group}`. Use one of: {rels}"
        )
    if matches:
        return matches[0]
    raise FileNotFoundError(f"Defconfig not found in `{source} {group}`: {defconfig}")
