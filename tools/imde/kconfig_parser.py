"""Kconfig symbol extraction using kconfiglib."""

from __future__ import annotations

import ast
import contextlib
import os
from collections.abc import Iterator, Mapping
from pathlib import Path
from typing import Any


def _require_kconfiglib() -> Any:
    try:
        import kconfiglib

        return kconfiglib
    except ImportError as exc:
        raise ImportError(
            "kconfiglib is required for Kconfig symbol extraction. "
            "Install it with: pip install kconfiglib"
        ) from exc


def _type_name(sym_type: int, kconfiglib: Any) -> str | None:
    mapping = {
        kconfiglib.BOOL: "bool",
        kconfiglib.TRISTATE: "tristate",
        kconfiglib.STRING: "string",
        kconfiglib.INT: "int",
        kconfiglib.HEX: "hex",
    }
    return mapping.get(sym_type)


def _expr_str(expr: Any, kconfiglib: Any) -> str:
    if expr is None:
        return ""
    return kconfiglib.expr_str(expr)


def _semantic_config_value(entry: object, kind_override: str | None = None) -> str:
    value = getattr(entry, "value", entry)
    kind = (kind_override or str(getattr(entry, "kind", ""))).lower()

    if kind == "bool":
        if isinstance(value, str):
            return "n" if value.strip().lower() in {"n", "no", "false", "0"} else "y"
        return "y" if bool(value) else "n"

    normalized = str(value).strip()
    if len(normalized) >= 2 and normalized[0] == '"' and normalized[-1] == '"':
        try:
            normalized = str(ast.literal_eval(normalized))
        except (SyntaxError, ValueError):
            normalized = normalized[1:-1]

    if normalized in {"y", "n"}:
        return normalized.lower()

    if kind == "string":
        return normalized

    if kind == "hex" or normalized.lower().startswith("0x"):
        try:
            return str(int(normalized, 16))
        except ValueError:
            return normalized.lower()

    try:
        return str(int(normalized, 10))
    except ValueError:
        return normalized


def semantic_config_values(config_map: Mapping[str, Any]) -> dict[str, str]:
    """Return CONFIG_* keys mapped to normalized Kconfig symbol values."""
    return {
        key: _semantic_config_value(value)
        for key, value in config_map.items()
        if key.startswith("CONFIG_")
    }


def _config_key(name: str) -> str:
    return name if name.startswith("CONFIG_") else f"CONFIG_{name}"


@contextlib.contextmanager
def _kconfig_env(project_dir: Path) -> Iterator[None]:
    """Temporarily set srctree and cwd for kconfiglib parsing."""
    old_srctree = os.environ.get("srctree")  # noqa: SIM112
    old_cwd = Path.cwd()
    os.environ["srctree"] = str(project_dir)  # noqa: SIM112
    os.chdir(project_dir)
    try:
        yield
    finally:
        os.chdir(old_cwd)
        if old_srctree is None:
            os.environ.pop("srctree", None)
        else:
            os.environ["srctree"] = old_srctree  # noqa: SIM112


def load_kconfig(project_dir: Path, config_path: Path, kconfig_path: Path | None = None) -> Any:
    """Load a config through kconfiglib with the project Kconfig environment."""
    kconfiglib = _require_kconfiglib()

    with _kconfig_env(project_dir):
        kconf = kconfiglib.Kconfig(str(kconfig_path or project_dir / "Kconfig"), warn=False)
        kconf.load_config(str(config_path), replace=True)

    return kconf


def write_min_config(kconf: Any, output_path: Path) -> None:
    """Write the full resolved config as defconfig (not minimal — preserves all choices)."""
    kconf.write_config(str(output_path), save_old=False)


