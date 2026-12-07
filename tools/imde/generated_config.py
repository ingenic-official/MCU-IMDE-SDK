"""Synchronize generated Kconfig outputs and remove stale analysis artifacts."""

from __future__ import annotations

import glob
import hashlib
import re
import subprocess
import sys
from pathlib import Path

from context import CLIError, Context


def _kconfig_dependencies(entry: Path, sdk_root: Path) -> list[Path]:
    """Return the Kconfig entry and all files it sources, recursively."""
    dependencies: list[Path] = []
    seen: set[Path] = set()

    def visit(path: Path) -> None:
        resolved = path.resolve()
        if resolved in seen:
            return
        seen.add(resolved)
        if not path.is_file():
            return
        dependencies.append(resolved)
        try:
            content = path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            return
        for kind, raw in re.findall(
            r'^\s*(source|osource|rsource|orsource)\s+"([^"]+)"',
            content,
            re.MULTILINE,
        ):
            if kind in {"rsource", "orsource"}:
                relative_to = path.parent
            else:
                relative_to = sdk_root
            pattern = str(relative_to / raw.replace("\\", "/"))
            for candidate in glob.glob(pattern):
                visit(Path(candidate))

    visit(entry)
    return dependencies


def _sync_fingerprint(ctx: Context) -> str:
    digest = hashlib.sha256()
    paths = [
        ctx.dot_config,
        ctx.project_dir / "tools" / "imde" / "config" / "sync_config.py",
    ]
    config_dir = ctx.project_dir / "tools" / "imde" / "config"
    if config_dir.is_dir():
        paths.extend(sorted(config_dir.glob("*.py")))
    for path in paths:
        if not path.is_file():
            continue
        digest.update(path.as_posix().encode())
        digest.update(b"\0")
        digest.update(path.read_bytes())
        digest.update(b"\0")
    for path in _kconfig_dependencies(ctx.kconfig_file, ctx.project_dir):
        digest.update(path.as_posix().encode())
        digest.update(b"\0")
        digest.update(path.read_bytes())
        digest.update(b"\0")
    return digest.hexdigest()


def _is_up_to_date(ctx: Context, generated_config_dir: Path) -> bool:
    generated_cmake = generated_config_dir / "sdk_config.cmake"
    generated_header = generated_config_dir / "sdk_config.h"
    if not generated_cmake.is_file() or not generated_header.is_file():
        return False

    marker = ctx.build_dir / "generated" / "config" / ".last-sync"
    try:
        return marker.is_file() and marker.read_text(encoding="utf-8") == _sync_fingerprint(ctx)
    except OSError:
        return False


def sync_generated_config(ctx: Context) -> None:
    """Regenerate sdk_config.h/.cmake from the current .config."""
    script = ctx.project_dir / "tools" / "imde" / "config" / "sync_config.py"
    if not script.is_file():
        raise CLIError(f"sync_config.py not found: {script}")

    generated_config_dir = ctx.build_dir / "generated" / "config"
    generated_config_dir.mkdir(parents=True, exist_ok=True)
    if _is_up_to_date(ctx, generated_config_dir):
        return

    cmd = [
        sys.executable,
        str(script),
        "--sdk-root",
        str(ctx.project_dir),
        "--dot-config",
        str(ctx.dot_config),
        "--kconfig",
        str(ctx.kconfig_file),
        "--out-header",
        str(generated_config_dir / "sdk_config.h"),
        "--out-cmake",
        str(generated_config_dir / "sdk_config.cmake"),
        "--quiet",
    ]
    try:
        cp = (
            subprocess.run(cmd, timeout=300)
            if ctx.verbose
            else subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        )
    except subprocess.TimeoutExpired as exc:
        raise CLIError("sync_config.py timed out after 300s") from exc
    if cp.returncode != 0:
        if not ctx.verbose:
            if cp.stdout:
                print(cp.stdout)
            if cp.stderr:
                print(cp.stderr, file=sys.stderr)
        raise CLIError(f"sync_config.py failed (exit {cp.returncode})")
    marker = generated_config_dir / ".last-sync"
    try:
        marker.write_text(_sync_fingerprint(ctx), encoding="utf-8")
    except OSError as exc:
        raise CLIError(f"failed to update config sync marker {marker}: {exc}") from exc


def _disabled_generation_options(ctx: Context) -> set[str]:
    generated_config = ctx.build_dir / "generated" / "config" / "sdk_config.cmake"
    if not generated_config.is_file():
        return set()

    try:
        lines = generated_config.read_text(encoding="utf-8").splitlines()
    except OSError:
        return set()

    disabled: set[str] = set()
    for line in lines:
        stripped = line.strip()
        if stripped == "set(CONFIG_SDK_GENERATE_DISASM OFF)":
            disabled.add("disasm")
        elif stripped == "set(CONFIG_SDK_GENERATE_DUMP OFF)":
            disabled.add("dump")
    return disabled


def _target_output_prefixes(ctx: Context) -> set[str]:
    """Derive output prefixes from the configured CMake target files."""
    from utils import _artifact_semantic_keys

    prefixes: set[str] = set()
    for name, kind in _artifact_semantic_keys(ctx).items():
        if kind in {"disasm", "dump"}:
            prefixes.add(name.rsplit(".", 1)[0])
    return prefixes


def remove_disabled_generation_artifacts(ctx: Context) -> None:
    """Remove only the generation formats disabled by the current config."""
    disabled_options = _disabled_generation_options(ctx)
    if not disabled_options:
        return

    for prefix in _target_output_prefixes(ctx):
        for option in disabled_options:
            path = ctx.artifact_dir / f"{prefix}.{option}"
            if path.is_file():
                path.unlink()
