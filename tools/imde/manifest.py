"""Project manifest loader for IMDE."""

from __future__ import annotations

import json
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from bsp_utils import DEFAULT_BSP_ROOTS


class ManifestError(Exception):
    """User-facing manifest loading error."""


def platform_lookup_keys(platform_key: str) -> list[str]:
    """Return manifest lookup keys, most-specific first."""
    keys = [platform_key]
    if "-arm64" in platform_key:
        keys.append(platform_key.replace("-arm64", ""))
    return list(dict.fromkeys(keys))


def platform_matches(platform_key: str, configured_platforms: object) -> bool:
    """Return whether a manifest platform list applies to this host platform."""
    if not isinstance(configured_platforms, list):
        return False
    configured = {str(item) for item in configured_platforms}
    return any(key in configured for key in platform_lookup_keys(platform_key))


def platform_dict_get(mapping: object, platform_key: str) -> Any | None:
    """Get a per-platform manifest value with arch-to-base fallback."""
    if not isinstance(mapping, dict):
        return None
    for key in platform_lookup_keys(platform_key):
        value = mapping.get(key)
        if value:
            return value
    return None


@dataclass(frozen=True)
class Manifest:
    path: Path
    data: dict[str, Any]
    project_dir: Path

    @property
    def presets_file(self) -> Path:
        return self.project_dir / "CMakePresets.json"

    @property
    def default_build_dir(self) -> str:
        configure = self._named_or_first_preset("configure", self.configure_preset)
        raw_binary_dir = configure.get("binaryDir") if isinstance(configure, dict) else None
        if isinstance(raw_binary_dir, str) and raw_binary_dir.strip():
            normalized = raw_binary_dir.replace("${sourceDir}", str(self.project_dir))
            try:
                return str(
                    (self.project_dir / normalized)
                    .resolve()
                    .relative_to(self.project_dir.resolve())
                )
            except ValueError:
                return normalized
        return str(self.data.get("project", {}).get("defaultBuildDir", "build"))

    @property
    def default_dot_config(self) -> str:
        return str(self.data.get("project", {}).get("defaultDotConfig", ".config"))

    @property
    def defconfig_root(self) -> str:
        return str(self.data.get("project", {}).get("defconfigRoot", "config"))

    @property
    def defconfig_roots(self) -> list[str]:
        project = self.data.get("project", {})
        configured = project.get("defconfigRoots", []) if isinstance(project, dict) else []
        roots = [self.defconfig_root]
        if isinstance(configured, list):
            roots.extend(
                value.strip()
                for value in configured
                if isinstance(value, str) and value.strip()
            )
        return list(dict.fromkeys(roots))

    @property
    def bsp_roots(self) -> list[str]:
        project = self.data.get("project", {})
        configured = project.get("bspRoots", []) if isinstance(project, dict) else []
        roots = (
            [
                value.strip()
                for value in configured
                if isinstance(value, str) and value.strip()
            ]
            if isinstance(configured, list) and configured
            else list(DEFAULT_BSP_ROOTS)
        )
        return list(dict.fromkeys(roots))

    @property
    def toolchain_file(self) -> str:
        configure = self._named_or_first_preset("configure", self.configure_preset)
        cache_vars = configure.get("cacheVariables") if isinstance(configure, dict) else None
        if isinstance(cache_vars, dict):
            value = cache_vars.get("CMAKE_TOOLCHAIN_FILE")
            if isinstance(value, str) and value.strip():
                normalized = value.replace("${sourceDir}", str(self.project_dir))
                try:
                    return str(
                        (self.project_dir / normalized)
                        .resolve()
                        .relative_to(self.project_dir.resolve())
                    )
                except ValueError:
                    return normalized
        return "cmake/toolchains/riscv32-unknown-elf.cmake"

    @property
    def configure_preset(self) -> str:
        presets = self._presets().get("configurePresets", [])
        if isinstance(presets, list):
            for item in presets:
                if isinstance(item, dict) and item.get("name") == "default":
                    return "default"
            if presets and isinstance(presets[0], dict):
                return str(presets[0].get("name", "default"))
        return "default"

    @property
    def build_preset(self) -> str:
        presets = self._presets().get("buildPresets", [])
        if isinstance(presets, list):
            for item in presets:
                if isinstance(item, dict) and item.get("name") == "default":
                    return "default"
            if presets and isinstance(presets[0], dict):
                return str(presets[0].get("name", self.configure_preset))
        return self.configure_preset

    @property
    def toolchain_env_var(self) -> str:
        return str(
            self.data.get("toolchain", {}).get("envVar", "RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT")
        )

    @property
    def compiler_prefix(self) -> str:
        return str(self.data.get("toolchain", {}).get("compilerPrefix", "riscv32-unknown-elf"))

    def toolchain_version(self, platform_key: str | None = None) -> str | None:
        tc = self.data.get("toolchain", {})
        if platform_key:
            value = platform_dict_get(tc.get("versionByPlatform", {}), platform_key)
            if value is not None:
                return str(value)
        value = tc.get("version")
        if value is None:
            return None
        text = str(value).strip()
        return text if text else None

    @property
    def toolchain_sha256_by_platform(self) -> dict[str, str]:
        value = self.data.get("toolchain", {}).get("sha256ByPlatform", {})
        if not isinstance(value, dict):
            return {}
        return {
            str(platform_key): str(sha256).strip()
            for platform_key, sha256 in value.items()
            if isinstance(sha256, str) and sha256.strip()
        }

    def toolchain_sha256(self, platform_key: str) -> str | None:
        by_platform = self.toolchain_sha256_by_platform
        value = platform_dict_get(by_platform, platform_key)
        if value:
            return str(value).strip() or None
        value = self.data.get("toolchain", {}).get("sha256")
        if value is None:
            return None
        text = str(value).strip()
        return text if text else None

    @property
    def default_toolchain_dest_root(self) -> str:
        return str(self.data.get("toolchain", {}).get("defaultDestRoot", "tools/toolchains"))

    def _platform_lookup(self, section: str, field: str, platform_key: str) -> str:
        """Look up a per-platform value, falling back from arch-specific to base platform."""
        mapping = self.data.get(section, {}).get(field, {})
        value = platform_dict_get(mapping, platform_key)
        if not value:
            raise ManifestError(f"Manifest missing {section}.{field} for platform: {platform_key}")
        return str(value)

    def package_platform_key(self, section: str, field: str, platform_key: str) -> str:
        """Return the manifest key that selects a package's shared install directory.

        A universal package may be configured only under the base platform
        (``macos``) while the host is architecture-specific (``macos-arm64``).
        Package extraction, lookup, and persistence must all use that same key
        so one universal download is not installed twice in different folders.
        """
        section_data = self.data.get(section, {})
        mapping = section_data.get(field, {}) if isinstance(section_data, dict) else {}
        if isinstance(mapping, dict):
            for key in platform_lookup_keys(platform_key):
                if mapping.get(key):
                    return key
        return platform_key

    def toolchain_package_name(self, platform_key: str) -> str:
        return self._platform_lookup("toolchain", "packagesByPlatform", platform_key)

    def toolchain_platform_key(self, platform_key: str) -> str:
        return self.package_platform_key("toolchain", "packagesByPlatform", platform_key)

    @property
    def toolchain_url_template(self) -> str | None:
        value = self.data.get("toolchain", {}).get("downloadUrlTemplate")
        return str(value) if value else None

    def toolchain_archive_ext(self, platform_key: str) -> str:
        return self._platform_lookup("toolchain", "archiveExtByPlatform", platform_key)

    @property
    def python_default_dest_root(self) -> str:
        return str(self.data.get("python", {}).get("defaultDestRoot", "tools/python"))

    @property
    def python_url_template(self) -> str | None:
        value = self.data.get("python", {}).get("downloadUrlTemplate")
        return str(value) if value else None

    def python_package_name(self, platform_key: str) -> str:
        return self._platform_lookup("python", "packagesByPlatform", platform_key)

    def python_binary_name(self, platform_key: str) -> str:
        return self._platform_lookup("python", "binaryByPlatform", platform_key)

    @property
    def cmake_default_dest_root(self) -> str:
        return str(self.data.get("cmake", {}).get("defaultDestRoot", "tools/cmake"))

    @property
    def cmake_url_template(self) -> str | None:
        value = self.data.get("cmake", {}).get("downloadUrlTemplate")
        return str(value) if value else None

    def cmake_package_name(self, platform_key: str) -> str:
        return self._platform_lookup("cmake", "packagesByPlatform", platform_key)

    def cmake_platform_key(self, platform_key: str) -> str:
        return self.package_platform_key("cmake", "packagesByPlatform", platform_key)

    def cmake_binary_name(self, platform_key: str) -> str:
        return self._platform_lookup("cmake", "binaryByPlatform", platform_key)

    def _package_sha256(self, section: str, platform_key: str) -> str | None:
        data = self.data.get(section, {})
        by_platform = data.get("sha256ByPlatform", {}) if isinstance(data, dict) else {}
        value = platform_dict_get(by_platform, platform_key)
        if not value and isinstance(data, dict):
            value = data.get("sha256")
        if value is None:
            return None
        text = str(value).strip()
        return text or None

    def cmake_sha256(self, platform_key: str) -> str | None:
        return self._package_sha256("cmake", platform_key)

    @property
    def cmake_min_version_text(self) -> str:
        value = self.data.get("cmake", {}).get("minVersion", "3.24")
        text = str(value).strip()
        return text or "3.24"

    @property
    def cmake_min_version(self) -> tuple[int, int, int]:
        parts = self.cmake_min_version_text.split(".")
        if len(parts) not in {2, 3} or any(not part.isdigit() for part in parts):
            raise ManifestError(
                f"Invalid cmake.minVersion in {self.path}: {self.cmake_min_version_text!r}"
            )
        numbers = [int(part) for part in parts]
        numbers.extend([0] * (3 - len(numbers)))
        return tuple(numbers)  # type: ignore[return-value]

    @property
    def cmake_supported_version_text(self) -> str:
        return ".".join(str(part) for part in self.cmake_min_version)

    @property
    def ninja_default_dest_root(self) -> str:
        return str(self.data.get("ninja", {}).get("defaultDestRoot", "tools/host-tools/ninja"))

    @property
    def ninja_url_template(self) -> str | None:
        value = self.data.get("ninja", {}).get("downloadUrlTemplate")
        return str(value) if value else None

    def ninja_sha256(self, platform_key: str) -> str | None:
        return self._package_sha256("ninja", platform_key)

    def python_sha256(self, platform_key: str) -> str | None:
        return self._package_sha256("python", platform_key)

    def ninja_package_name(self, platform_key: str) -> str:
        return self._platform_lookup("ninja", "packagesByPlatform", platform_key)

    def ninja_platform_key(self, platform_key: str) -> str:
        return self.package_platform_key("ninja", "packagesByPlatform", platform_key)

    def ninja_binary_name(self, platform_key: str) -> str:
        return self._platform_lookup("ninja", "binaryByPlatform", platform_key)

    @property
    def artifact_dir_name(self) -> str:
        return str(self.data.get("artifacts", {}).get("dir", "artifacts"))

    @property
    def default_defconfig(self) -> str:
        return str(self.data.get("kconfig", {}).get("defaultDefconfig", "config/default_defconfig"))

    @property
    def command_aliases(self) -> dict[str, str]:
        raw = self.data.get("compatibility", {}).get("commandAliases", {})
        if not isinstance(raw, dict):
            return {}
        return {str(key): str(value) for key, value in raw.items()}

    def normalize_command(self, command: str) -> str:
        return self.command_aliases.get(command, command)

    @property
    def bootstrap_state_dir(self) -> str:
        return str(self.data.get("bootstrap", {}).get("stateDir", ".imde"))

    @property
    def bundled_python_wheels(self) -> list[dict[str, Any]]:
        raw = self.data.get("bootstrap", {}).get("bundledPythonWheels", [])
        return raw if isinstance(raw, list) else []

    @property
    def download_settings(self) -> dict[str, Any]:
        raw = self.data.get("downloads", {})
        return raw if isinstance(raw, dict) else {}

    @property
    def bootstrap_messages(self) -> dict[str, list[str]]:
        raw = self.data.get("bootstrap", {}).get("messages", {})
        result: dict[str, list[str]] = {}
        if not isinstance(raw, dict):
            return result
        for key, value in raw.items():
            if isinstance(value, list):
                result[str(key)] = [str(item) for item in value]
        return result

    def _presets(self) -> dict[str, Any]:
        try:
            data = json.loads(self.presets_file.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            return {}
        return data if isinstance(data, dict) else {}

    def _named_or_first_preset(self, preset_type: str, name: str) -> dict[str, Any]:
        key = f"{preset_type}Presets"
        items = self._presets().get(key, [])
        if not isinstance(items, list):
            return {}
        for item in items:
            if isinstance(item, dict) and item.get("name") == name:
                return item
        for item in items:
            if isinstance(item, dict):
                return item
        return {}


def load_manifest(path: Path) -> Manifest:
    manifest_path = path.resolve()
    if not manifest_path.is_file():
        raise ManifestError(f"IMDE manifest not found: {manifest_path}")
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise ManifestError(f"Invalid IMDE manifest JSON: {exc}") from exc
    if not isinstance(data, dict):
        raise ManifestError(f"IMDE manifest must be a JSON object: {manifest_path}")
    project = data.get("project", {})
    root = project.get("root", ".")
    project_dir = (manifest_path.parent / root).resolve()
    return Manifest(path=manifest_path, data=data, project_dir=project_dir)
