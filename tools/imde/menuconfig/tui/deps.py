"""Menuconfig Python dependency paths for Windows curses support."""

from __future__ import annotations

import os
import sys
import sysconfig
from pathlib import Path

IMDE_DIR = Path(__file__).resolve().parent.parent.parent
WHEELS_DIR = IMDE_DIR / "wheels"
WHEELS_SITE_PACKAGES = WHEELS_DIR / "site-packages"


def _extension_tag() -> str:
    suffix = sysconfig.get_config_var("EXT_SUFFIX") or ""
    if suffix.startswith("."):
        suffix = suffix[1:]
    if suffix.endswith(".pyd"):
        suffix = suffix[:-4]
    return suffix or f"py{sys.version_info.major}{sys.version_info.minor}"


def _parse_wheel_python_tags(wheel_name: str) -> list[str]:
    """Extract python tags from a wheel filename (parts[-3] by PEP 491)."""
    stem = wheel_name[:-4] if wheel_name.lower().endswith(".whl") else wheel_name
    parts = stem.split("-")
    if len(parts) >= 5:
        return parts[-3].split(".")
    return []


def _system_curses_available() -> bool:
    try:
        import curses  # noqa: F401
        return True
    except ImportError:
        return False


def bundled_windows_curses_python_tags() -> list[str]:
    """Return human-readable Python version strings for available bundled wheels."""
    if not WHEELS_DIR.is_dir():
        return []
    tags: set[str] = set()
    for wheel in WHEELS_DIR.glob("windows_curses-*.whl"):
        for tag in _parse_wheel_python_tags(wheel.name):
            if tag.startswith("cp") and len(tag) >= 4:
                tags.add(f"{tag[2]}.{tag[3:]}")
            elif tag.startswith("py") and len(tag) >= 3:
                minor = tag[3:] if len(tag) > 3 else "x"
                tags.add(f"{tag[2]}.{minor}")
    return sorted(tags)


def matching_windows_curses_wheels() -> list[Path]:
    """Return bundled windows-curses wheels matching the current Python."""
    if not WHEELS_DIR.is_dir():
        return []
    major = sys.version_info.major
    minor = sys.version_info.minor
    wanted = {f"cp{major}{minor}", f"py{major}{minor}", f"py{major}"}
    result: list[Path] = []
    for wheel in sorted(WHEELS_DIR.glob("windows_curses-*.whl")):
        if any(t.lower() in wanted for t in _parse_wheel_python_tags(wheel.name)):
            result.append(wheel)
    return result


def menuconfig_python_paths(*, prepare_windows_curses: bool = False) -> list[Path]:
    """Return paths to add to sys.path / PYTHONPATH for menuconfig."""
    paths: list[Path] = [IMDE_DIR, WHEELS_SITE_PACKAGES / _extension_tag()]

    if prepare_windows_curses and os.name == "nt" and not _system_curses_available():
        tag_dir = WHEELS_SITE_PACKAGES / _extension_tag()
        if tag_dir.is_dir():
            paths.append(tag_dir)

    seen: set[Path] = set()
    existing: list[Path] = []
    for path in paths:
        if path in seen or not path.exists():
            continue
        seen.add(path)
        existing.append(path)
    return existing


def prepend_menuconfig_pythonpath(
    env: dict[str, str], *, prepare_windows_curses: bool = False
) -> None:
    paths = menuconfig_python_paths(prepare_windows_curses=prepare_windows_curses)
    if not paths:
        return
    prefix = os.pathsep.join(str(path) for path in paths)
    existing = env.get("PYTHONPATH", "")
    env["PYTHONPATH"] = f"{prefix}{os.pathsep}{existing}" if existing else prefix
