"""Project and repository root discovery helpers."""

from __future__ import annotations

from pathlib import Path


def discover_project_dir(script_path: Path) -> Path:
    """Locate the SDK project directory containing CMakeLists.txt and Kconfig."""
    # Preferred: script lives under <project>/tools/imde.
    for ancestor in script_path.parents:
        if (ancestor / "CMakeLists.txt").is_file() and (ancestor / "Kconfig").is_file():
            return ancestor

    # Compatibility: invoked from repo root layout containing newsdk/proj.
    for ancestor in script_path.parents:
        candidate = ancestor / "newsdk" / "proj"
        if (candidate / "CMakeLists.txt").is_file() and (candidate / "Kconfig").is_file():
            return candidate

    raise RuntimeError("Unable to locate project root containing CMakeLists.txt and Kconfig.")


def discover_repo_root(project_dir: Path) -> Path:
    """Discover repository root from the project directory."""
    # Expected layout: <repo>/newsdk/proj
    if project_dir.name == "proj" and project_dir.parent.name == "newsdk":
        return project_dir.parent.parent.resolve()
    # Standalone clone layout: <project>/...
    return project_dir.resolve()
