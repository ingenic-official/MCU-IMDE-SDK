"""Inspect source repositories owned by a Repo workspace.

IMDE never clones or updates source repositories. Repo and Manifest define the
checkout layout and revisions; IMDE only validates the resulting workspace.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Any


class WorkspaceError(RuntimeError):
    """Raised when a required Repo-managed source repository is unavailable."""


SOURCE_PROJECTS = {
    "proj": Path("."),
    "components": Path("components"),
    "app": Path("app"),
    "test": Path("test"),
}

# Internal-only repositories that are never required for a public SDK checkout.
OPTIONAL_SOURCE_PROJECTS = frozenset({"test"})


def components_enabled(dot_config: Path) -> bool:
    """Return whether .config enables at least one algorithm component."""
    try:
        text = dot_config.read_text(encoding="utf-8", errors="ignore")
    except OSError:
        return False
    return any(
        line.startswith("CONFIG_COMPONENT_") and line.endswith("=y")
        for line in (raw.strip() for raw in text.splitlines())
    )


def repo_workspace_root(project_dir: Path) -> Path | None:
    """Return the enclosing Repo workspace root, if one exists."""
    for candidate in (project_dir, project_dir.parent):
        if (candidate / ".repo").is_dir():
            return candidate.resolve()
    return None


def _run_git(args: list[str], cwd: Path) -> subprocess.CompletedProcess[str] | None:
    try:
        return subprocess.run(
            ["git", *args],
            cwd=str(cwd),
            stdin=subprocess.DEVNULL,
            capture_output=True,
            text=True,
            timeout=20,
            env=dict(os.environ, GIT_TERMINAL_PROMPT="0"),
        )
    except (OSError, subprocess.SubprocessError):
        return None


def _manifest_revisions(workspace_root: Path) -> tuple[dict[str, str], str]:
    """Read locked revisions from `repo manifest -r` without modifying state."""
    embedded_launcher = workspace_root / ".repo" / "repo" / "repo"
    if embedded_launcher.is_file():
        repo_cmd = [sys.executable, str(embedded_launcher)]
    else:
        repo = shutil.which("repo")
        if repo is None:
            return {}, "repo-not-found"
        repo_cmd = [repo]
        if sys.platform.startswith("win") and Path(repo).suffix.lower() not in {
            ".exe",
            ".bat",
            ".cmd",
        }:
            # The standard Repo launcher is an extensionless Python script.
            repo_cmd = [sys.executable, repo]
    try:
        cp = subprocess.run(
            [*repo_cmd, "manifest", "-r"],
            cwd=str(workspace_root),
            stdin=subprocess.DEVNULL,
            capture_output=True,
            text=True,
            timeout=30,
        )
    except (OSError, subprocess.SubprocessError):
        return {}, "error"
    if cp.returncode != 0:
        return {}, "error"
    try:
        root = ET.fromstring(cp.stdout)
    except ET.ParseError:
        return {}, "invalid-output"
    revisions = {
        project.get("path", project.get("name", "")): project.get("revision", "")
        for project in root.findall("project")
    }
    return {path: revision for path, revision in revisions.items() if path}, "ok"


def _project_status(project_dir: Path, relative_path: Path, expected: str | None) -> dict[str, Any]:
    path = (project_dir / relative_path).resolve()
    present = path.is_dir()
    result: dict[str, Any] = {
        "path": str(path),
        "present": present,
        "gitMetadata": (path / ".git").exists() if present else False,
        "head": None,
        "branch": None,
        "dirty": None,
        "expectedRevision": expected,
        "revisionMatches": None,
    }
    if not present or not result["gitMetadata"]:
        return result

    head_cp = _run_git(["rev-parse", "HEAD"], path)
    if head_cp is not None and head_cp.returncode == 0:
        result["head"] = head_cp.stdout.strip()
    branch_cp = _run_git(["branch", "--show-current"], path)
    if branch_cp is not None and branch_cp.returncode == 0:
        result["branch"] = branch_cp.stdout.strip() or None
    status_cp = _run_git(["status", "--porcelain"], path)
    if status_cp is not None and status_cp.returncode == 0:
        result["dirty"] = bool(status_cp.stdout.strip())

    if expected and result["head"] and not expected.startswith("refs/"):
        result["revisionMatches"] = result["head"] == expected
    return result


def inspect_source_workspace(project_dir: Path, dot_config: Path) -> dict[str, Any]:
    """Collect Repo checkout diagnostics without modifying the workspace."""
    project_dir = project_dir.resolve()
    workspace_root = repo_workspace_root(project_dir)
    manifest_revisions: dict[str, str] = {}
    manifest_status = "not-a-repo-workspace"
    if workspace_root is not None:
        manifest_revisions, manifest_status = _manifest_revisions(workspace_root)

    projects: dict[str, dict[str, Any]] = {}
    for key, relative_path in SOURCE_PROJECTS.items():
        expected: str | None = None
        if workspace_root is not None:
            checkout = (project_dir / relative_path).resolve()
            try:
                target_path = checkout.relative_to(workspace_root).as_posix()
            except ValueError:
                target_path = ""
            expected = manifest_revisions.get(target_path)
        projects[key] = _project_status(project_dir, relative_path, expected)

    missing = [key for key, value in projects.items() if not value["present"]]
    optional_missing = [key for key in missing if key in OPTIONAL_SOURCE_PROJECTS]
    required_missing_candidates = [
        key for key in missing if key not in OPTIONAL_SOURCE_PROJECTS
    ]
    mismatched = [
        key
        for key, value in projects.items()
        if key not in OPTIONAL_SOURCE_PROJECTS and value["revisionMatches"] is False
    ]
    dirty = [key for key, value in projects.items() if value["dirty"] is True]
    present_projects = [value for value in projects.values() if value["present"]]
    git_projects = [value for value in present_projects if value["gitMetadata"]]
    required_project_count = len(SOURCE_PROJECTS) - len(OPTIONAL_SOURCE_PROJECTS)
    if workspace_root is not None:
        workspace_mode = "repo"
    elif present_projects and len(git_projects) == len(present_projects):
        workspace_mode = "git"
    elif len(present_projects) >= required_project_count:
        workspace_mode = "directory"
    elif git_projects:
        workspace_mode = "git-incomplete"
    else:
        workspace_mode = "incomplete"
    components_required = components_enabled(dot_config)
    components_ready = (
        not components_required
        or (
            projects["components"]["present"]
            and (project_dir / "components" / "CMakeLists.txt").is_file()
        )
    )
    required_missing = [
        key
        for key in required_missing_candidates
        if key == "app" or (key == "components" and components_required)
    ]
    return {
        "ok": not mismatched and components_ready and not required_missing,
        "repoWorkspace": workspace_root is not None,
        "workspaceMode": workspace_mode,
        "workspaceRoot": str(workspace_root) if workspace_root is not None else None,
        "manifestStatus": manifest_status,
        "componentsEnabled": components_required,
        "projects": projects,
        "missing": missing,
        "optionalMissing": optional_missing,
        "requiredMissing": required_missing,
        "mismatched": mismatched,
        "dirty": dirty,
    }


def require_components(project_dir: Path, dot_config: Path) -> None:
    """Require components when enabled; Repo remains their only source owner."""
    if not components_enabled(dot_config):
        return
    components_dir = project_dir / "components"
    if components_dir.is_dir() and (components_dir / "CMakeLists.txt").is_file():
        return
    workspace_root = repo_workspace_root(project_dir)
    sync_dir = workspace_root if workspace_root is not None else project_dir.parent
    raise WorkspaceError(
        "Algorithm components are enabled, but the components repository is missing "
        f"at {components_dir}.\n"
        "Source repositories are managed by Repo. Run `repo sync -d` from "
        f"{sync_dir} and retry. IMDE no longer clones source repositories automatically."
    )
