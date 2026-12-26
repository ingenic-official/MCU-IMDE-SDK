"""Environment diagnosis command."""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

from bootstrap import (
    _find_matching_wheel,
    _ninja_binary_usable,
    _parse_wheel_tags,
    cmake_path as get_cmake_path,
    cmake_version as get_cmake_version,
    cmake_version_supported,
    get_bootstrap_status,
    managed_session_environment,
)
from cmake import _find_named_preset, _load_presets, _pick_default_generator, _preset_exists
from context import CLIError, Context, _which
from manifest import platform_matches
from menuconfig.utils import _find_menuconfig_command
from menuconfig.tui.deps import (
    bundled_windows_curses_python_tags,
    matching_windows_curses_wheels,
)
from output import OutputFormatter
from setup_toolchain import _detect_installed_version
from utils import _print_json, _run
from version import IMDE_RELEASE_DATE, IMDE_VERSION, IMDE_VERSION_LABEL
from workspace import inspect_source_workspace


def _visible_width(text: str) -> int:
    """Return display width after removing ANSI color sequences."""
    return len(re.sub(r"\x1b\[[0-9;]*m", "", text))


def _shorten_path(value: object, limit: int) -> str:
    """Shorten a path while retaining both useful ends."""
    text = str(value)
    home = str(Path.home())
    if text == home:
        text = "~"
    elif text.startswith(home + "/"):
        text = "~" + text[len(home) :]
    if len(text) <= limit:
        return text
    if limit <= 8:
        return text[:limit]
    head = (limit - 3) // 2
    tail = limit - 3 - head
    return f"{text[:head]}...{text[-tail:]}"


def _read_cached_toolchain_root(cache_path: Path, env_var: str) -> Path | None:
    """Parse the toolchain root from CMakeCache.txt, if present."""
    if not cache_path.is_file():
        return None
    try:
        for line in cache_path.read_text(encoding="utf-8", errors="ignore").splitlines():
            if line.startswith(f"{env_var}:"):
                _, _, value = line.partition("=")
                if value:
                    return Path(value.strip()).resolve()
    except Exception:
        pass
    return None


def _toolchain_recommendation(ctx: Context) -> str:
    if getattr(ctx, "toolchain_explicit", False):
        return (
            f"Update the explicitly selected cross toolchain at `{ctx.toolchain_root}` "
            f"or change `{ctx.manifest.toolchain_env_var}` / `--toolchain-root`. "
            "IMDE will not replace an explicitly selected toolchain."
        )
    return (
        "IMDE repairs missing or mismatched cross toolchains automatically. "
        "If the download failed, check the reported network or archive error and "
        "rerun `imde doctor`; a private toolchain can also be selected with "
        f"`{ctx.manifest.toolchain_env_var}`."
    )


def _menuconfig_recommendation(ctx: Context) -> str:
    if sys.platform.startswith("win"):
        # Check manifest-configured bundles for a more accurate recommendation
        platform_key = "windows"
        for bundle in ctx.manifest.bundled_python_wheels:
            bundle_id = str(bundle.get("id", "")).strip()
            platforms = bundle.get("platforms", [])
            if bundle_id != "windows-curses" or not platform_matches(platform_key, platforms):
                continue
            wheel_dir = ctx.project_dir / str(bundle.get("wheelDir", ""))
            prefix = str(bundle.get("packagePrefix", "")).strip()
            matched = _find_matching_wheel(wheel_dir, prefix)
            if matched is not None:
                return (
                    f"Bundled windows-curses wheel found ({matched.name}). "
                    "Rerun the command; if menuconfig still fails, delete "
                    "`tools/imde/wheels/site-packages` and retry."
                )
            # List available wheels for context
            available_tags: list[str] = []
            if wheel_dir.is_dir():
                for wheel in sorted(wheel_dir.glob("*.whl")):
                    parsed = _parse_wheel_tags(wheel.name)
                    if parsed["valid"]:
                        available_tags.extend(parsed["python_tags"])
            supported = ", ".join(sorted(set(available_tags))) or "none found"
            return (
                "No matching bundled windows-curses wheel was found for this Python. "
                f"Available wheels support: {supported}. "
                "Use a matching CPython version or add a compatible wheel under "
                "`tools/imde/wheels`."
            )
        # Fallback to legacy check
        if matching_windows_curses_wheels():
            return (
                "Bundled windows-curses support is available. Rerun the command; "
                "if menuconfig still fails, delete "
                "`tools/imde/wheels/site-packages` and retry."
            )
        supported = ", ".join(bundled_windows_curses_python_tags()) or "3.10-3.14"
        return (
            "No matching bundled windows-curses wheel was found for this Python. "
            f"Use a supported CPython version ({supported}) or add a matching wheel under "
            "`tools/imde/wheels`."
        )
    return "Install Python curses support for your platform, then rerun `imde doctor`."


