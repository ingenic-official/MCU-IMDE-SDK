"""CMake helpers shared across commands."""

from __future__ import annotations

import json
import os
import shutil
import sys
from typing import Any

from context import CLIError, Context
from generated_config import (
    remove_disabled_generation_artifacts,
    sync_generated_config,
)
from utils import _run


def _load_presets(ctx: Context) -> dict[str, Any]:
    if not ctx.presets_file.is_file():
        raise CLIError(f"CMake presets file not found: {ctx.presets_file}")
    try:
        return json.loads(ctx.presets_file.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise CLIError(f"Invalid CMakePresets.json: {exc}") from exc


def _preset_exists(presets: dict[str, Any], preset_type: str, name: str) -> bool:
    key = f"{preset_type}Presets"
    items = presets.get(key, [])
    if not isinstance(items, list):
        return False
    return any(isinstance(item, dict) and item.get("name") == name for item in items)


def _find_named_preset(
    presets: dict[str, Any], preset_type: str, name: str
) -> dict[str, Any] | None:
    key = f"{preset_type}Presets"
    items = presets.get(key, [])
    if not isinstance(items, list):
        return None
    for item in items:
        if isinstance(item, dict) and item.get("name") == name:
            return item
    return None


def _pick_default_generator(ctx: Context | None = None) -> str:
    ninja_found = shutil.which("ninja") is not None or shutil.which("ninja.exe") is not None
    if not ninja_found and ctx is not None and ctx.ninja_binary is not None:
        ninja_found = True
    if ninja_found:
        return "Ninja"
    raise CLIError("Ninja is required but was not found. Run `imde doctor` or install Ninja.")


def _cmake_env(ctx: Context) -> dict[str, str]:
    env = dict(os.environ)
    if ctx.toolchain_root is not None:
        env[ctx.manifest.toolchain_env_var] = str(ctx.toolchain_root)
        toolchain_bin = ctx.toolchain_root / "bin"
        if toolchain_bin.is_dir():
            env["PATH"] = f"{toolchain_bin}{os.pathsep}{env.get('PATH', '')}"
    # Prepend injected cmake to PATH so it takes priority over system cmake
    cmake_binary = ctx.cmake_binary
    if cmake_binary is not None:
        env["PATH"] = f"{cmake_binary.parent}{os.pathsep}{env.get('PATH', '')}"
    ninja_binary = ctx.ninja_binary
    if ninja_binary is not None:
        env["PATH"] = f"{ninja_binary.parent}{os.pathsep}{env.get('PATH', '')}"
    return env


def _compose_configure_command(ctx: Context) -> list[str]:
    defs = dict(ctx.cmake_definitions)
    if "CMAKE_TOOLCHAIN_FILE" not in defs and ctx.toolchain_file is not None:
        defs["CMAKE_TOOLCHAIN_FILE"] = str(ctx.toolchain_file)
    # Expose the interpreter imde is running on as a known-good fallback for
    # build-time codegen scripts (see cmake/host_python.cmake). sys.executable
    # is guaranteed to be a real Python 3.10+ because imde.py requires it.
    if "IMDE_PYTHON" not in defs:
        defs["IMDE_PYTHON"] = sys.executable

    if ctx.use_preset:
        presets = _load_presets(ctx)
        configure_preset = _find_named_preset(presets, "configure", ctx.configure_preset)
        preset_generator = ""
        if configure_preset:
            raw_generator = configure_preset.get("generator")
            if isinstance(raw_generator, str):
                preset_generator = raw_generator

        if preset_generator == "Ninja" and "CMAKE_MAKE_PROGRAM" not in defs:
            ninja_program = (
                str(ctx.ninja_binary) if ctx.ninja_binary is not None else shutil.which("ninja")
            )
            if ninja_program:
                defs["CMAKE_MAKE_PROGRAM"] = ninja_program
            else:
                raise CLIError(
                    "Preset uses Ninja but no ninja executable was found. "
                    "Run `imde doctor` or `imde setup-toolchain` to prepare host tools."
                )
        elif preset_generator and preset_generator != "Ninja":
            raise CLIError(
                f"Preset uses unsupported generator '{preset_generator}'. Only Ninja is supported."
            )

        cmd = [
            "cmake",
            "--preset",
            ctx.configure_preset,
            "-B",
            str(ctx.build_dir),
        ]
        for key, value in defs.items():
            cmd.append(f"-D{key}={value}")
        return cmd

    generator = ctx.generator or _pick_default_generator(ctx)
    if generator != "Ninja":
        raise CLIError(f"Unsupported generator '{generator}'. Only Ninja is supported.")
    if ctx.toolchain_root is not None and ctx.manifest.toolchain_env_var not in defs:
        defs[ctx.manifest.toolchain_env_var] = str(ctx.toolchain_root)
    if generator == "Ninja" and "CMAKE_MAKE_PROGRAM" not in defs:
        ninja_program = (
            str(ctx.ninja_binary) if ctx.ninja_binary is not None else shutil.which("ninja")
        )
        if ninja_program:
            defs["CMAKE_MAKE_PROGRAM"] = ninja_program

    cmd = [
        "cmake",
        "-S",
        str(ctx.project_dir),
        "-B",
        str(ctx.build_dir),
        "-G",
        generator,
    ]
    for key, value in defs.items():
        cmd.append(f"-D{key}={value}")
    return cmd


def _run_configure(ctx: Context) -> None:
    configure_cmd = _compose_configure_command(ctx)
    _run(configure_cmd, cwd=ctx.project_dir, verbose=ctx.verbose, env=_cmake_env(ctx))


def _ensure_configured(ctx: Context) -> None:
    sync_generated_config(ctx)
    remove_disabled_generation_artifacts(ctx)

    if ctx.cmake_cache.is_file():
        try:
            for line in ctx.cmake_cache.read_text(encoding="utf-8", errors="ignore").splitlines():
                if line.startswith("CMAKE_PROJECT_NAME:"):
                    return
        except OSError:
            pass
        print("\033[33mIMDE: CMake cache is incomplete, reconfiguring...\033[0m", file=sys.stderr)
    _run_configure(ctx)
