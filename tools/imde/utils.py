"""Shared utility helpers for commands."""

from __future__ import annotations

import json
import re
import subprocess
from pathlib import Path
from typing import Any

from context import Context


def _run(
    cmd: list[str],
    cwd: Path,
    *,
    capture: bool = False,
    verbose: bool = False,
    env: dict[str, str] | None = None,
) -> subprocess.CompletedProcess[str]:
    if verbose:
        print(f"[exec] ({cwd}) {' '.join(cmd)}")
    return subprocess.run(
        cmd,
        cwd=str(cwd),
        check=True,
        text=True,
        capture_output=capture,
        env=env,
    )


def _print_json(payload: dict[str, Any]) -> None:
    print(json.dumps(payload, indent=2, ensure_ascii=False))


def _read_cmake_with_includes(path: Path, sdk_root: Path) -> str:
    """Read a CMake file and its project-relative includes for metadata lookup."""
    parts: list[str] = []
    seen: set[Path] = set()

    def visit(current: Path) -> None:
        resolved = current.resolve()
        if resolved in seen or not current.is_file():
            return
        seen.add(resolved)
        try:
            text = current.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            return
        parts.append(text)
        for raw in re.findall(
            r'^\s*include\s*\(\s*"([^"]+)"\s*\)', text, re.MULTILINE
        ):
            candidate = raw.replace("${CMAKE_CURRENT_LIST_DIR}", str(current.parent))
            candidate = candidate.replace("${SDK_ROOT}", str(sdk_root))
            if "${" not in candidate:
                include_path = Path(candidate)
                if not include_path.is_absolute():
                    include_path = current.parent / include_path
                visit(include_path)

    visit(path)
    return "\n".join(parts)


def _artifact_semantic_keys(ctx: Context) -> dict[str, str]:
    """Derive stable semantic keys from the CMake target file referenced by .config."""
    key_map: dict[str, str] = {}
    try:
        from config.config_utils import parse_config_file

        config_map = parse_config_file(ctx.dot_config)
        target_file = config_map.get("CONFIG_SDK_TARGET_CMAKE_FILE")
        if target_file is None:
            return key_map
        cmake_path = ctx.project_dir / str(target_file.value)
        if not cmake_path.is_file():
            return key_map
        content = _read_cmake_with_includes(cmake_path, ctx.project_dir)
        # Extract SDK_TARGET_OUTPUT_PREFIX "soc_core"
        m = re.search(r'set\s*\(\s*SDK_TARGET_OUTPUT_PREFIX\s+"([^"]+)"', content)
        if m:
            prefix = m.group(1)
            soc_match = re.search(
                r'set\s*\(\s*SDK_TARGET_SOC_NAME\s+"([^"]+)"', content
            )
            core_match = re.search(
                r'set\s*\(\s*SDK_TARGET_CORE_NAME\s+"([^"]+)"', content
            )
            if soc_match:
                prefix = prefix.replace("${SDK_TARGET_SOC_NAME}", soc_match.group(1))
            if core_match:
                prefix = prefix.replace("${SDK_TARGET_CORE_NAME}", core_match.group(1))
            key_map[f"{prefix}.elf"] = "elf"
            key_map[f"{prefix}.bin"] = "bin"
            key_map[f"{prefix}.disasm"] = "disasm"
            key_map[f"{prefix}.dump"] = "dump"
            key_map[f"{prefix}.map"] = "map"
        # Extract SDK_TARGET_PACKED_BIN_NAME
        m = re.search(r'set\s*\(\s*SDK_TARGET_PACKED_BIN_NAME\s+"([^"]+)"', content)
        if m:
            key_map[m.group(1)] = "packed_bin"
    except Exception:
        pass
    return key_map


def _artifact_generation_options(ctx: Context) -> dict[str, bool | None]:
    """Read artifact generation switches from the generated CMake config."""
    options: dict[str, bool | None] = {
        "disasm": None,
        "dump": None,
    }
    generated_config = ctx.build_dir / "generated" / "config" / "sdk_config.cmake"
    if not generated_config.is_file():
        return options

    patterns = {
        "disasm": re.compile(r"^set\(CONFIG_SDK_GENERATE_DISASM\s+(ON|OFF)\)$"),
        "dump": re.compile(r"^set\(CONFIG_SDK_GENERATE_DUMP\s+(ON|OFF)\)$"),
    }
    try:
        lines = generated_config.read_text(encoding="utf-8").splitlines()
    except OSError:
        return options
    for line in lines:
        for key, pattern in patterns.items():
            match = pattern.match(line.strip())
            if match:
                options[key] = match.group(1) == "ON"
    return options


def _artifact_option_path(
    ctx: Context,
    semantic_keys: dict[str, str],
    key: str,
) -> Path:
    for name, semantic_key in semantic_keys.items():
        if semantic_key == key:
            return ctx.artifact_dir / name
    return ctx.artifact_dir / key


def _artifact_payload(ctx: Context) -> dict[str, Any]:
    payload_files: dict[str, Any] = {}
    generation_options = _artifact_generation_options(ctx)
    files = (
        sorted(path for path in ctx.artifact_dir.iterdir() if path.is_file())
        if ctx.artifact_dir.is_dir()
        else []
    )
    semantic_keys = _artifact_semantic_keys(ctx)
    for path in files:
        key = semantic_keys.get(path.name, path.name)
        payload_files[key] = {
            "path": str(path),
            "exists": path.is_file(),
            "size": path.stat().st_size if path.is_file() else None,
            "mtime": path.stat().st_mtime if path.is_file() else None,
        }
    for key, enabled in generation_options.items():
        if enabled is False and key not in payload_files:
            payload_files[key] = {
                "path": str(_artifact_option_path(ctx, semantic_keys, key)),
                "exists": False,
                "size": None,
                "mtime": None,
                "enabled": False,
            }
        elif enabled is False:
            payload_files[key]["enabled"] = False
    return {
        "buildDir": str(ctx.build_dir),
        "artifactDir": str(ctx.artifact_dir),
        "generationOptions": generation_options,
        "artifacts": payload_files,
    }