def _platform_command_hints(ctx: Context) -> dict[str, list[str]]:
    env_var = ctx.manifest.toolchain_env_var
    cmake_min = ctx.manifest.cmake_supported_version_text
    if sys.platform.startswith("win"):
        return {
            "cmake": [
                "IMDE repairs missing CMake automatically. If the download failed, "
                f"check the reported error and rerun `imde doctor`; otherwise install "
                f"CMake >= {cmake_min} manually."
            ],
            "ninja": [
                "IMDE repairs missing Ninja automatically. If the download failed, "
                "check the reported error and rerun `imde doctor`; otherwise install "
                "Ninja manually."
            ],
            "toolchain": [
                "IMDE repairs missing or mismatched cross toolchains automatically. "
                "If the download failed, check the reported error and rerun `imde doctor`.",
                f"A private toolchain can be selected with `{env_var}`.",
            ],
        }
    if sys.platform == "darwin":
        return {
            "cmake": [
                "IMDE repairs missing CMake automatically. If the download failed, "
                f"check the reported error and rerun `imde doctor`; otherwise install "
                f"CMake >= {cmake_min} manually."
            ],
            "ninja": [
                "IMDE repairs missing Ninja automatically. If the download failed, "
                "check the reported error and rerun `imde doctor`; otherwise install "
                "Ninja manually."
            ],
            "toolchain": [
                "IMDE repairs missing or mismatched cross toolchains automatically "
                "when a macOS package is configured.",
                f"A private toolchain can be selected with `{env_var}`.",
            ],
        }
    return {
        "cmake": [
            "IMDE repairs missing CMake automatically. If the download failed, "
            f"check the reported error and rerun `imde doctor`; otherwise install "
            f"CMake >= {cmake_min} manually."
        ],
        "ninja": [
            "IMDE repairs missing Ninja automatically. If the download failed, "
            "check the reported error and rerun `imde doctor`; otherwise install "
            "Ninja manually."
        ],
        "toolchain": [
            "IMDE repairs missing or mismatched cross toolchains automatically. "
            "If the download failed, check the reported error and rerun `imde doctor`.",
            f"A private toolchain can be selected with `{env_var}`.",
        ],
    }


