"""First-run bootstrap helpers for IMDE."""

from __future__ import annotations

import json
import os
import re
import subprocess
import shutil
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from bootstrap_wheels import (
    extension_tag as _extension_tag,
    parse_wheel_tags as _parse_wheel_tags,
    is_relative_to as _is_relative_to,
    safe_extract_zip as _safe_extract_zip,
    safe_extract_tar as _safe_extract_tar,
    safe_extract_archive as _safe_extract_archive,
    clear_quarantine as _clear_quarantine,
    adhoc_sign_binaries as _adhoc_sign_binaries,
    make_executable as _make_executable,
    find_binary_in_dir as _find_binary_in_dir,
    current_python_tags as _current_python_tags,
    bundle_matches_current_python as _bundle_matches_current_python,
    find_matching_wheel as _find_matching_wheel,
    format_bundle_mismatch_message as _format_bundle_mismatch_message,
)
from context import CLIError, Context, detect_platform
from manifest import platform_dict_get, platform_matches
from setup_toolchain import (
    SetupError,
    _fix_toolchain_permissions,
    download_with_progress,
    format_toolchain_env_snippet,
)


def _bootstrap_state_path(ctx: Context) -> Path:
    return ctx.project_dir / ctx.manifest.bootstrap_state_dir / "bootstrap-state.json"


def _load_bootstrap_state(state_path: Path) -> dict[str, object]:
    try:
        raw = json.loads(state_path.read_text(encoding="utf-8"))
    except (FileNotFoundError, json.JSONDecodeError, OSError):
        return {}
    return raw if isinstance(raw, dict) else {}


def _save_bootstrap_state(state_path: Path, state: dict[str, object]) -> None:
    state_path.parent.mkdir(parents=True, exist_ok=True)
    state_path.write_text(json.dumps(state, indent=2, ensure_ascii=False), encoding="utf-8")


def _toolchain_env_files_dir(ctx: Context) -> Path:
    return ctx.project_dir / "tools" / "imde"


def _refresh_toolchain_env_files(ctx: Context) -> list[str]:
    if ctx.toolchain_root is None:
        return []

    adapter_dir = _toolchain_env_files_dir(ctx)
    adapter_dir.mkdir(parents=True, exist_ok=True)
    env_var = ctx.manifest.toolchain_env_var
    sh_path = adapter_dir / ".toolchain_env.sh"
    ps_path = adapter_dir / ".toolchain_env.ps1"
    sh_content = format_toolchain_env_snippet("bash", ctx.toolchain_root, env_var) + "\n"
    ps_content = format_toolchain_env_snippet("powershell", ctx.toolchain_root, env_var) + "\n"
    messages: list[str] = []

    current_sh = sh_path.read_text(encoding="utf-8") if sh_path.is_file() else None
    if current_sh != sh_content:
        sh_path.write_text(sh_content, encoding="utf-8")
        messages.append("Updated shell toolchain environment snippet.")

    current_ps = ps_path.read_text(encoding="utf-8") if ps_path.is_file() else None
    if current_ps != ps_content:
        ps_path.write_text(ps_content, encoding="utf-8")
        messages.append("Updated shell toolchain environment snippet.")

    return list(dict.fromkeys(messages))


def _ninja_env_paths(ctx: Context) -> tuple[Path, Path]:
    adapter_dir = _toolchain_env_files_dir(ctx)
    return adapter_dir / ".ninja_env.sh", adapter_dir / ".ninja_env.ps1"


def _cmake_env_paths(ctx: Context) -> tuple[Path, Path]:
    adapter_dir = _toolchain_env_files_dir(ctx)
    return adapter_dir / ".cmake_env.sh", adapter_dir / ".cmake_env.ps1"


