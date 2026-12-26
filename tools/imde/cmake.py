"""CMake helpers shared across commands."""

from __future__ import annotations

import json
import os
import sys
from pathlib import Path
from typing import Any

from bootstrap import (
    _activate_cmake,
    _cmake_min_version,
    _cmake_usable,
    _host_ninja_path,
    _ninja_binary_usable,
    cmake_path,
    ensure_cmake,
    ensure_ninja,
)
from context import CLIError, Context
from generated_config import (
    remove_disabled_generation_artifacts,
    sync_generated_config,
)
from utils import _run


_HOST_PLATFORM_MARKER = ".imde-host-platform"


def _load_presets(ctx: Context) -> dict[str, Any]:
    if not ctx.presets_file.is_file():
        raise CLIError(f"CMake presets file not found: {ctx.presets_file}")
    try:
        return json.loads(ctx.presets_file.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise CLIError(f"Invalid CMakePresets.json: {exc}") from exc


def _cmake_command_path(ctx: Context) -> str:
    minimum = _cmake_min_version(ctx)
    path = cmake_path(ctx)
    if path is None:
        raise CLIError(
            f"CMake >= {ctx.manifest.cmake_supported_version_text} is required. "
            "Run `imde doctor` to check the host environment."
        )
    if not _cmake_usable(path, minimum):
        raise CLIError(
            f"CMake {ctx.manifest.cmake_supported_version_text}+ is required; "
            "run `imde configure` or `imde build` to fetch a verified CMake package."
        )
    _activate_cmake(ctx, path)
    return path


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
    ninja_found = _host_ninja_path() is not None
    if (
        not ninja_found
        and ctx is not None
        and _ninja_binary_usable(ctx.ninja_binary)
    ):
        ninja_found = True
    if ninja_found:
        return "Ninja"
    raise CLIError(
        "Ninja is required but was not found. Run `imde configure` or `imde build` "
        "to fetch a verified Ninja package, or install Ninja."
    )


def _cmake_env(ctx: Context) -> dict[str, str]:
    env = dict(os.environ)
    if ctx.toolchain_root is not None:
        env[ctx.manifest.toolchain_env_var] = str(ctx.toolchain_root)
        toolchain_bin = ctx.toolchain_root / "bin"
        if toolchain_bin.is_dir():
            env["PATH"] = f"{toolchain_bin}{os.pathsep}{env.get('PATH', '')}"
    # Use the same verified CMake that command composition selected, rather
    # than a possibly stale injected directory.
    selected_cmake = cmake_path(ctx)
    if selected_cmake:
        env["PATH"] = (
            f"{Path(selected_cmake).parent}{os.pathsep}{env.get('PATH', '')}"
        )
    ninja_binary = (
        ctx.ninja_binary if _ninja_binary_usable(ctx.ninja_binary) else None
    )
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
                (
                    str(ctx.ninja_binary)
                    if _ninja_binary_usable(ctx.ninja_binary)
                    else _host_ninja_path()
                )
            )
            if ninja_program:
                defs["CMAKE_MAKE_PROGRAM"] = ninja_program
            else:
                raise CLIError(
                    "Preset uses Ninja but no ninja executable was found. "
                    "Run `imde configure` or `imde build` to prepare host tools."
                )
        elif preset_generator and preset_generator != "Ninja":
            raise CLIError(
                f"Preset uses unsupported generator '{preset_generator}'. Only Ninja is supported."
            )

        cmd = [
            _cmake_command_path(ctx),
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
            (
                str(ctx.ninja_binary)
                if _ninja_binary_usable(ctx.ninja_binary)
                else _host_ninja_path()
            )
        )
        if ninja_program:
            defs["CMAKE_MAKE_PROGRAM"] = ninja_program

    cmd = [
        _cmake_command_path(ctx),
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


def _run_configure(ctx: Context, *, fresh: bool = False) -> None:
    configure_cmd = _compose_configure_command(ctx)
    if fresh and ctx.use_preset:
        configure_cmd.append("--fresh")
    _run(configure_cmd, cwd=ctx.project_dir, verbose=ctx.verbose, env=_cmake_env(ctx))
    _record_configured_host(ctx)


def _configured_host_path(ctx: Context) -> Path:
    return ctx.build_dir / _HOST_PLATFORM_MARKER


def _configured_host(ctx: Context) -> str | None:
    try:
        value = _configured_host_path(ctx).read_text(encoding="ascii").strip()
    except (FileNotFoundError, OSError, UnicodeError):
        return None
    return value or None


def _record_configured_host(ctx: Context) -> None:
    marker = _configured_host_path(ctx)
    marker.parent.mkdir(parents=True, exist_ok=True)
    marker.write_text(f"{ctx.platform_key}\n", encoding="ascii")


def _validate_configured_host(ctx: Context, *, reconfigure: bool) -> bool:
    """Return True when the cache belongs to this host or can be replaced."""
    if not ctx.cmake_cache.is_file():
        return True
    cached_host = _configured_host(ctx)
    if cached_host == ctx.platform_key:
        return True

    if reconfigure:
        detail = cached_host or "unknown (legacy cache)"
        print(
            f"\033[33mIMDE: build directory was configured for host `{detail}`; "
            f"reconfiguring for `{ctx.platform_key}`...\033[0m",
            file=sys.stderr,
        )
        return True

    detail = cached_host or "an older host without a platform marker"
    raise CLIError(
        f"Build directory `{ctx.build_dir}` was configured for {detail}, not "
        f"`{ctx.platform_key}`. Run `imde configure --fresh` before building, "
        "or choose a separate `-B` directory for each host."
    )


def _ensure_configured(ctx: Context) -> None:
    ensure_cmake(ctx)
    ensure_ninja(ctx)
    sync_generated_config(ctx)
    remove_disabled_generation_artifacts(ctx)

    if ctx.cmake_cache.is_file():
        _validate_configured_host(ctx, reconfigure=True)
        if _configured_host(ctx) != ctx.platform_key:
            # CMakeCache.txt stores absolute host executable paths and the
            # compiler probe results. Reusing it across Linux and Windows is
            # therefore unsafe even after the platform marker changes.
            _run_configure(ctx, fresh=bool(ctx.use_preset))
            return
        cached_toolchain = ""
        cache_valid = False
        try:
            for line in ctx.cmake_cache.read_text(
                encoding="utf-8", errors="ignore"
            ).splitlines():
                if line.startswith("CMAKE_PROJECT_NAME:"):
                    cache_valid = True
                prefix = f"{ctx.manifest.toolchain_env_var}:"
                if line.startswith(prefix):
                    cached_toolchain = line.partition("=")[2].strip()
            if not cache_valid:
                raise OSError("CMake cache has no project name")
            current_toolchain = (
                str(ctx.toolchain_root.resolve())
                if ctx.toolchain_root is not None
                else ""
            )
            if (
                not cached_toolchain
                or not current_toolchain
                or Path(cached_toolchain).resolve() == Path(current_toolchain)
            ):
                return
            print(
                "\033[33mIMDE: detected toolchain changed; reconfiguring...\033[0m",
                file=sys.stderr,
            )
        except OSError:
            pass
        print("\033[33mIMDE: CMake cache is incomplete, reconfiguring...\033[0m", file=sys.stderr)
    _run_configure(ctx)