def cmd_doctor(ctx: Context, _args: argparse.Namespace) -> int:
    formatter = OutputFormatter()
    checks: dict[str, dict[str, Any]] = {}
    problems: list[str] = []
    warnings: list[str] = []
    manual_actions: list[str] = []
    auto_ready: list[str] = []
    info_notes: list[str] = []
    grouped_manual_actions: dict[str, list[str]] = {}
    grouped_auto_ready: dict[str, list[str]] = {}
    grouped_info: dict[str, list[str]] = {}
    platform_hints = _platform_command_hints(ctx)

    def add_grouped(target: dict[str, list[str]], key: str, message: str) -> None:
        target.setdefault(key, [])
        if message not in target[key]:
            target[key].append(message)

    def add_manual(code: str, category: str, steps: list[str]) -> None:
        for step in steps:
            if step not in manual_actions:
                manual_actions.append(step)
            add_grouped(grouped_manual_actions, category, step)

    bootstrap_status = get_bootstrap_status(ctx)
    if bootstrap_status.bundled_ready:
        for item in bootstrap_status.bundled_ready:
            message = f"Bundled dependency ready: {item}"
            auto_ready.append(message)
            add_grouped(grouped_auto_ready, "bootstrap", message)
    if bootstrap_status.ninja_ready and bootstrap_status.ninja_path:
        message = f"Ninja ready: {bootstrap_status.ninja_path}"
        auto_ready.append(message)
        add_grouped(grouped_auto_ready, "ninja", message)
    if bootstrap_status.cmake_ready and bootstrap_status.cmake_path:
        message = f"CMake ready: {bootstrap_status.cmake_path}"
        auto_ready.append(message)
        add_grouped(grouped_auto_ready, "cmake", message)
    if bootstrap_status.bundled_missing:
        for item in bootstrap_status.bundled_missing:
            message = f"Bundled dependency configured but not currently matched: {item}"
            info_notes.append(message)
            add_grouped(grouped_info, "bootstrap", message)
            # Add actionable remediation for each missing bundled dep
            for bundle in ctx.manifest.bundled_python_wheels:
                bundle_id = str(bundle.get("id", "")).strip()
                if bundle_id != item:
                    continue
                wheel_dir = ctx.project_dir / str(bundle.get("wheelDir", ""))
                prefix = str(bundle.get("packagePrefix", "")).strip()
                if wheel_dir.is_dir():
                    available: list[str] = []
                    for wheel in sorted(wheel_dir.glob("*.whl")):
                        parsed = _parse_wheel_tags(wheel.name)
                        if parsed["valid"]:
                            py_tags = ", ".join(parsed["python_tags"])
                            available.append(f"{wheel.name} (python: {py_tags})")
                        elif wheel.name.lower().startswith(prefix.lower()):
                            available.append(wheel.name)
                    if available:
                        step = (
                            f"For `{bundle_id}`, available wheels: {'; '.join(available)}. "
                            f"Use a Python version matching one of these wheels."
                        )
                    else:
                        py_ver = f"{sys.version_info.major}.{sys.version_info.minor}"
                        step = (
                            f"For `{bundle_id}`, no wheels found in `{wheel_dir}`. "
                            f"Add a matching wheel for Python {py_ver}."
                        )
                else:
                    step = (
                        f"For `{bundle_id}`, wheel directory not found: `{wheel_dir}`. "
                        f"Add a matching wheel for Python {sys.version_info.major}.{sys.version_info.minor}."
                    )
                manual_actions.append(step)
                add_grouped(grouped_manual_actions, "bootstrap", step)

    if not ctx.project_dir.is_dir():
        raise CLIError(f"Project directory not found: {ctx.project_dir}")
    if not (ctx.project_dir / "CMakeLists.txt").is_file():
        raise CLIError(f"Not a valid project directory: {ctx.project_dir}")

    workspace_status = inspect_source_workspace(ctx.project_dir, ctx.dot_config)
    checks["workspace"] = workspace_status
    workspace_projects = workspace_status["projects"]

    # Repo only enables optional revision comparison. Standalone SDK checkouts
    # and hosts without the Repo launcher are supported without warnings.
    if workspace_status["repoWorkspace"] and workspace_status["manifestStatus"] != "ok":
        item = (
            "Repo manifest revision comparison is unavailable; "
            "the SDK can still be built and used normally."
        )
        info_notes.append(item)
        add_grouped(grouped_info, "workspace", item)
    elif workspace_status["workspaceMode"] in {"git", "directory"}:
        item = (
            f"Standalone {workspace_status['workspaceMode']} source layout detected; "
            "Repo Manifest revision comparison is not available."
        )
        info_notes.append(item)
        add_grouped(grouped_info, "workspace", item)
    elif not workspace_status["repoWorkspace"]:
        item = "Standalone source layout detected; Repo metadata is not required."
        info_notes.append(item)
        add_grouped(grouped_info, "workspace", item)

    optional_missing = set(workspace_status.get("optionalMissing", []))
    reported_missing_projects: list[str] = []
    for key in workspace_status["missing"]:
        if key in optional_missing:
            continue
        path = workspace_projects[key]["path"]
        if key in workspace_status["requiredMissing"]:
            item = f"Required {key} repository is missing: {path}"
            problems.append(item)
        else:
            continue
        reported_missing_projects.append(key)

    if reported_missing_projects:
        add_manual(
            "sync_sources",
            "workspace",
            [
                f"Required source repositories are not checked out: "
                f"{', '.join(reported_missing_projects)}. "
                "Run `repo sync -d` from the Repo workspace root."
            ],
        )

    for key in workspace_status["mismatched"]:
        status = workspace_projects[key]
        item = (
            f"Source revision mismatch for {key}: HEAD {status['head']} does not match "
            f"Manifest revision {status['expectedRevision']}."
        )
        problems.append(item)
        add_manual(
            "sync_sources",
            "workspace",
            ["Commit or stash local work, then run `repo sync -d` from the Repo workspace root."],
        )

    python_ok = True
    checks["python"] = {
        "ok": python_ok,
        "path": sys.executable,
        "version": sys.version.split()[0],
    }

    path_cmake = _which("cmake")
    cmake_path_value = get_cmake_path(ctx)
    cmake_ok = cmake_path_value is not None
    cmake_too_old = (
        not cmake_ok
        and path_cmake is not None
        and (get_cmake_version(path_cmake) or (999, 999, 999))
        < ctx.manifest.cmake_min_version
    )
    cmake_version = ""
    if cmake_ok:
        try:
            cp = _run(
                [cmake_path_value, "--version"],
                cwd=ctx.project_dir,
                capture=True,
                verbose=ctx.verbose,
            )
            cmake_version = cp.stdout.splitlines()[0] if cp.stdout else ""
            parsed_version = get_cmake_version(cmake_path_value)
            minimum = ctx.manifest.cmake_min_version
            cmake_too_old = parsed_version is not None and parsed_version < minimum
            cmake_ok = cmake_version_supported(parsed_version, minimum)
        except subprocess.CalledProcessError:
            cmake_ok = False
    checks["cmake"] = {
        "ok": cmake_ok,
        "path": cmake_path_value,
        "version": cmake_version,
        "tooOld": cmake_too_old,
    }
    if not cmake_ok:
        problems.append("cmake version too old" if cmake_too_old else "cmake not found or unusable")
        for item in platform_hints["cmake"]:
            manual_actions.append(item)
            add_grouped(grouped_manual_actions, "cmake", item)

    if ctx.use_preset:
        try:
            presets = _load_presets(ctx)
            configure_ok = _preset_exists(presets, "configure", ctx.configure_preset)
            build_ok = _preset_exists(presets, "build", ctx.build_preset)
            configure_generator = ""
            configure_preset = _find_named_preset(presets, "configure", ctx.configure_preset)
            if isinstance(configure_preset, dict):
                raw_generator = configure_preset.get("generator")
                if isinstance(raw_generator, str):
                    configure_generator = raw_generator

            checks["presets"] = {
                "ok": configure_ok and build_ok,
                "file": str(ctx.presets_file),
                "configurePreset": {"name": ctx.configure_preset, "ok": configure_ok},
                "buildPreset": {"name": ctx.build_preset, "ok": build_ok},
                "configureGenerator": configure_generator if configure_generator else None,
            }
            if not configure_ok:
                problems.append(f"configure preset not found: {ctx.configure_preset}")
            if not build_ok:
                problems.append(f"build preset not found: {ctx.build_preset}")

            if configure_generator and configure_generator != "Ninja":
                problems.append(
                    f"preset uses unsupported generator '{configure_generator}'. Only Ninja is supported."
                )
                item = "Update CMakePresets.json to use 'generator': 'Ninja', then rerun `imde doctor`."
                manual_actions.append(item)
                add_grouped(grouped_manual_actions, "buildTool", item)
        except CLIError as exc:
            checks["presets"] = {"ok": False, "error": str(exc)}
            problems.append(str(exc))
            item = "Fix or regenerate `CMakePresets.json`, then rerun `imde doctor`."
            manual_actions.append(item)
            add_grouped(grouped_manual_actions, "cmakePresets", item)
    else:
        generator = ctx.generator or _pick_default_generator(ctx)
        checks["generator"] = {"ok": True, "value": generator}

    menuconfig_cmd = _find_menuconfig_command(ctx)
    menuconfig_ok = menuconfig_cmd is not None
    menuconfig_path = " ".join(menuconfig_cmd) if menuconfig_cmd else None
    checks["menuconfig"] = {"ok": menuconfig_ok, "path": menuconfig_path}
    if not menuconfig_ok:
        problems.append("menuconfig frontend not found")
        item = _menuconfig_recommendation(ctx)
        manual_actions.append(item)
        add_grouped(grouped_manual_actions, "menuconfig", item)

    ninja_path = _which("ninja") or _which("ninja.exe")
    if ninja_path is not None and not _ninja_binary_usable(Path(ninja_path)):
        ninja_path = None
    if ninja_path is None and bootstrap_status.ninja_path:
        ninja_path = bootstrap_status.ninja_path
    checks["ninja"] = {
        "ok": ninja_path is not None,
        "path": ninja_path,
    }
    if ninja_path is None:
        problems.append("ninja not found")
        # Check if ninja auto-injection is possible (has URL template)
        if ctx.manifest.ninja_url_template:
            add_manual(
                "install_ninja",
                "ninja",
                [
                    "IMDE attempted to install Ninja automatically. If the download failed, "
                    "check the reported error and rerun `imde doctor`.",
                    "Or place a working `ninja` executable on PATH manually.",
                ],
            )
        else:
            add_manual(
                "install_ninja",
                "ninja",
                [
                    "No ninja download source configured in manifest. Place a working `ninja` executable on PATH manually.",
                ],
            )

    toolchain_bin = (ctx.toolchain_root / "bin") if ctx.toolchain_root else None
    tool_names = [
        f"{ctx.manifest.compiler_prefix}-gcc",
        f"{ctx.manifest.compiler_prefix}-objcopy",
        f"{ctx.manifest.compiler_prefix}-objdump",
        f"{ctx.manifest.compiler_prefix}-size",
    ]
    tool_results: dict[str, Any] = {}
    for name in tool_names:
        extra = [toolchain_bin] if toolchain_bin and toolchain_bin.is_dir() else None
        path = _which(name, extra)
        ok = path is not None
        tool_results[name] = {"ok": ok, "path": path}
        if not ok:
            problems.append(f"{name} not found")
    if not all(v["ok"] for v in tool_results.values()):
        if getattr(ctx, "toolchain_explicit", False) and ctx.toolchain_root is not None:
            missing_compilers = [
                name for name, result in tool_results.items() if not result["ok"]
            ]
            item = (
                f"Missing cross-toolchain tool(s) in `{ctx.toolchain_root}`: "
                f"{', '.join(missing_compilers)}. Update the private toolchain or "
                f"change `{ctx.manifest.toolchain_env_var}` / `--toolchain-root`; "
                "IMDE will not replace an explicitly selected toolchain."
            )
            manual_actions.append(item)
            add_grouped(grouped_manual_actions, "toolchain", item)
        else:
            for item in platform_hints["toolchain"]:
                manual_actions.append(item)
                add_grouped(grouped_manual_actions, "toolchain", item)
    package_platform_key = ctx.manifest.toolchain_platform_key(ctx.platform_key)
    required_toolchain_version = ctx.manifest.toolchain_version(package_platform_key)
    installed_toolchain_version: str | None = None
    has_toolchain_compiler = False
    if ctx.toolchain_root is not None and ctx.toolchain_root.is_dir():
        compiler_name = f"{ctx.manifest.compiler_prefix}-gcc"
        if ctx.platform_key == "windows":
            compiler_name = f"{compiler_name}.exe"
        compiler_path = ctx.toolchain_root / "bin" / compiler_name
        has_toolchain_compiler = compiler_path.is_file()
        if has_toolchain_compiler:
            installed_toolchain_version = _detect_installed_version(
                ctx.toolchain_root, package_platform_key
            )
    if (
        has_toolchain_compiler
        and required_toolchain_version
        and installed_toolchain_version != required_toolchain_version
    ):
        warn = (
            f"Toolchain version {installed_toolchain_version or 'unknown'} installed, "
            f"manifest requires {required_toolchain_version}."
        )
        checks["toolchain"] = {
            "ok": False,
            "root": str(ctx.toolchain_root) if ctx.toolchain_root else None,
            "installedVersion": installed_toolchain_version,
            "requiredVersion": required_toolchain_version,
        }
        problems.append(warn)
        add_grouped(grouped_info, "toolchain", warn)
        if getattr(ctx, "toolchain_explicit", False) and ctx.toolchain_root is not None:
            info = (
                f"Update the private toolchain at `{ctx.toolchain_root}` or change "
                f"`{ctx.manifest.toolchain_env_var}` / `--toolchain-root`. "
                "IMDE will not automatically replace an explicitly selected toolchain."
            )
        else:
            info = (
                "IMDE automatically replaces a mismatched managed toolchain on the next "
                "`imde doctor` or build command. If download failed, check the reported error."
            )
        manual_actions.append(info)
        add_grouped(grouped_manual_actions, "toolchain", info)
    cached_toolchain = _read_cached_toolchain_root(ctx.cmake_cache, ctx.manifest.toolchain_env_var)
    if (
        cached_toolchain is not None
        and ctx.toolchain_root is not None
        and cached_toolchain != ctx.toolchain_root.resolve()
    ):
        warn = (
            f"CMakeCache toolchain ({cached_toolchain}) differs from detected toolchain "
            f"({ctx.toolchain_root}). Run 'imde configure --fresh' to update."
        )
        warnings.append(warn)
        add_grouped(grouped_info, "toolchain", warn)
        info = f"CMake cache uses a different toolchain root: {cached_toolchain}"
        info_notes.append(info)
        add_grouped(grouped_info, "toolchain", info)

    if "toolchain" not in checks:
        checks["toolchain"] = {
            "ok": all(v["ok"] for v in tool_results.values())
            and (
                not required_toolchain_version
                or installed_toolchain_version == required_toolchain_version
            ),
            "root": str(ctx.toolchain_root) if ctx.toolchain_root else None,
            "cachedRoot": str(cached_toolchain) if cached_toolchain else None,
            "installedVersion": installed_toolchain_version,
            "requiredVersion": required_toolchain_version,
            "tools": tool_results,
        }
    else:
        checks["toolchain"].update(
            {
                "cachedRoot": str(cached_toolchain) if cached_toolchain else None,
                "tools": tool_results,
            }
        )

    toolchain_ready = bool(checks.get("toolchain", {}).get("ok", False))
    session_environment = managed_session_environment(
        ctx, toolchain_ready=toolchain_ready
    )
    result = {
        "ok": not problems,
        "version": IMDE_VERSION,
        "releaseDate": IMDE_RELEASE_DATE,
        "platform": bootstrap_status.platform,
        "projectDir": str(ctx.project_dir),
        "buildDir": str(ctx.build_dir),
        "checks": checks,
        "problems": problems,
        "warnings": warnings,
        "autoReady": auto_ready,
        "manualActions": manual_actions,
        "infoNotes": info_notes,
        "groups": {
            "autoReady": grouped_auto_ready,
            "manualActions": grouped_manual_actions,
            "info": grouped_info,
        },
        "structuredGroups": {
            "autoReady": [
                {
                    "category": category,
                    "message": message,
                }
                for category, messages in grouped_auto_ready.items()
                for message in messages
            ],
            "manualActions": [
                {
                    "category": category,
                    "platform": bootstrap_status.platform,
                    "steps": messages,
                }
                for category, messages in grouped_manual_actions.items()
            ],
            "info": [
                {
                    "category": category,
                    "message": message,
                }
                for category, messages in grouped_info.items()
                for message in messages
            ],
        },
        "sessionEnvironment": session_environment,
        "hostContract": {
            "python": ">=3.10",
            "cmake": f">={ctx.manifest.cmake_supported_version_text}",
            "ninja": "available",
            "crossToolchain": ctx.manifest.toolchain_version(package_platform_key),
            "persistence": "none",
            "currentShellActivation": "env-entrypoint",
        },
    }
    if ctx.json_output:
        _print_json(result)
    else:
        _print_doctor_text(ctx, checks, bootstrap_status, problems, warnings, auto_ready, manual_actions, info_notes)
    return 0 if not problems else 2


