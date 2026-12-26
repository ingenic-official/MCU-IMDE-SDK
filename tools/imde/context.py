"""CLI context and shared helpers used across commands."""

from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
from dataclasses import dataclass
from pathlib import Path

from discovery import discover_project_dir, discover_repo_root
from manifest import Manifest, load_manifest


class CLIError(Exception):
    """User-facing error with stable exit behavior."""

    def __init__(self, message: str, *, code: str = "imde_error") -> None:
        super().__init__(message)
        self.code = code


@dataclass
class Context:
    repo_root: Path
    project_dir: Path
    manifest: Manifest
    build_dir: Path
    cmake_definitions: dict[str, str]
    toolchain_root: Path | None
    ninja_root: Path | None
    cmake_root: Path | None
    toolchain_file: Path | None
    generator: str | None
    use_preset: bool
    configure_preset: str
    build_preset: str
    verbose: bool
    json_output: bool
    kconfig_file: Path
    extension_defconfig_roots: list[str]
    toolchain_explicit: bool = False

    @property
    def dot_config(self) -> Path:
        return (self.project_dir / self.manifest.default_dot_config).resolve()

    @property
    def defconfig_root(self) -> Path:
        return (self.project_dir / self.manifest.defconfig_root).resolve()

    @property
    def defconfig_roots(self) -> list[Path]:
        roots = list(self.manifest.defconfig_roots) + self.extension_defconfig_roots
        return [
            (self.project_dir / root).resolve()
            for root in dict.fromkeys(roots)
        ]

    @property
    def bsp_roots(self) -> list[Path]:
        return [(self.project_dir / root).resolve() for root in self.manifest.bsp_roots]

    @property
    def cmake_cache(self) -> Path:
        return self.build_dir / "CMakeCache.txt"

    @property
    def artifact_dir(self) -> Path:
        return self.build_dir / self.manifest.artifact_dir_name

    @property
    def presets_file(self) -> Path:
        return self.project_dir / "CMakePresets.json"

    @property
    def platform_key(self) -> str:
        return detect_platform()

    @property
    def ninja_binary(self) -> Path | None:
        if self.ninja_root is None:
            return None
        package_platform_key = self.manifest.ninja_platform_key(self.platform_key)
        candidate = self.ninja_root / self.manifest.ninja_binary_name(package_platform_key)
        return candidate if candidate.is_file() else None

    @property
    def cmake_binary(self) -> Path | None:
        if self.cmake_root is None:
            return None
        package_platform_key = self.manifest.cmake_platform_key(self.platform_key)
        candidate = self.cmake_root / self.manifest.cmake_binary_name(package_platform_key)
        return candidate if candidate.is_file() else None


def _abs_from(base: Path, raw: str) -> Path:
    candidate = Path(raw)
    if candidate.is_absolute():
        return candidate.resolve()
    return (base / candidate).resolve()


def _is_relative_to(path: Path, root: Path) -> bool:
    try:
        path.relative_to(root)
        return True
    except ValueError:
        return False


def ensure_path_within(path: Path, root: Path, label: str, *, allow_equal: bool = True) -> Path:
    resolved_path = path.resolve()
    resolved_root = root.resolve()
    if resolved_path == resolved_root:
        if allow_equal:
            return resolved_path
        raise CLIError(f"{label} must not be the project root: {resolved_path}")
    if not _is_relative_to(resolved_path, resolved_root):
        raise CLIError(f"{label} must be under {resolved_root}: {resolved_path}")
    return resolved_path


def _parse_cmake_defs(raw_values: list[str]) -> dict[str, str]:
    parsed: dict[str, str] = {}
    for raw in raw_values:
        if "=" not in raw:
            raise CLIError(f"Invalid -D value: `{raw}`. Expected KEY=VALUE.")
        key, value = raw.split("=", 1)
        key = key.strip()
        if not key:
            raise CLIError(f"Invalid -D value: `{raw}`. KEY cannot be empty.")
        parsed[key] = value
    return parsed