def _refresh_ninja_env_files(ctx: Context) -> list[str]:
    ninja_binary = ctx.ninja_binary
    if ninja_binary is None:
        return []

    sh_path, ps_path = _ninja_env_paths(ctx)
    parent_dir = str(ninja_binary.parent)
    sh_content = f'export PATH="{parent_dir}:$PATH"\n'
    ps_content = f'$env:PATH = "{parent_dir};" + $env:PATH\n'
    messages: list[str] = []

    current_sh = sh_path.read_text(encoding="utf-8") if sh_path.is_file() else None
    if current_sh != sh_content:
        sh_path.write_text(sh_content, encoding="utf-8")
        messages.append("Updated shell Ninja environment snippet.")

    current_ps = ps_path.read_text(encoding="utf-8") if ps_path.is_file() else None
    if current_ps != ps_content:
        ps_path.write_text(ps_content, encoding="utf-8")
        messages.append("Updated shell Ninja environment snippet.")

    path_env = os.environ.get("PATH", "")
    if parent_dir not in path_env.split(os.pathsep):
        os.environ["PATH"] = f"{parent_dir}{os.pathsep}{path_env}"
    return list(dict.fromkeys(messages))


def _refresh_cmake_env_files(ctx: Context) -> list[str]:
    cmake_binary = ctx.cmake_binary
    if cmake_binary is None:
        return []

    sh_path, ps_path = _cmake_env_paths(ctx)
    parent_dir = str(cmake_binary.parent)
    sh_content = f'export PATH="{parent_dir}:$PATH"\n'
    ps_content = f'$env:PATH = "{parent_dir};" + $env:PATH\n'
    messages: list[str] = []

    current_sh = sh_path.read_text(encoding="utf-8") if sh_path.is_file() else None
    if current_sh != sh_content:
        sh_path.write_text(sh_content, encoding="utf-8")
        messages.append("Updated shell CMake environment snippet.")

    current_ps = ps_path.read_text(encoding="utf-8") if ps_path.is_file() else None
    if current_ps != ps_content:
        ps_path.write_text(ps_content, encoding="utf-8")
        messages.append("Updated shell CMake environment snippet.")

    path_env = os.environ.get("PATH", "")
    if parent_dir not in path_env.split(os.pathsep):
        os.environ["PATH"] = f"{parent_dir}{os.pathsep}{path_env}"
    return list(dict.fromkeys(messages))

CMAKE_MIN_VERSION = (3, 20)

def _parse_cmake_version(output: str) -> tuple[int, int, int] | None:
    match = re.search(r"cmake version (\d+)\.(\d+)(?:\.(\d+))?", output)
    if match is None:
        return None
    return (int(match.group(1)), int(match.group(2)), int(match.group(3) or 0))

