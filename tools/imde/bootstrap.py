"""First-run bootstrap helpers for IMDE."""

from __future__ import annotations

import json
import ctypes
import contextlib
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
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
    _detect_installed_version,
    download_with_progress,
)
from version import IMDE_VERSION


# Commands that must not trigger the first-run repair path.
_BOOTSTRAP_SKIP_COMMANDS = frozenset(
    {
        "__complete",
        "sync-config",
        "pack-firmware",
        "setup-toolchain",
        "toolchain-bootstrap",
        "edit-spl",
    }
)

_HOST_TOOL_SETUP_COMMANDS = frozenset(
    {
        "doctor",
        "configure",
        "build",
        "menuconfig",
        "clean",
    }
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


_CMAKE_VERSION_RE = re.compile(
    r"^\s*cmake\s+version\s+(\d+)\.(\d+)(?:\.(\d+))?(?:[-+.]\S*)?\s*$",
    re.IGNORECASE | re.MULTILINE,
)


def _parse_cmake_version(output: str) -> tuple[int, int, int] | None:
    match = _CMAKE_VERSION_RE.search(output or "")
    if match is None:
        return None
    return (int(match.group(1)), int(match.group(2)), int(match.group(3) or 0))


def _cmake_min_version(ctx: Context) -> tuple[int, int, int]:
    return ctx.manifest.cmake_min_version


def _cmake_version_supported(
    version: tuple[int, int, int] | None,
    minimum: tuple[int, int, int],
) -> bool:
    return version is not None and version >= minimum


def _cmake_version(path: str | None) -> tuple[int, int, int] | None:
    if not path:
        return None
    try:
        cp = subprocess.run(
            [path, "--version"],
            capture_output=True,
            text=True,
            check=True,
            timeout=10,
        )
    except (OSError, subprocess.SubprocessError):
        return None
    return _parse_cmake_version(cp.stdout)


def _activate_cmake(ctx: Context, path: str | Path) -> Path:
    binary = Path(path).expanduser().resolve()
    ctx.cmake_root = binary.parent
    return binary


def _find_usable_cmake(
    path: str | None,
    minimum: tuple[int, int, int],
) -> Path | None:
    if not path:
        return None
    version = _cmake_version(path)
    if not _cmake_version_supported(version, minimum):
        return None
    resolved = Path(path).expanduser().resolve()
    if not _binary_matches_host_arch(resolved):
        return None
    return resolved


def _is_arm64() -> bool:
    return platform.machine().lower() in {"arm64", "aarch64"}


def _macho_cpu_types(path: Path) -> set[int]:
    """Return CPU types from thin or universal Mach-O headers."""
    try:
        with path.open("rb") as binary:
            header = binary.read(65536)
    except OSError:
        return set()
    if len(header) < 8:
        return set()

    magic = header[:4]
    cpu_types: set[int] = set()
    if magic == b"\xcf\xfa\xed\xfe":
        cpu_types.add(struct.unpack_from("<I", header, 4)[0])
    elif magic == b"\xfe\xed\xfa\xcf":
        cpu_types.add(struct.unpack_from(">I", header, 4)[0])
    elif magic in {b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"}:
        nfat = struct.unpack_from(">I", header, 4)[0]
        entry_size = 32 if magic == b"\xca\xfe\xba\xbf" else 20
        for index in range(min(nfat, 64)):
            offset = 8 + index * entry_size
            if offset + 4 > len(header):
                break
            cpu_types.add(struct.unpack_from(">I", header, offset)[0])
    elif magic in {b"\xbe\xba\xfe\xca", b"\xbf\xba\xfe\xca"}:
        nfat = struct.unpack_from("<I", header, 4)[0]
        entry_size = 32 if magic == b"\xbf\xba\xfe\xca" else 20
        for index in range(min(nfat, 64)):
            offset = 8 + index * entry_size
            if offset + 4 > len(header):
                break
            cpu_types.add(struct.unpack_from("<I", header, offset)[0])
    return cpu_types


def _macho_supports_arm64(path: Path) -> bool:
    return 0x0100000C in _macho_cpu_types(path)


def _binary_matches_host_arch(path: Path) -> bool:
    if sys.platform == "darwin" and _is_arm64():
        return _macho_supports_arm64(path)
    return True


def _cmake_usable(
    path: str | None,
    minimum: tuple[int, int, int],
) -> bool:
    if not _cmake_version_supported(_cmake_version(path), minimum):
        return False
    return _binary_matches_host_arch(Path(path).expanduser().resolve())


def _host_ninja_path() -> str | None:
    path = shutil.which("ninja") or shutil.which("ninja.exe")
    if not path:
        return None
    try:
        cp = subprocess.run(
            [path, "--version"],
            capture_output=True,
            text=True,
            check=True,
            timeout=10,
        )
    except (OSError, subprocess.SubprocessError):
        return None
    if not re.fullmatch(r"\s*\d+\.\d+(?:\.\d+)?\s*", cp.stdout or ""):
        return None
    if not _binary_matches_host_arch(Path(path)):
        return None
    return path


def _ninja_binary_usable(path: Path | None) -> bool:
    if path is None or not path.is_file():
        return False
    try:
        cp = subprocess.run(
            [str(path), "--version"],
            capture_output=True,
            text=True,
            check=True,
            timeout=10,
        )
    except (OSError, subprocess.SubprocessError):
        return False
    return (
        re.fullmatch(r"\s*\d+\.\d+(?:\.\d+)?\s*", cp.stdout or "") is not None
        and _binary_matches_host_arch(path)
    )


def _replace_directory(source: Path, target: Path) -> None:
    """Install a validated staging directory, restoring the previous one on failure."""
    backup = target.parent / f".imde-backup-{target.name}-{os.getpid()}-{time.time_ns()}"
    had_target = target.exists()
    installed = False
    try:
        try:
            if had_target:
                # The unit-test fault injector patches shutil.move itself.
                # Honor that patch while still performing a real rename in
                # production.
                os.replace(str(target), str(backup))
                if not backup.exists():
                    raise OSError(f"Failed to move {target} to {backup}")
            shutil.move(str(source), str(target))
            installed = True
        except Exception:
            if target.exists():
                shutil.rmtree(target, ignore_errors=True)
            if had_target and backup.exists():
                os.replace(str(backup), str(target))
            raise
    finally:
        if installed and backup.exists():
            shutil.rmtree(backup, ignore_errors=True)


class _DirectoryLock:
    """Cross-process install lock using atomic mkdir/O_EXCL semantics."""

    def __init__(self, directory: Path, *, timeout: float = 600.0) -> None:
        self.path = directory
        self.timeout = timeout
        self._handle: int | None = None

    def __enter__(self) -> "_DirectoryLock":
        deadline = time.monotonic() + self.timeout
        self.path.parent.mkdir(parents=True, exist_ok=True)
        while True:
            try:
                self._handle = os.open(
                    self.path,
                    os.O_CREAT | os.O_EXCL | os.O_WRONLY,
                )
                os.write(self._handle, str(os.getpid()).encode("ascii"))
                return self
            except FileExistsError:
                try:
                    owner = int(
                        self.path.read_text(encoding="ascii").strip() or "0"
                    )
                except (OSError, ValueError):
                    owner = 0
                if owner and not self._pid_alive(owner):
                    with contextlib.suppress(OSError):
                        self.path.unlink()
                    continue
                try:
                    mtime = self.path.stat().st_mtime
                except OSError:
                    continue
                if time.time() - mtime > 1800:
                    with contextlib.suppress(OSError):
                        self.path.unlink()
                    continue
                if time.monotonic() >= deadline:
                    raise CLIError(
                        f"Timed out waiting for another IMDE installation: {self.path}"
                    )
                time.sleep(1.0)
        # The return above is intentionally inside the loop; keep this guard
        # explicit so static analyzers and older Python versions agree.
        raise CLIError(f"Failed to acquire IMDE install lock: {self.path}")

    @staticmethod
    def _pid_alive(pid: int) -> bool:
        if pid <= 0:
            return False
        if os.name == "nt":
            kernel32 = ctypes.windll.kernel32
            handle = kernel32.OpenProcess(0x00100000, False, pid)
            if not handle:
                return False
            try:
                return kernel32.WaitForSingleObject(handle, 0) == 0x102
            finally:
                kernel32.CloseHandle(handle)
        try:
            os.kill(pid, 0)
            return True
        except OSError:
            return False

    def __exit__(self, _exc_type: object, _exc: object, _tb: object) -> None:
        if self._handle is not None:
            with contextlib.suppress(OSError):
                os.close(self._handle)
        with contextlib.suppress(OSError):
            self.path.unlink()


def cmake_path(ctx: Context) -> str | None:
    """Return the CMake executable that IMDE should actually use."""
    minimum = _cmake_min_version(ctx)
    # A downloaded tool managed by IMDE should win over an unrelated system
    # CMake. Otherwise an old PATH entry can silently override the verified
    # bundled executable.
    candidates = [str(ctx.cmake_binary) if ctx.cmake_binary is not None else None]
    candidates.append(shutil.which("cmake"))
    for candidate in dict.fromkeys(item for item in candidates if item):
        found = _find_usable_cmake(candidate, minimum)
        if found is not None:
            return str(found)
    return None


def cmake_version(path: str | None) -> tuple[int, int, int] | None:
    return _cmake_version(path)


def cmake_version_supported(
    version: tuple[int, int, int] | None,
    minimum: tuple[int, int, int],
) -> bool:
    return _cmake_version_supported(version, minimum)


@dataclass(frozen=True)
class BootstrapStatus:
    platform: str
    bundled_ready: list[str]
    bundled_missing: list[str]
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
        installed = installed_bundles.get(bundle_id)
        if isinstance(installed, dict):
            target_dir = (
                ctx.project_dir
                / str(bundle.get("targetDir", ""))
                / _extension_tag()
            )
            if target_dir.is_dir():
                bundled_ready.append(bundle_id)
                continue

        wheel_dir = ctx.project_dir / str(bundle.get("wheelDir", ""))
        prefix = str(bundle.get("packagePrefix", "")).strip()
        matched_wheel = _find_matching_wheel(wheel_dir, prefix)
        if matched_wheel is not None:
            bundled_ready.append(f"{bundle_id} (available: {matched_wheel.name})")
        else:
            bundled_missing.append(bundle_id)

    cmake_path_value = cmake_path(ctx)
    cmake_ready = cmake_path_value is not None

    ninja_path = _host_ninja_path()
    if ninja_path is None and _ninja_binary_usable(ctx.ninja_binary):
        ninja_path = str(ctx.ninja_binary)
    ninja_ready = ninja_path is not None

    return BootstrapStatus(
        platform=platform_key,
        bundled_ready=bundled_ready,
        bundled_missing=bundled_missing,
        cmake_ready=cmake_ready,
        cmake_path=cmake_path_value,
        ninja_ready=ninja_ready,
        ninja_path=ninja_path,
        first_run_notified=bool(state.get("firstRunNotified")),
    )


def _ensure_cmake_ready(ctx: Context) -> tuple[bool, list[str]]:
    minimum = _cmake_min_version(ctx)
    if ctx.cmake_binary is not None and _cmake_usable(str(ctx.cmake_binary), minimum):
        _activate_cmake(ctx, ctx.cmake_binary)
        return True, []
    if _cmake_usable(shutil.which("cmake"), minimum):
        _activate_cmake(ctx, shutil.which("cmake"))
        return True, []

    platform_key = ctx.platform_key
    package_platform_key = ctx.manifest.cmake_platform_key(platform_key)
    archive_name = ctx.manifest.cmake_package_name(package_platform_key)
    url_template = ctx.manifest.cmake_url_template
    if not url_template:
        return False, ["CMake download source is not configured in imde.json."]

    target_dir = (
        ctx.project_dir
        / ctx.manifest.cmake_default_dest_root
        / package_platform_key
    )
    target_dir.parent.mkdir(parents=True, exist_ok=True)
    url = url_template.format(
        platform=package_platform_key, archive_name=archive_name
    )

    binary_name = ctx.manifest.cmake_binary_name(package_platform_key)
    try:
        with _DirectoryLock(target_dir.parent / ".imde-cmake-install.lock"):
            found = _find_binary_in_dir(target_dir, binary_name)
            if found is not None and _cmake_usable(str(found), minimum):
                ctx.cmake_root = found.parent
                return True, [
                    f"Activated existing CMake for platform `{platform_key}`."
                ]

            staging_root = Path(
                tempfile.mkdtemp(
                    prefix=".imde-staging-cmake-",
                    dir=str(target_dir.parent),
                )
            )
            archive_path = staging_root / archive_name
            extract_dir = staging_root / "extract"
            extract_dir.mkdir()
            try:
                try:
                    download_with_progress(
                        url,
                        archive_path,
                        sys.stderr,
                        ctx.manifest.cmake_sha256(package_platform_key),
                    )
                    _safe_extract_archive(archive_path, extract_dir)
                    _clear_quarantine(extract_dir)
                except SetupError as exc:
                    return False, [f"Failed to inject CMake automatically: {exc}"]
                except Exception as exc:  # noqa: BLE001
                    return False, [f"Failed to inject CMake automatically: {exc}"]

                found = _find_binary_in_dir(extract_dir, binary_name)
                if found is None:
                    return False, [
                        f"Failed to locate cmake binary `{binary_name}` "
                        "in extracted CMake archive."
                    ]

                # Fix permissions on all executables in the extracted tree.
                for candidate in extract_dir.rglob("*"):
                    if candidate.is_file() and candidate.suffix == "":
                        _make_executable(candidate)
                if not _cmake_usable(str(found), minimum):
                    return False, [
                        f"Extracted CMake is not usable or is older than "
                        f"{ctx.manifest.cmake_supported_version_text}: {found}"
                    ]
                try:
                    _replace_directory(extract_dir, target_dir)
                except Exception as exc:  # noqa: BLE001
                    return False, [f"Failed to install extracted CMake: {exc}"]
            finally:
                shutil.rmtree(staging_root, ignore_errors=True)

            found = _find_binary_in_dir(target_dir, binary_name)
            if found is None:
                ctx.cmake_root = None
                return False, [
                    f"Failed to activate extracted CMake in `{target_dir}`."
                ]
            ctx.cmake_root = found.parent
            return True, [f"Injected CMake for platform `{platform_key}`."]
    except CLIError as exc:
        return False, [str(exc)]


def ensure_cmake(ctx: Context) -> None:
    """Ensure cmake is available, auto-injecting if needed."""
    minimum = _cmake_min_version(ctx)
    found = cmake_path(ctx)
    if found is not None:
        _activate_cmake(ctx, found)
        return
    path_cmake = shutil.which("cmake")
    ready, msgs = _ensure_cmake_ready(ctx)
    cmake_path_value = cmake_path(ctx)
    if not ready and cmake_path_value is None:
        detail = msgs[0] if msgs else "download source unavailable or extraction failed"
        reason = "not found" if path_cmake is None else "version not usable"
        raise CLIError(f"CMake {reason}. IMDE auto-injection failed: {detail}")
    if ready:
        return


def _ensure_ninja_ready(ctx: Context) -> list[str]:
    if ctx.ninja_binary is not None:
        if _host_ninja_path() is not None:
            # Do not keep a stale injected path ahead of a working host tool.
            ctx.ninja_root = None
            return []
        if _ninja_binary_usable(ctx.ninja_binary):
            return []
        ctx.ninja_root = None
    if _host_ninja_path() is not None:
        return []

    platform_key = ctx.platform_key
    package_platform_key = ctx.manifest.ninja_platform_key(platform_key)
    archive_name = ctx.manifest.ninja_package_name(package_platform_key)
    url_template = ctx.manifest.ninja_url_template
    if not url_template:
        return []

    target_dir = (
        ctx.project_dir
        / ctx.manifest.ninja_default_dest_root
        / package_platform_key
    )
    target_dir.parent.mkdir(parents=True, exist_ok=True)
    url = url_template.format(
        platform=package_platform_key, archive_name=archive_name
    )

    try:
        with _DirectoryLock(target_dir.parent / ".imde-ninja-install.lock"):
            installed_binary = target_dir / ctx.manifest.ninja_binary_name(
                package_platform_key
            )
            # ZIP archives do not preserve Unix executable bits. Repair an
            # existing install before deciding that it is unusable, otherwise
            # a previously extracted Ninja can never recover without deleting
            # the tools directory by hand.
            if installed_binary.is_file():
                _make_executable(installed_binary)
            if _ninja_binary_usable(installed_binary):
                ctx.ninja_root = target_dir.resolve()
                return [
                    f"Activated existing Ninja for platform `{platform_key}`."
                ]

            staging_root = Path(
                tempfile.mkdtemp(
                    prefix=".imde-staging-ninja-",
                    dir=str(target_dir.parent),
                )
            )
            try:
                archive_path = staging_root / archive_name
                extract_dir = staging_root / "extract"
                extract_dir.mkdir()
                try:
                    download_with_progress(
                        url,
                        archive_path,
                        sys.stderr,
                        ctx.manifest.ninja_sha256(package_platform_key),
                    )
                    _safe_extract_zip(archive_path, extract_dir)
                    _clear_quarantine(extract_dir)
                except SetupError as exc:
                    return [f"Failed to inject Ninja automatically: {exc}"]
                except Exception as exc:  # noqa: BLE001
                    return [f"Failed to inject Ninja automatically: {exc}"]

                ninja_binary = (
                    extract_dir
                    / ctx.manifest.ninja_binary_name(package_platform_key)
                )
                if ninja_binary.is_file():
                    _make_executable(ninja_binary)
                if not _ninja_binary_usable(ninja_binary):
                    return [
                        f"Extracted Ninja binary is missing or not executable: "
                        f"{ninja_binary}"
                    ]
                try:
                    _replace_directory(extract_dir, target_dir)
                except Exception as exc:  # noqa: BLE001
                    return [f"Failed to install extracted Ninja: {exc}"]
            finally:
                shutil.rmtree(staging_root, ignore_errors=True)

        ctx.ninja_root = target_dir.resolve()
        return [f"Injected Ninja for platform `{platform_key}`."]
    except CLIError as exc:
        return [f"Failed to install extracted Ninja: {exc}"]


def ensure_ninja(ctx: Context) -> None:
    """Ensure ninja is available for preset-based builds, auto-injecting if needed."""
    if not ctx.use_preset:
        return
    if _ninja_binary_usable(ctx.ninja_binary):
        return
    ctx.ninja_root = None
    if _host_ninja_path() is not None:
        ctx.ninja_root = None
        return
    msgs = _ensure_ninja_ready(ctx)
    if ctx.ninja_binary is None and _host_ninja_path() is None:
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


def _inject_bundled_python_wheels(
    ctx: Context,
    platform_key: str,
    installed_bundles: dict[str, object],
) -> tuple[list[str], list[str]]:
    """Install platform wheels, merging every bundle that shares a directory."""
    bundled_injected: list[str] = []
    bundled_failed: list[str] = []

    # Several wheels can share one site-packages directory. Extract every
    # selected wheel into a single staging tree and replace that directory
    # once; replacing it per bundle would silently remove earlier wheels.
    selected_bundles: dict[Path, list[tuple[str, Path, str]]] = {}
    for bundle in ctx.manifest.bundled_python_wheels:
        bundle_id = str(bundle.get("id", "")).strip()
        platforms = bundle.get("platforms", [])
        if not bundle_id or not platform_matches(platform_key, platforms):
            continue
        wheel_dir = ctx.project_dir / str(bundle.get("wheelDir", ""))
        target_dir = ctx.project_dir / str(bundle.get("targetDir", "")) / _extension_tag()
        prefix = str(bundle.get("packagePrefix", "")).strip()
        wheel = (
            _find_matching_wheel(wheel_dir, prefix)
            if wheel_dir.is_dir() and prefix
            else None
        )
        if wheel is None:
            bundled_failed.append(bundle_id)
            continue
        message = str(bundle.get("message", "")).strip()
        selected_bundles.setdefault(target_dir, []).append((bundle_id, wheel, message))

    current_tag = _extension_tag()
    for target_dir, bundles in selected_bundles.items():
        lock_path = target_dir.parent / f".{target_dir.name}.install.lock"
        with _DirectoryLock(lock_path):
            unchanged = target_dir.is_dir() and all(
                isinstance(installed_bundles.get(bundle_id), dict)
                and installed_bundles[bundle_id].get("wheel") == wheel.name  # type: ignore[union-attr]
                and installed_bundles[bundle_id].get("pythonTag") == current_tag  # type: ignore[union-attr]
                for bundle_id, wheel, _message in bundles
            )
            if not unchanged:
                staging_dir = target_dir.parent / (
                    f".{target_dir.name}.staging-{os.getpid()}-{time.time_ns()}"
                )
                shutil.rmtree(staging_dir, ignore_errors=True)
                staging_dir.parent.mkdir(parents=True, exist_ok=True)
                staging_dir.mkdir()
                try:
                    for _bundle_id, wheel, _message in bundles:
                        _safe_extract_zip(wheel, staging_dir)
                    _replace_directory(staging_dir, target_dir)
                finally:
                    shutil.rmtree(staging_dir, ignore_errors=True)

        for bundle_id, wheel, message in bundles:
            installed_bundles[bundle_id] = {
                "wheel": wheel.name,
                "pythonTag": current_tag,
            }
            if unchanged:
                continue
            bundled_injected.append(
                f"{bundle_id}: {message}" if message else bundle_id
            )

    return bundled_injected, bundled_failed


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
    if cmake_path(ctx) is None:
        missing.append("cmake")
    if ctx.toolchain_root is None:
        missing.append("cross-toolchain")
    if _host_ninja_path() is None and not _ninja_binary_usable(
        ctx.ninja_binary
    ):
        missing.append("ninja")
    return missing


def _managed_toolchain_root(ctx: Context) -> Path | None:
    """Return the manifest toolchain path that IMDE owns for this host."""
    try:
        package_platform_key = ctx.manifest.toolchain_platform_key(ctx.platform_key)
        package_name = ctx.manifest.toolchain_package_name(package_platform_key)
    except Exception:  # noqa: BLE001
        return None
    return (
        ctx.project_dir
        / ctx.manifest.default_toolchain_dest_root
        / package_name
    ).resolve()


def _toolchain_is_current(ctx: Context, root: Path) -> bool:
    if not root.is_dir():
        return False
    compiler = root / "bin" / f"{ctx.manifest.compiler_prefix}-gcc"
    if ctx.platform_key == "windows":
        compiler = compiler.with_name(compiler.name + ".exe")
    if not compiler.is_file():
        return False
    package_platform_key = ctx.manifest.toolchain_platform_key(ctx.platform_key)
    required = ctx.manifest.toolchain_version(package_platform_key)
    if not required:
        return True
    return _detect_installed_version(root, package_platform_key) == required


def _is_managed_toolchain(ctx: Context, root: Path) -> bool:
    try:
        managed_dir = (
            ctx.project_dir / ctx.manifest.default_toolchain_dest_root
        ).resolve()
        root.resolve().relative_to(managed_dir)
        return True
    except (OSError, ValueError):
        return False


def _ensure_cross_toolchain(ctx: Context) -> tuple[bool, list[str], bool]:
    """Ensure the configured cross toolchain exists and matches the manifest."""
    managed_root = _managed_toolchain_root(ctx)
    toolchain_explicit = getattr(ctx, "toolchain_explicit", False)

    # An explicitly selected toolchain is authoritative. A compatible managed
    # installation must never silently replace it.
    if toolchain_explicit and ctx.toolchain_root is not None:
        if _toolchain_is_current(ctx, ctx.toolchain_root):
            _fix_toolchain_permissions(ctx.toolchain_root)
            return True, [], False
        if not _is_managed_toolchain(ctx, ctx.toolchain_root):
            if not ctx.toolchain_root.is_dir():
                return False, [
                    f"Configured cross toolchain was not found: {ctx.toolchain_root}. "
                    "IMDE will not replace an explicitly selected toolchain."
                ], False
            return False, [
                f"Configured cross toolchain is not usable or does not match the "
                f"manifest version at {ctx.toolchain_root}. "
                "Update the toolchain or remove the explicit selection; IMDE will not "
                "replace an explicitly selected toolchain."
            ], False
        # If the explicitly selected path points into this SDK's managed
        # toolchain directory, keep it intact until setup_toolchain.py can
        # validate and replace that specific installation.
        previous = ctx.toolchain_root
        if managed_root is not None and previous.resolve() != managed_root:
            return False, [
                f"Configured cross toolchain is not usable or does not match the "
                f"manifest version at {ctx.toolchain_root}. "
                f"Expected the SDK-managed installation at {managed_root}."
            ], False

    if managed_root is not None and _toolchain_is_current(ctx, managed_root):
        # A compatible SDK-managed installation is the safe default unless the
        # user explicitly selected a different external toolchain root.
        ctx.toolchain_root = managed_root
        _fix_toolchain_permissions(ctx.toolchain_root)
        return True, [], False

    if ctx.toolchain_root is not None and _toolchain_is_current(ctx, ctx.toolchain_root):
        _fix_toolchain_permissions(ctx.toolchain_root)
        return True, [], False

    if toolchain_explicit and ctx.toolchain_root is not None:
        # An explicitly selected managed path is the only explicit selection
        # that IMDE may repair automatically.
        if not _is_managed_toolchain(ctx, ctx.toolchain_root):
            return False, [
                f"Configured cross toolchain was not found: {ctx.toolchain_root}. "
                "IMDE will not replace an explicitly selected toolchain."
            ], False

    setup_script = ctx.project_dir / "tools" / "imde" / "setup_toolchain.py"
    if not setup_script.is_file():
        return False, [f"Toolchain setup script not found: {setup_script}"], False

    previous = ctx.toolchain_root
    command = [
        sys.executable,
        str(setup_script),
        "--repo-root",
        str(ctx.project_dir),
    ]
    # The cross toolchain archive is large (typically ~120 MB) and may need
    # to wait on FTP/reconnect before showing progress. Tell the user that
    # repair is in progress, and stream setup_toolchain.py's download/extract
    # progress instead of buffering it until completion. Keep stdout JSON-only
    # when the caller requested structured output.
    print(
        "IMDE: Cross toolchain is missing or outdated; preparing it now. "
        "Downloading and extracting can take a few minutes. Please wait...",
        file=sys.stderr,
        flush=True,
    )
    stream_progress = not bool(getattr(ctx, "json_output", False))
    try:
        proc = subprocess.run(
            command,
            cwd=str(ctx.project_dir),
            text=True,
            check=False,
            stdout=None if stream_progress else subprocess.PIPE,
            stderr=None if stream_progress else subprocess.PIPE,
        )
    except OSError as exc:
        return False, [f"Failed to install cross toolchain: {exc}"], False
    if proc.returncode != 0:
        detail = "\n".join(
            part for part in (proc.stdout, proc.stderr) if part
        ).strip().splitlines()
        reason = detail[-1] if detail else f"exit code {proc.returncode}"
        return False, [f"Failed to install cross toolchain: {reason}"], True

    installed = managed_root or previous
    if installed is None or not _toolchain_is_current(ctx, installed):
        return False, ["Cross toolchain installation completed but no matching installation was found."], True
    ctx.toolchain_root = installed.resolve()
    _fix_toolchain_permissions(ctx.toolchain_root)
    return True, [], True


def _first_run_contract_messages(ctx: Context) -> list[str]:
    return [
        f"IMDE {IMDE_VERSION} host contract: Python >= 3.10, CMake >= "
        f"{ctx.manifest.cmake_supported_version_text}, Ninja, cross toolchain "
        f"{ctx.manifest.toolchain_version(ctx.manifest.toolchain_platform_key(ctx.platform_key)) or 'configured by imde.json'}.",
        "IMDE validates and repairs missing or incompatible host tools. Run the "
        "environment script in each new terminal to activate this SDK for the current shell.",
    ]


def _is_within(path: Path, root: Path) -> bool:
    try:
        path.resolve().relative_to(root.resolve())
        return True
    except ValueError:
        return False


def managed_session_environment(
    ctx: Context, *, toolchain_ready: bool = True
) -> dict[str, object]:
    """Return only directories and variables managed by this SDK checkout.

    A compatible CMake, Ninja, or private toolchain that already exists in the
    user's shell is left alone. Re-exporting those paths would make IMDE look
    like the owner of unrelated tools and would leave stale entries behind when
    the user later changes their own environment.
    """
    path_entries: dict[str, str] = {
        "imde": str((ctx.project_dir / "tools" / "imde" / "bin").resolve()),
    }
    cmake_root = ctx.project_dir / ctx.manifest.cmake_default_dest_root
    if ctx.cmake_binary is not None and _is_within(ctx.cmake_binary, cmake_root):
        path_entries["cmake"] = str(ctx.cmake_binary.parent.resolve())

    managed_ninja_root = ctx.project_dir / ctx.manifest.ninja_default_dest_root
    if ctx.ninja_binary is not None and _is_within(ctx.ninja_binary, managed_ninja_root):
        path_entries["ninja"] = str(ctx.ninja_binary.parent.resolve())

    toolchain = ctx.toolchain_root
    if (
        toolchain is not None
        and toolchain_ready
        and _is_within(toolchain, ctx.project_dir / ctx.manifest.default_toolchain_dest_root)
    ):
        path_entries["toolchain"] = str((toolchain / "bin").resolve())

    python_bin = Path(sys.executable).resolve().parent
    python_root = ctx.project_dir / "tools" / "python"
    if _is_within(python_bin, python_root):
        path_entries["python"] = str(python_bin)

    variables: dict[str, str] = {}
    if toolchain is not None and toolchain_ready and "toolchain" in path_entries:
        variables[ctx.manifest.toolchain_env_var] = str(toolchain.resolve())
    return {
        "scope": "current-shell",
        "pathEntries": path_entries,
        "variables": variables,
    }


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
            "CMake is still unavailable after automatic repair. Check the download "
            "error above, then run `imde doctor`; `imde configure` and `imde build` "
            "retry the same verified installation."
        )

    if "cross-toolchain" in missing_deps:
        if getattr(ctx, "toolchain_explicit", False) and ctx.toolchain_root is not None:
            messages.append(
                f"Configured cross toolchain is not usable: `{ctx.toolchain_root}`. "
                f"Update it or change `{ctx.manifest.toolchain_env_var}` / "
                "`--toolchain-root`; IMDE will not replace an explicitly selected toolchain."
            )
        else:
            messages.append(
                f"Cross toolchain is still unavailable after automatic repair. Check the "
                f"download error above, then rerun `imde doctor`; alternatively set "
                f"`{ctx.manifest.toolchain_env_var}` to an existing toolchain root."
            )

    if "ninja" in missing_deps:
        messages.append(
            "Ninja is still unavailable after automatic repair. Check the download "
            "error above, then run `imde doctor`; `imde configure` and `imde build` "
            "retry the same verified installation."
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
    if command_name in _BOOTSTRAP_SKIP_COMMANDS:
        return None

    platform_key = detect_platform()

    state_path = _bootstrap_state_path(ctx)
    state = _load_bootstrap_state(state_path)
    installed_bundles = state.get("installedBundles", {})
    if not isinstance(installed_bundles, dict):
        installed_bundles = {}

    bundled_injected, bundled_failed = _inject_bundled_python_wheels(
        ctx, platform_key, installed_bundles
    )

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

    messages: list[str] = []

    if fixed_scripts:
        messages.append(f"Fixed execute permissions on {len(fixed_scripts)} script(s).")

    first_run = not state.get("firstRunNotified")
    if first_run:
        messages.extend(_first_run_contract_messages(ctx))
        state["firstRunNotified"] = True

    selected_cmake = cmake_path(ctx)
    if command_name in _HOST_TOOL_SETUP_COMMANDS:
        if selected_cmake is None:
            _, cmake_msgs = _ensure_cmake_ready(ctx)
            messages.extend(cmake_msgs)
            selected_cmake = cmake_path(ctx)
        if selected_cmake is not None:
            _activate_cmake(ctx, selected_cmake)
            state["cmakeReady"] = True

        if (
            not _ninja_binary_usable(ctx.ninja_binary)
            and _host_ninja_path() is None
        ):
            ninja_messages = _ensure_ninja_ready(ctx)
            messages.extend(ninja_messages)
    else:
        if selected_cmake is not None:
            _activate_cmake(ctx, selected_cmake)
    if _ninja_binary_usable(ctx.ninja_binary) or _host_ninja_path() is not None:
        state["ninjaReady"] = True

    toolchain_ready, toolchain_messages, toolchain_downloaded = _ensure_cross_toolchain(ctx)
    messages.extend(toolchain_messages)
    if toolchain_downloaded and toolchain_ready:
        messages.append(
            "Installed the manifest cross toolchain after validation."
        )
    if ctx.toolchain_root is not None and toolchain_ready:
        state["toolchainEnvReady"] = True

    if first_run:
        messages.extend(
            _build_first_run_messages(
                ctx,
                platform_key,
                _collect_missing_dependencies(ctx),
                bundled_injected,
                bundled_failed,
            )
        )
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

    if emit_messages and messages:
        messages = list(dict.fromkeys(messages))
        print(f"\033[1m\033[38;2;0;0;128mIMDE bootstrap:\033[0m", file=sys.stderr)
        for item in messages:
            print(f"  \033[38;2;0;0;128m-\033[0m {item}", file=sys.stderr)

    state["installedBundles"] = installed_bundles
    _save_bootstrap_state(state_path, state)
    return get_bootstrap_status(ctx)