def _discover_extension_manifests(project_dir: Path) -> list[Path]:
    """Discover optional extensions without making any one extension mandatory."""
    if not project_dir.is_dir():
        return []
    manifests: list[Path] = []
    try:
        for child in project_dir.iterdir():
            if child.is_dir():
                candidate = child / "imde-extension.json"
                if candidate.is_file():
                    manifests.append(candidate)
    except OSError:
        return []
    return sorted(manifests, key=lambda path: path.as_posix())


def _which(binary: str, extra_paths: list[Path] | None = None) -> str | None:
    search_path = os.environ.get("PATH", "")
    if extra_paths:
        prefix = os.pathsep.join(str(p) for p in extra_paths)
        search_path = f"{prefix}{os.pathsep}{search_path}" if search_path else prefix
    return shutil.which(binary, path=search_path)


def _find_toolchain_root(
    project_dir: Path, manifest: Manifest
) -> tuple[Path | None, bool]:
    env_value = os.environ.get(manifest.toolchain_env_var, "").strip()
    if env_value:
        # An explicit toolchain selection is authoritative. If it does not
        # exist, keep it as the active selection so bootstrap can report the
        # configuration error instead of silently overriding it.
        return Path(env_value).expanduser().resolve(), True

    toolchains_dir = project_dir / manifest.default_toolchain_dest_root
    if not toolchains_dir.is_dir():
        return None, False

    candidates = [
        p
        for p in toolchains_dir.iterdir()
        if p.is_dir() and not p.name.startswith(".")
    ]
    if not candidates:
        return None, False

    windows = os.name == "nt"
    scored: list[tuple[int, Path]] = []
    for candidate in candidates:
        bin_dir = candidate / "bin"
        if windows:
            gcc_path = bin_dir / f"{manifest.compiler_prefix}-gcc.exe"
            score = 100 if gcc_path.is_file() else 0
            if "x86_64-w64" in candidate.name:
                score += 10
        else:
            gcc_path = bin_dir / f"{manifest.compiler_prefix}-gcc"
            score = 100 if gcc_path.is_file() else 0
        if score > 0:
            scored.append((score, candidate))

    if not scored:
        return None, False

    scored.sort(key=lambda x: (-x[0], x[1].name))
    return scored[0][1].resolve(), False


def detect_platform() -> str:
    """Canonical platform key: ``windows``, ``linux``, ``macos-arm64``, ``macos``, or ``sys.platform``."""
    if os.name == "nt":
        return "windows"
    if sys.platform.startswith("linux"):
        return "linux"
    if sys.platform == "darwin":
        return "macos-arm64" if _is_arm64() else "macos"
    return sys.platform


def _is_arm64() -> bool:
    import platform
    machine = platform.machine().lower()
    return machine in {"arm64", "aarch64"}


def _find_ninja_root(project_dir: Path, manifest: Manifest) -> Path | None:
    platform_key = detect_platform()
    keys = [platform_key]
    if platform_key == "macos-arm64":
        keys.append("macos")
    dest_root = project_dir / manifest.ninja_default_dest_root
    for key in keys:
        root = dest_root / key
        binary_name = manifest.ninja_binary_name(key)
        if (root / binary_name).is_file():
            return root.resolve()
    return None


def _find_cmake_root(project_dir: Path, manifest: Manifest) -> Path | None:
    platform_key = detect_platform()
    keys = [platform_key]
    if platform_key == "macos-arm64":
        keys.append("macos")
    dest_root = project_dir / manifest.cmake_default_dest_root
    for key in keys:
        base_dir = dest_root / key
        binary_name = manifest.cmake_binary_name(key)
        if not base_dir.is_dir():
            continue
        candidates = [
            candidate
            for candidate in base_dir.rglob(binary_name)
            if not any(
                part.startswith(".imde-")
                for part in candidate.relative_to(dest_root).parts
            )
        ]
        preferred = base_dir / "CMake.app" / "Contents" / "bin" / binary_name
        if preferred.is_file():
            return preferred.parent.resolve()
        candidates.sort(key=lambda p: str(p))
        candidates.sort(
            key=lambda p: ("/Contents/MacOS/" in p.as_posix(), str(p))
        )
        for candidate in candidates:
            if candidate.is_file():
                return candidate.parent.resolve()
    return None