def _cmake_version(path: str | None) -> tuple[int, int, int] | None:
    if not path:
        return None
    try:
        cp = subprocess.run([path, "--version"], capture_output=True, text=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return None
    return _parse_cmake_version(cp.stdout)

def _cmake_usable(path: str | None) -> bool:
    version = _cmake_version(path)
    return version is not None and version[:2] >= CMAKE_MIN_VERSION

@dataclass(frozen=True)
class BootstrapStatus:
    platform: str
    bundled_ready: list[str]
    bundled_missing: list[str]
    shell_env_ready: bool
    shell_env_files: list[str]
    cmake_ready: bool
    cmake_path: str | None
    ninja_ready: bool
    ninja_path: str | None
    first_run_notified: bool


def get_bootstrap_status(ctx: Context) -> BootstrapStatus:
    platform_key = detect_platform()
    state = _load_bootstrap_state(_bootstrap_state_path(ctx))
    installed_bundles = state.get("installedBundles", {})
    if not isinstance(installed_bundles, dict):
        installed_bundles = {}

    bundled_ready: list[str] = []
    bundled_missing: list[str] = []
    for bundle in ctx.manifest.bundled_python_wheels:
        bundle_id = str(bundle.get("id", "")).strip()
        platforms = bundle.get("platforms", [])
        if not bundle_id or not platform_matches(platform_key, platforms):
            continue
        if installed_bundles.get(bundle_id):
            bundled_ready.append(bundle_id)
            continue

        wheel_dir = ctx.project_dir / str(bundle.get("wheelDir", ""))
        prefix = str(bundle.get("packagePrefix", "")).strip()
        matched_wheel = _find_matching_wheel(wheel_dir, prefix)
        if matched_wheel is not None:
            bundled_ready.append(f"{bundle_id} (available: {matched_wheel.name})")
        else:
            bundled_missing.append(bundle_id)

    sh_path = _toolchain_env_files_dir(ctx) / ".toolchain_env.sh"
    ps_path = _toolchain_env_files_dir(ctx) / ".toolchain_env.ps1"
    shell_env_files: list[str] = []
    if sh_path.is_file():
        shell_env_files.append(str(sh_path.name))
    if ps_path.is_file():
        shell_env_files.append(str(ps_path.name))

    cmake_binary = ctx.cmake_binary
    cmake_ready = cmake_binary is not None
    cmake_path = str(cmake_binary) if cmake_binary is not None else None

    ninja_binary = ctx.ninja_binary
    ninja_ready = ninja_binary is not None
    ninja_path = str(ninja_binary) if ninja_binary is not None else None

    return BootstrapStatus(
        platform=platform_key,
        bundled_ready=bundled_ready,
        bundled_missing=bundled_missing,
        shell_env_ready=bool(shell_env_files),
        shell_env_files=shell_env_files,
        cmake_ready=cmake_ready,
        cmake_path=cmake_path,
        ninja_ready=ninja_ready,
        ninja_path=ninja_path,
        first_run_notified=bool(state.get("firstRunNotified")),
    )


def _ensure_cmake_ready(ctx: Context) -> list[str]:
    if _cmake_usable(shutil.which("cmake")):
        return []
    if ctx.cmake_binary is not None and _cmake_usable(str(ctx.cmake_binary)):
        return _refresh_cmake_env_files(ctx)

    platform_key = ctx.platform_key
    archive_name = ctx.manifest.cmake_package_name(platform_key)
    url_template = ctx.manifest.cmake_url_template
    if not url_template:
        return []

    target_dir = ctx.project_dir / ctx.manifest.cmake_default_dest_root / platform_key
    target_dir.mkdir(parents=True, exist_ok=True)

    archive_path = target_dir / archive_name
    url = url_template.format(platform=platform_key, archive_name=archive_name)

    try:
        download_with_progress(url, archive_path, sys.stderr)
        _safe_extract_archive(archive_path, target_dir)
        archive_path.unlink(missing_ok=True)
        _clear_quarantine(target_dir)
    except SetupError as exc:
        return [f"Failed to inject CMake automatically: {exc}"]
    except Exception as exc:  # noqa: BLE001
        return [f"Failed to inject CMake automatically: {exc}"]

    binary_name = ctx.manifest.cmake_binary_name(platform_key)
    found = _find_binary_in_dir(target_dir, binary_name)
    if found is None:
        return [f"Failed to locate cmake binary `{binary_name}` in extracted CMake archive."]

    # Fix permissions on ALL executables in the entire extracted tree (codesign resets them)
    for f in target_dir.rglob("*"):
        if f.is_file() and f.suffix == "":
            _make_executable(f)
    ctx.cmake_root = found.parent
    messages = [f"Injected CMake for platform `{platform_key}`."]
    messages.extend(_refresh_cmake_env_files(ctx))
    return messages


def ensure_cmake(ctx: Context) -> None:
    """Ensure cmake is available, auto-injecting if needed."""
    if _cmake_usable(shutil.which("cmake")):
        return
    if ctx.cmake_binary is not None and _cmake_usable(str(ctx.cmake_binary)):
        return
    msgs = _ensure_cmake_ready(ctx)
    cmake_path = shutil.which("cmake")
    if not _cmake_usable(cmake_path) and (
        ctx.cmake_binary is None or not _cmake_usable(str(ctx.cmake_binary))
    ):
        detail = msgs[0] if msgs else "download source unavailable or extraction failed"
        reason = "not found" if cmake_path is None else f"version below {'.'.join(map(str, CMAKE_MIN_VERSION))}"
        raise CLIError(f"CMake {reason}. IMDE auto-injection failed: {detail}")


def _ensure_ninja_ready(ctx: Context) -> list[str]:
    if shutil.which("ninja") is not None:
        return []
    if ctx.ninja_binary is not None:
        return _refresh_ninja_env_files(ctx)

    platform_key = ctx.platform_key
    archive_name = ctx.manifest.ninja_package_name(platform_key)
    url_template = ctx.manifest.ninja_url_template
    if not url_template:
        return []

    target_dir = ctx.project_dir / ctx.manifest.ninja_default_dest_root / platform_key
    target_dir.mkdir(parents=True, exist_ok=True)

    archive_path = target_dir / archive_name
    url = url_template.format(platform=platform_key, archive_name=archive_name)

    try:
        download_with_progress(url, archive_path, sys.stderr, ctx.manifest.ninja_sha256)
        _safe_extract_zip(archive_path, target_dir)
        archive_path.unlink(missing_ok=True)
        _clear_quarantine(target_dir)
        _make_executable(target_dir / ctx.manifest.ninja_binary_name(platform_key))
    except SetupError as exc:
        return [f"Failed to inject Ninja automatically: {exc}"]
    except Exception as exc:  # noqa: BLE001
        return [f"Failed to inject Ninja automatically: {exc}"]

    ctx.ninja_root = target_dir.resolve()
    messages = [f"Injected Ninja for platform `{platform_key}`."]
    messages.extend(_refresh_ninja_env_files(ctx))
    return messages


def ensure_ninja(ctx: Context) -> None:
    """Ensure ninja is available for preset-based builds, auto-injecting if needed."""
    if not ctx.use_preset:
        return
    if ctx.ninja_binary is not None or shutil.which("ninja") is not None:
        return
    msgs = _ensure_ninja_ready(ctx)
    if ctx.ninja_binary is None and shutil.which("ninja") is None:
        detail = msgs[0] if msgs else "download source unavailable or extraction failed"
        raise CLIError(f"Ninja is required but was not found. IMDE auto-injection failed: {detail}")


def _ensure_wheels_on_path(ctx: Context, installed_bundles: dict[str, object]) -> None:
    """Add injected wheel site-packages directories to sys.path."""
    for bundle in ctx.manifest.bundled_python_wheels:
        bundle_id = str(bundle.get("id", "")).strip()
        if not bundle_id or not installed_bundles.get(bundle_id):
            continue
        target_dir = ctx.project_dir / str(bundle.get("targetDir", "")) / _extension_tag()
        text = str(target_dir.resolve())
        if text not in sys.path:
            sys.path.insert(0, text)


def _fix_shebang_scripts(project_dir: Path) -> list[str]:
    """Fix shebang executable bits for IMDE-owned Python scripts only."""
    if os.name == "nt":
        return []
    imde_root = project_dir / "tools" / "imde"
    if not imde_root.is_dir():
        return []
    fixed: list[str] = []
    skip_parts = {".git", "__pycache__", "site-packages"}
    for script in imde_root.rglob("*.py"):
        if not script.is_file():
            continue
        relative_parts = script.relative_to(imde_root).parts
        if any(part in skip_parts for part in relative_parts):
            continue
        try:
            first_line = script.open(encoding="utf-8", errors="ignore").readline()
        except OSError:
            continue
        if not first_line.startswith("#!"):
            continue
        st = script.stat()
        if not (st.st_mode & 0o111):
            script.chmod(st.st_mode | 0o755)
            fixed.append(str(script.relative_to(project_dir)))
    return fixed


def _collect_missing_dependencies(ctx: Context) -> list[str]:
    """Determine what host-level dependencies are missing for a working build."""
    missing: list[str] = []
    if not _cmake_usable(shutil.which("cmake")) and (
        ctx.cmake_binary is None or not _cmake_usable(str(ctx.cmake_binary))
    ):
        missing.append("cmake")
    if ctx.toolchain_root is None:
        missing.append("cross-toolchain")
    if shutil.which("ninja") is None and ctx.ninja_binary is None:
        missing.append("ninja")
    return missing


def _auto_install_toolchain(ctx: Context) -> list[str]:
    """Install the manifest toolchain when no local toolchain is available."""
    setup_script = ctx.project_dir / "tools" / "imde" / "setup_toolchain.py"
    if not setup_script.is_file():
        return [f"Toolchain setup script not found: {setup_script}"]
    try:
        subprocess.run(
            [sys.executable, str(setup_script), "--repo-root", str(ctx.project_dir)],
            cwd=str(ctx.project_dir),
            check=True,
        )
    except (OSError, subprocess.CalledProcessError) as exc:
        return [f"Failed to download cross toolchain automatically: {exc}"]
    platform_key = ctx.platform_key
    installed = ctx.project_dir / ctx.manifest.default_toolchain_dest_root / ctx.manifest.toolchain_package_name(platform_key)
    if installed.is_dir():
        ctx.toolchain_root = installed.resolve()
        _fix_toolchain_permissions(ctx.toolchain_root)
        return [f"Installed cross toolchain for platform `{platform_key}`."]
    return ["Toolchain download completed but the installed directory was not found."]


def _build_first_run_messages(
    ctx: Context,
    platform_key: str,
    missing_deps: list[str],
    bundled_injected: list[str],
    bundled_failed: list[str],
) -> list[str]:
    """Build contextual first-run messages tied to actual missing items."""
    messages: list[str] = []

    for bundle_id in bundled_injected:
        messages.append(f"Injected bundled dependency: {bundle_id}.")

    py_ver = f"{sys.version_info.major}.{sys.version_info.minor}"
    for bundle_id in bundled_failed:
        messages.append(
            f"Bundled dependency `{bundle_id}` could not be injected. "
            f"Check that a matching wheel exists for Python {py_ver}."
        )

    if "cmake" in missing_deps:
        messages.append(
            "CMake was not found. IMDE will attempt to download it on first use."
        )

    if "cross-toolchain" in missing_deps:
        messages.append(
            f"Cross toolchain not detected. Run `imde setup-toolchain` to install it, "
            f"or set `{ctx.manifest.toolchain_env_var}` to an existing toolchain root."
        )

    if "ninja" in missing_deps:
        messages.append(
            "Ninja was not found. IMDE will attempt to download it on first use."
        )

    manifest_messages = platform_dict_get(ctx.manifest.bootstrap_messages, platform_key) or []
    for item in manifest_messages:
        if item not in messages:
            messages.append(item)

    return messages


def ensure_first_run_bootstrap(
    ctx: Context,
    command_name: str,
    *,
    emit_messages: bool = True,
) -> BootstrapStatus | None:
    if command_name in {"__complete", "sync-config", "pack-firmware", "setup-toolchain", "toolchain-bootstrap"}:
        return None

    platform_key = detect_platform()

    state_path = _bootstrap_state_path(ctx)
    state = _load_bootstrap_state(state_path)
    installed_bundles = state.get("installedBundles", {})
    if not isinstance(installed_bundles, dict):
        installed_bundles = {}

    bundled_injected: list[str] = []
    bundled_failed: list[str] = []

    # Consistently inject all configured bundles for this platform
    for bundle in ctx.manifest.bundled_python_wheels:
        bundle_id = str(bundle.get("id", "")).strip()
        platforms = bundle.get("platforms", [])
        if not bundle_id or not platform_matches(platform_key, platforms):
            continue
        if installed_bundles.get(bundle_id):
            continue

        wheel_dir = ctx.project_dir / str(bundle.get("wheelDir", ""))
        target_dir = ctx.project_dir / str(bundle.get("targetDir", "")) / _extension_tag()
        prefix = str(bundle.get("packagePrefix", "")).strip()
        if not wheel_dir.is_dir() or not prefix:
            bundled_failed.append(bundle_id)
            continue

        wheel = _find_matching_wheel(wheel_dir, prefix)
        if wheel is not None:
            target_dir.mkdir(parents=True, exist_ok=True)
            _safe_extract_zip(wheel, target_dir)
            installed_bundles[bundle_id] = {
                "wheel": wheel.name,
                "pythonTag": _extension_tag(),
            }
            message = str(bundle.get("message", "")).strip()
            if message:
                bundled_injected.append(f"{bundle_id}: {message}")
            else:
                bundled_injected.append(bundle_id)
        else:
            bundled_failed.append(bundle_id)

    # Ensure bundled wheel site-packages paths are on sys.path
    _ensure_wheels_on_path(ctx, installed_bundles)

    # Fix shebang scripts permission (common git clone across OS issue)
    fixed_scripts: list[str] = []
    if not state.get("scriptsFixedV2"):
        fixed_scripts = _fix_shebang_scripts(ctx.project_dir)
        if os.name == "nt":
            import subprocess as _sp
            try:
                _sp.run(["git", "config", "core.fileMode", "false"], cwd=str(ctx.project_dir),
                        check=False, capture_output=True)
            except Exception:
                pass
        state["scriptsFixedV2"] = True

    missing_deps = _collect_missing_dependencies(ctx)

    messages: list[str] = []

    if "cross-toolchain" in missing_deps:
        messages.extend(_auto_install_toolchain(ctx))
        if ctx.toolchain_root is not None:
            missing_deps = [item for item in missing_deps if item != "cross-toolchain"]
    if fixed_scripts:
        messages.append(f"Fixed execute permissions on {len(fixed_scripts)} script(s).")

    if not state.get("firstRunNotified"):
        messages.extend(
            _build_first_run_messages(
                ctx, platform_key, missing_deps, bundled_injected, bundled_failed
            )
        )
        state["firstRunNotified"] = True
    else:
        for bundle_id in bundled_injected:
            messages.append(f"Injected bundled dependency: {bundle_id}.")
        for bundle_id in bundled_failed:
            wheel_dir: Path | None = None
            prefix = ""
            for bundle in ctx.manifest.bundled_python_wheels:
                if str(bundle.get("id", "")).strip() == bundle_id:
                    wheel_dir = ctx.project_dir / str(bundle.get("wheelDir", ""))
                    prefix = str(bundle.get("packagePrefix", "")).strip()
                    break
            if wheel_dir is not None:
                messages.append(_format_bundle_mismatch_message(bundle_id, wheel_dir, prefix))
            else:
                messages.append(
                    f"Bundled dependency `{bundle_id}` is configured but no matching wheel "
                    f"was found for Python {sys.version_info.major}.{sys.version_info.minor}."
                )

    env_messages = _refresh_toolchain_env_files(ctx)
    messages.extend(env_messages)
    if ctx.toolchain_root is not None:
        _fix_toolchain_permissions(ctx.toolchain_root)
        state["toolchainEnvReady"] = True

    # Auto-inject cmake if needed, otherwise keep shell snippets in sync.
    if not _cmake_usable(shutil.which("cmake")) and (
        ctx.cmake_binary is None or not _cmake_usable(str(ctx.cmake_binary))
    ):
        cmake_msgs = _ensure_cmake_ready(ctx)
        messages.extend(cmake_msgs)
    else:
        messages.extend(_refresh_cmake_env_files(ctx))
    if _cmake_usable(shutil.which("cmake")) or (ctx.cmake_binary is not None and _cmake_usable(str(ctx.cmake_binary))):
        state["cmakeReady"] = True

    # Auto-inject ninja if needed, otherwise keep shell snippets in sync.
    if (ctx.ninja_binary is None) and (shutil.which("ninja") is None):
        ninja_messages = _ensure_ninja_ready(ctx)
        messages.extend(ninja_messages)
    else:
        messages.extend(_refresh_ninja_env_files(ctx))
    if ctx.ninja_binary is not None or shutil.which("ninja") is not None:
        state["ninjaReady"] = True

    if emit_messages and messages:
        print(f"\033[1m\033[38;2;0;0;128mIMDE bootstrap:\033[0m", file=sys.stderr)
        for item in messages:
            print(f"  \033[38;2;0;0;128m-\033[0m {item}", file=sys.stderr)

    state["installedBundles"] = installed_bundles
    _save_bootstrap_state(state_path, state)
    return get_bootstrap_status(ctx)