def parse_kconfig_symbols(project_dir: Path, kconfig_path: Path | None = None) -> list[dict[str, Any]]:
    """Parse Kconfig symbols and return metadata compatible with the legacy schema."""
    kconfiglib = _require_kconfiglib()

    entry_path = kconfig_path or project_dir / "Kconfig"
    if not entry_path.is_file():
        return []

    with _kconfig_env(project_dir):
        kconf = kconfiglib.Kconfig(str(entry_path), warn=False)

    symbols: list[dict[str, Any]] = []

    for name, sym in kconf.syms.items():
        # Skip unnamed symbols and some internal symbols
        if not name or name.startswith("_"):
            continue

        config_name = name if name.startswith("CONFIG_") else f"CONFIG_{name}"

        # Use the first defined node for metadata
        node = sym.nodes[0] if sym.nodes else None
        if node is None:
            continue

        try:
            rel_file = Path(node.filename).resolve().relative_to(project_dir.resolve()).as_posix()
        except ValueError:
            rel_file = str(node.filename)

        # Prompt
        prompt = None
        if node.prompt:
            prompt = node.prompt[0]

        # Defaults
        defaults: list[str] = []
        for val, _cond in node.defaults:
            defaults.append(str(val))

        # Ranges
        ranges: list[str] = []
        for low, high, _cond in node.ranges:
            ranges.append(f"{low} {high}")

        # Depends on
        depends_on: list[str] = []
        dep_str = _expr_str(node.dep, kconfiglib)
        if dep_str and dep_str != "y":
            depends_on.append(dep_str)

        # Selects
        selects: list[dict[str, str]] = []
        for target, cond in node.selects:
            item: dict[str, str] = {"symbol": f"CONFIG_{target.name}"}
            cond_str = _expr_str(cond, kconfiglib)
            if cond_str and cond_str != "y":
                item["if"] = cond_str
            selects.append(item)

        symbols.append(
            {
                "name": config_name,
                "symbol": name,
                "type": _type_name(sym.type, kconfiglib),
                "prompt": prompt,
                "defaults": defaults,
                "ranges": ranges,
                "dependsOn": depends_on,
                "selects": selects,
                "help": node.help or "",
                "file": rel_file,
                "line": node.linenr,
            }
        )

    return symbols


def kconfig_effective_config_values(
    sdk_root: Path,
    config_path: Path,
    parsed_config: Mapping[str, Any] | None = None,
    kconfig_path: Path | None = None,
) -> dict[str, str]:
    """Load a config through Kconfig and return effective CONFIG_* values."""
    kconfiglib = _require_kconfiglib()
    kconf = load_kconfig(sdk_root, config_path, kconfig_path)

    type_kinds = {
        kconfiglib.BOOL: "bool",
        kconfiglib.TRISTATE: "tristate",
        kconfiglib.STRING: "string",
        kconfiglib.INT: "int",
        kconfiglib.HEX: "hex",
    }
    values: dict[str, str] = {}
    for name, symbol in kconf.syms.items():
        if not name or name.startswith("_") or not symbol.nodes:
            continue
        kind = type_kinds.get(symbol.type)
        if kind is None:
            continue
        values[_config_key(name)] = _semantic_config_value(symbol.str_value, kind)

    if parsed_config is not None:
        for key, value in semantic_config_values(parsed_config).items():
            values.setdefault(key, value)

    return values


def kconfig_completion_payload(
    project_dir: Path, dot_config: Path, prefix: str = "", kconfig_path: Path | None = None
) -> dict[str, Any]:
    from config.config_utils import ConfigValue, parse_config_file

    config_map = parse_config_file(dot_config)
    symbols = parse_kconfig_symbols(project_dir, kconfig_path)
    normalized_prefix = prefix.upper()
    if normalized_prefix and not normalized_prefix.startswith("CONFIG_"):
        normalized_prefix = f"CONFIG_{normalized_prefix}"

    def _config_value_for_completion(value: ConfigValue | None) -> str | bool | None:
        if value is None:
            return None
        if value.kind == "bool":
            return bool(value.value)
        return str(value.value)

    filtered: list[dict[str, Any]] = []
    completion_items: list[dict[str, Any]] = []
    for symbol in symbols:
        if normalized_prefix and not symbol["name"].startswith(normalized_prefix):
            continue
        item = dict(symbol)
        item["current"] = _config_value_for_completion(config_map.get(item["name"]))
        filtered.append(item)
        detail_parts = [part for part in (item.get("type"), item.get("prompt")) if part]
        completion_items.append(
            {
                "label": item["name"],
                "insertText": item["name"],
                "detail": " - ".join(detail_parts),
                "documentation": item.get("help") or item.get("prompt") or "",
                "sortText": item["name"],
                "data": {
                    "type": item.get("type"),
                    "file": item.get("file"),
                    "line": item.get("line"),
                    "current": item.get("current"),
                },
            }
        )

    return {
        "projectDir": str(project_dir),
        "kconfig": str(kconfig_path or project_dir / "Kconfig"),
        "dotConfig": str(dot_config),
        "prefix": prefix,
        "symbols": filtered,
        "completionItems": completion_items,
    }
