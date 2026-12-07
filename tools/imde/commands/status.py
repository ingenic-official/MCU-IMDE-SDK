"""Status reporting command."""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from commands.defconfig import defconfig_rel, iter_defconfigs
from config.config_utils import ConfigValue, parse_config_file
from context import Context
from defconfig_utils import kconfig_effective_config_values, semantic_config_values
from kconfig_parser import parse_kconfig_symbols
from output import OutputFormatter
from utils import _artifact_payload, _print_json


def _symbol_index(ctx: Context) -> dict[str, dict]:
    try:
        symbols = parse_kconfig_symbols(ctx.project_dir, ctx.kconfig_file)
    except Exception as exc:
        print(f"\033[33mwarning:\033[0m failed to load Kconfig symbols: {exc}", file=sys.stderr)
        return {}
    return {item["name"]: item for item in symbols}


def _enabled_bool_symbols(config_map: dict[str, ConfigValue], prefix: str) -> list[str]:
    return sorted(
        key
        for key, value in config_map.items()
        if key.startswith(prefix) and value.kind == "bool" and bool(value.value)
    )


def _pretty_suffix(symbol: str, prefix: str) -> str:
    return symbol[len(prefix) :].replace("_", " ")


def _label_from_prompt(
    symbol_index: dict[str, dict], symbol: str, *, prefix: str, drop_suffix: str = ""
) -> str:
    prompt = str(symbol_index.get(symbol, {}).get("prompt") or "").strip()
    if prompt:
        lowered = prompt.lower()
        if drop_suffix and lowered.endswith(drop_suffix):
            return prompt[: len(prompt) - len(drop_suffix)].strip()
        return prompt
    return _pretty_suffix(symbol, prefix)


def _detect_core_label(config_map: dict[str, ConfigValue]) -> str:
    cores = _enabled_bool_symbols(config_map, "CONFIG_BUILD_CORE_")
    if not cores:
        return "-"
    return ", ".join(symbol[len("CONFIG_BUILD_CORE_") :] for symbol in cores)


def _detect_os_backend(config_map: dict[str, ConfigValue], symbol_index: dict[str, dict]) -> str:
    backends = _enabled_bool_symbols(config_map, "CONFIG_OS_BACKEND_")
    if backends:
        return ", ".join(
            _label_from_prompt(symbol_index, symbol, prefix="CONFIG_OS_BACKEND_")
            for symbol in backends
        )
    if config_map.get("CONFIG_OS", ConfigValue("", False)).value:
        return "Enabled"
    return "Disabled"


def _detect_board(config_map: dict[str, ConfigValue], symbol_index: dict[str, dict]) -> str:
    boards = _enabled_bool_symbols(config_map, "CONFIG_BOARD_")
    if not boards:
        return "-"
    return ", ".join(
        _label_from_prompt(symbol_index, symbol, prefix="CONFIG_BOARD_", drop_suffix=" board")
        for symbol in boards
    )


def _enabled_drivers(
    config_map: dict[str, ConfigValue], symbol_index: dict[str, dict]
) -> list[str]:
    enabled: list[str] = []
    for symbol in _enabled_bool_symbols(config_map, "CONFIG_DRIVER_"):
        prompt = str(symbol_index.get(symbol, {}).get("prompt") or "").strip()
        if prompt:
            if "driver" not in prompt.lower():
                continue
            label = re.sub(r"\s+driver$", "", prompt, flags=re.IGNORECASE).strip()
        else:
            label = _pretty_suffix(symbol, "CONFIG_DRIVER_")
        enabled.append(label)
    return enabled


def _effective_config_values(
    ctx: Context, path: Path, config_map: dict[str, ConfigValue]
) -> dict[str, str]:
    try:
        return kconfig_effective_config_values(ctx.project_dir, path, config_map, ctx.kconfig_file)
    except ImportError:
        return semantic_config_values(config_map)


def _match_defconfigs(ctx: Context, config_map: dict[str, ConfigValue]) -> list[str]:
    matched: list[str] = []
    target_values = _effective_config_values(ctx, ctx.dot_config, config_map)
    for defconfig in iter_defconfigs(ctx):
        defconfig_map = parse_config_file(defconfig)
        if _effective_config_values(ctx, defconfig, defconfig_map) == target_values:
            matched.append(defconfig_rel(ctx, defconfig))
    return matched


def cmd_status(ctx: Context, _args: argparse.Namespace) -> int:
    formatter = OutputFormatter()
    config_map = parse_config_file(ctx.dot_config)
    symbol_index = _symbol_index(ctx) if config_map else {}
    matches = _match_defconfigs(ctx, config_map) if config_map else []
    if len(matches) == 1:
        state = f"matched {matches[0]}"
    elif len(matches) > 1:
        state = "matched multiple defconfigs"
    elif config_map:
        state = "customized"
    else:
        state = "missing .config"

    payload = {
        "projectDir": str(ctx.project_dir),
        "buildDir": str(ctx.build_dir),
        "dotConfig": str(ctx.dot_config),
        "dotConfigExists": ctx.dot_config.is_file(),
        "buildConfigured": ctx.cmake_cache.is_file(),
        "state": state,
        "matches": matches,
        "summary": {
            "core": _detect_core_label(config_map) if config_map else "-",
            "os": _detect_os_backend(config_map, symbol_index) if config_map else "-",
            "board": _detect_board(config_map, symbol_index) if config_map else "-",
            "drivers": _enabled_drivers(config_map, symbol_index) if config_map else [],
            "firmwarePrependSpl": bool(
                config_map.get("CONFIG_FIRMWARE_PREPEND_SPL", ConfigValue("", False)).value
            ),
        },
        "artifacts": _artifact_payload(ctx),
    }

    if ctx.json_output:
        _print_json(payload)
        return 0

    f = OutputFormatter()
    summary = payload["summary"]

    f.header("Project Status")

    f.kv("Project", f.dim(str(payload["projectDir"])))
    f.kv("Build", f.dim(str(payload["buildDir"])))
    cfg_state = f.ok(payload["state"]) if payload["state"].startswith("matched") else f.warn(payload["state"])
    f.kv("Config", cfg_state)
    cmake_state = f.ok("configured") if payload["buildConfigured"] else f.warn("not configured")
    f.kv("CMake", cmake_state)

    f.header("Build Target")
    f.kv("Core", summary["core"])
    f.kv("OS", summary["os"])
    f.kv("Board", summary["board"])
    drivers_text = ", ".join(summary["drivers"]) if summary["drivers"] else "-"
    f.kv("Drivers", drivers_text)
    spl_state = f.ok("enabled") if summary["firmwarePrependSpl"] else f.dim("disabled")
    f.kv("SPL prepend", spl_state)

    if payload["matches"]:
        f.header("Matched Defconfigs")
        for m in payload["matches"]:
            f.item(m, level="success")

    f.blank()
    return 0