def _print_doctor_text(
    ctx: Context,
    checks: dict[str, dict[str, Any]],
    bs: Any,  # BootstrapStatus
    problems: list[str],
    warnings: list[str],
    auto_ready: list[str],
    manual_actions: list[str],
    info_notes: list[str],
) -> None:
    f = OutputFormatter()

    # ---- Load logo (base64-embedded, no external file) ----
    from logo_data import get_logo
    logo_lines = get_logo().split("\n")
    logo_width = max(_visible_width(l.rstrip()) for l in logo_lines) if logo_lines else 40
    ver_raw = IMDE_VERSION_LABEL
    ver_pad = max((logo_width - _visible_width(ver_raw)) // 2, 0)
    logo_lines.append("")
    logo_lines.append(" " * ver_pad + ver_raw)

    # ---- Build right-side lines (all checks) ----
    right_lines: list[str] = []
    right_lines.append(f"  {f.bold('Platform')}   {bs.platform}")
    right_lines.append(f"  {f.bold('Project')}    {ctx.project_dir.name}")
    right_lines.append(f"  {f.bold('Build dir')}  {ctx.build_dir.name}")
    # Consistent label and version widths
    LABEL_W = 10
    VER_W = 8  # version column: "3.14.4", "r1.0.3", etc.
    def _row_v(ok: bool, label: str, ver: str, detail: str = "") -> str:
        icon = f.check(ok)
        suffix = f"{ver.ljust(VER_W)} {detail}".rstrip()
        return f"  {icon} {label.ljust(LABEL_W)} {suffix}"

    workspace_ok = checks.get("workspace", {}).get("ok", False)
    workspace_data = checks.get("workspace", {})
    workspace_mode = str(workspace_data.get("workspaceMode", "not detected"))
    right_lines.append(_row_v(workspace_ok, "Workspace", "", workspace_mode))
    right_lines.append("")

    if bs.first_run_notified:
        right_lines.append(_row_v(True, "Bootstrap", "", f.dim("initialized")))
    else:
        right_lines.append(_row_v(False, "Bootstrap", "", f.warn("not yet run")))
    py_ver = checks.get("python", {}).get("version", "?")
    right_lines.append(_row_v(True, "Python", py_ver))

    cmake_ver = checks.get("cmake", {}).get("version", "")
    cmake_path = checks.get("cmake", {}).get("path", "")
    cmake_ok = checks.get("cmake", {}).get("ok", False)
    if cmake_ok and cmake_ver:
        ver = cmake_ver.split()[-1] if cmake_ver else "?"
        right_lines.append(_row_v(True, "CMake", ver))
    else:
        cmake_label = "version too low" if checks.get("cmake", {}).get("tooOld") else "not found"
        right_lines.append(_row_v(False, "CMake", "", f.fail(cmake_label)))

    ninja_ok = checks.get("ninja", {}).get("ok", False)
    if ninja_ok:
        ninja_version = ""
        try:
            ninja_cmd = checks.get("ninja", {}).get("path")
            cp = subprocess.run(
                [ninja_cmd, "--version"] if ninja_cmd else ["ninja", "--version"],
                capture_output=True,
                text=True,
                timeout=10,
                check=False,
            )
            ninja_version = cp.stdout.strip().splitlines()[0]
        except (OSError, subprocess.SubprocessError, IndexError):
            pass
        right_lines.append(
            _row_v(True, "Ninja", ninja_version, f.dim("ready"))
        )
    else:
        right_lines.append(_row_v(False, "Ninja", "", f.fail("not found")))

    toolchain_ok = checks.get("toolchain", {}).get("ok", False)
    toolchain_root = checks.get("toolchain", {}).get("root", "")
    toolchain_ver = checks.get("toolchain", {}).get("installedVersion", "")
    if toolchain_ok:
        right_lines.append(_row_v(True, "Toolchain", toolchain_ver or ""))
    else:
        toolchain_required = checks.get("toolchain", {}).get("requiredVersion")
        toolchain_label = (
            "version mismatch"
            if toolchain_ver and toolchain_required
            else "not found"
        )
        right_lines.append(_row_v(False, "Toolchain", "", f.fail(toolchain_label)))

    menuconfig_ok = checks.get("menuconfig", {}).get("ok", False)
    mc_path = checks.get("menuconfig", {}).get("path", "")
    if menuconfig_ok:
        right_lines.append(_row_v(True, "Menuconfig", "", f.dim("ready")))
    else:
        right_lines.append(_row_v(False, "Menuconfig", "", f.warn("not available")))
    presets_ok = checks.get("presets", {}).get("ok", False)
    if ctx.use_preset:
        right_lines.append(_row_v(presets_ok, "Presets", "", f"{ctx.configure_preset} / {ctx.build_preset}"))
    else:
        gen = checks.get("generator", {}).get("value", "Ninja")
        right_lines.append(_row_v(True, "Generator", "", gen))

    # ---- Summary ----
    ok_count = sum([
        True,  # python
        workspace_ok,
        cmake_ok,
        ninja_ok,
        toolchain_ok,
        menuconfig_ok,
        checks.get("presets", checks.get("generator", {})).get("ok", True),
        bs.first_run_notified,  # bootstrap
    ])
    total = 8
    right_lines.append("")
    if ok_count == total:
        right_lines.append(f"  {f.ok('All')} {total} checks passed")
    else:
        right_lines.append(f"  {f.warn(f'{ok_count}/{total}')} checks passed")

    # ---- Responsive summary: logo and short status columns, paths below ----
    imde_color = "\033[38;2;0;0;128m"
    logo_reset = "\033[0m"

    logo_w = max(_visible_width(l.rstrip()) for l in logo_lines) if logo_lines else 0

    def _colorize_logo_row(raw: str) -> str:
        return f"{imde_color}{raw.ljust(logo_w)}{logo_reset}"
    right_width = max((_visible_width(line) for line in right_lines), default=0)
    terminal_width = shutil.get_terminal_size(fallback=(120, 24)).columns
    use_side_by_side = terminal_width >= logo_w + right_width + 4

    if not use_side_by_side:
        if terminal_width >= logo_w + 4:
            for raw in logo_lines:
                print(f"  {_colorize_logo_row(raw)}")
        else:
            print(f"  {f.bold('IMDE')}")
            print(f"  {f.dim(IMDE_VERSION_LABEL)}")
        f.blank()
        for line in right_lines:
            print(line)
        f.blank()

    # ---- Side-by-side layout ----
    logo_offset = max((len(right_lines) - len(logo_lines)) // 2, 0)
    total_rows = max(len(right_lines), len(logo_lines) + logo_offset)
    if use_side_by_side:
        for i in range(total_rows):
            # Center the logo block in the left gutter while keeping the
            # status matrix anchored to the top of the right column.
            left_idx = i - logo_offset
            if 0 <= left_idx < len(logo_lines):
                left = f"  {_colorize_logo_row(logo_lines[left_idx])} "
            else:
                left = " " * (logo_w + 3)
            right = right_lines[i] if i < len(right_lines) else ""
            print(f"{left} {right}")

    # ---- Detailed paths are printed outside the matrix to avoid wrapping it ----
    path_limit = max(24, terminal_width - 18)
    path_rows = [
        ("Workspace", workspace_data.get("workspaceRoot") or workspace_mode),
        ("Project", ctx.project_dir),
        ("Build dir", ctx.build_dir),
        ("Python", checks.get("python", {}).get("path", "-")),
        ("CMake", checks.get("cmake", {}).get("path", "-")),
        ("Ninja", checks.get("ninja", {}).get("path", "-")),
        ("Toolchain", checks.get("toolchain", {}).get("root", "-")),
        ("Menuconfig", checks.get("menuconfig", {}).get("path", "-")),
    ]
    f.blank()
    print(f"  {f.bold('Paths')}")
    for label, value in path_rows:
        display = _shorten_path(value or "-", path_limit)
        print(f"  {label:<11} {f.dim(display)}")

    # ---- Problems / warnings below ----
    if problems:
        f.blank()
        print(f"  {f.fail('Problems:')}", file=f.file)
        for item in problems:
            f.item(item, level="error")
    if warnings:
        f.blank()
        print(f"  {f.warn('Warnings:')}", file=f.file)
        for item in warnings:
            f.item(item, level="warn")
    if manual_actions:
        f.blank()
        print(f"  {f.warn('To resolve:')}", file=f.file)
        for item in manual_actions:
            f.item(f"→ {item}")
    f.blank()