def create_context(args: argparse.Namespace) -> Context:
    script_path = Path(__file__).resolve()
    discovered_project_dir = discover_project_dir(script_path)
    repo_root = discover_repo_root(discovered_project_dir)
    manifest = load_manifest(discovered_project_dir / "imde.json")

    if args.project_dir is None:
        project_dir = discovered_project_dir
    else:
        project_dir = _abs_from(repo_root, args.project_dir)

    extension_kconfigs: list[Path] = []
    extension_defconfig_roots: list[str] = []
    requested_extensions = getattr(args, "extension", []) or []
    extension_paths = (
        [_abs_from(project_dir, raw_extension) for raw_extension in requested_extensions]
        if requested_extensions
        else _discover_extension_manifests(project_dir)
    )
    for extension_path in extension_paths:
        try:
            extension = json.loads(extension_path.read_text(encoding="utf-8"))
        except FileNotFoundError as exc:
            raise CLIError(f"Extension manifest not found: {extension_path}") from exc
        except (OSError, json.JSONDecodeError) as exc:
            raise CLIError(f"Invalid extension manifest {extension_path}: {exc}") from exc
        if not isinstance(extension, dict) or not isinstance(extension.get("kconfig"), str):
            raise CLIError(f"Extension manifest must contain a string `kconfig`: {extension_path}")
        kconfig = _abs_from(project_dir, extension["kconfig"])
        if not kconfig.is_file():
            raise CLIError(f"Extension Kconfig not found: {kconfig}")
        extension_kconfigs.append(kconfig)
        roots = extension.get("defconfigRoots", [])
        if not isinstance(roots, list) or not all(isinstance(item, str) and item.strip() for item in roots):
            raise CLIError(f"Extension `defconfigRoots` must be a list of strings: {extension_path}")
        extension_defconfig_roots.extend(item.strip() for item in roots)

    kconfig_file = project_dir / "Kconfig"
    if extension_kconfigs:
        generated_dir = project_dir / ".imde" / "kconfig"
        generated_dir.mkdir(parents=True, exist_ok=True)
        generated = generated_dir / "extensions.Kconfig"
        # Kconfig treats backslashes as escapes, so Windows paths must use '/'.
        lines = ['mainmenu "SDK Configuration"', f'source "{kconfig_file.as_posix()}"']
        lines.extend(f'source "{path.as_posix()}"' for path in extension_kconfigs)
        content = "\n".join(lines) + "\n"
        if not generated.is_file() or generated.read_text(encoding="utf-8") != content:
            generated.write_text(content, encoding="utf-8")
        kconfig_file = generated

    build_dir = _abs_from(project_dir, args.build_dir)
    cmake_definitions = _parse_cmake_defs(args.cmake_definitions)
    if args.toolchain_root:
        toolchain_root = _abs_from(project_dir, args.toolchain_root)
        toolchain_explicit = True
    else:
        toolchain_root, toolchain_explicit = _find_toolchain_root(project_dir, manifest)
    ninja_root = _find_ninja_root(project_dir, manifest)
    cmake_root = _find_cmake_root(project_dir, manifest)
    toolchain_file = _abs_from(project_dir, args.toolchain_file) if args.toolchain_file else None
    verbose = bool(args.verbose or getattr(args, "cmd_verbose", False))
    json_output = bool(args.json or getattr(args, "cmd_json", False))
    ctx = Context(
        repo_root=repo_root,
        project_dir=project_dir,
        manifest=manifest,
        build_dir=build_dir,
        cmake_definitions=cmake_definitions,
        toolchain_root=toolchain_root,
        ninja_root=ninja_root,
        cmake_root=cmake_root,
        toolchain_file=toolchain_file,
        generator=args.generator,
        use_preset=not args.no_preset,
        configure_preset=args.configure_preset,
        build_preset=args.build_preset,
        verbose=verbose,
        json_output=json_output,
        kconfig_file=kconfig_file,
        extension_defconfig_roots=extension_defconfig_roots,
        toolchain_explicit=toolchain_explicit,
    )
    return ctx
