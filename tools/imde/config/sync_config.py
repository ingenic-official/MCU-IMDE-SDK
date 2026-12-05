#!/usr/bin/env python3
"""
Synchronize sdk/.config and generate build-consumable config outputs.
"""

from __future__ import annotations

import argparse
import json
import sys
import tempfile
from pathlib import Path

# Allow importing the local kconfiglib from tools/imde when this script is
# invoked directly by CMake (sys.path only contains tools/imde/config then).
_IMDE_DIR = Path(__file__).resolve().parents[1]
if str(_IMDE_DIR) not in sys.path:
    sys.path.insert(0, str(_IMDE_DIR))

from config_utils import (
    ConfigValue,
    ensure_dot_config,
    generate_cmake_content,
    generate_header_content,
    parse_config_file,
    resolve_defconfig_path,
    write_if_changed,
)
from workspace import WorkspaceError, require_components

from kconfig_parser import _kconfig_env


def _ensure_wheels_on_path(sdk_root: Path) -> None:
    """Inject bundled wheel site-packages into sys.path for kconfiglib access."""
    import sysconfig
    try:
        import json as _json
        manifest = _json.loads((sdk_root / "imde.json").read_text(encoding="utf-8"))
    except Exception:
        return
    suffix = sysconfig.get_config_var("EXT_SUFFIX") or ""
    if suffix.startswith("."):
        suffix = suffix[1:]
    if suffix.endswith(".pyd"):
        suffix = suffix[:-4]
    tag = suffix or f"py{sys.version_info.major}{sys.version_info.minor}"
    for wheel_cfg in manifest.get("bootstrap", {}).get("bundledPythonWheels", []):
        target = sdk_root / str(wheel_cfg.get("targetDir", "")) / tag
        text = str(target.resolve())
        if target.is_dir() and text not in sys.path:
            sys.path.insert(0, text)


def _load_manifest(sdk_root: Path) -> dict:
    manifest_path = sdk_root / "imde.json"
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return {}
    except json.JSONDecodeError as exc:
        print(f"warning: failed to parse {manifest_path}: {exc}", file=sys.stderr)
        return {}
    except OSError:
        return {}
    return data if isinstance(data, dict) else {}


def _warn_config_n_lines(dot_config_path: Path) -> None:
    """Scan .config for raw CONFIG_*=n lines and warn if found."""
    for line in dot_config_path.read_text(encoding="utf-8").splitlines():
        stripped = line.strip()
        if stripped.startswith("CONFIG_") and stripped.endswith("=n"):
            print(
                "warning: .config contains CONFIG_XXX=n line(s) which may not match Kconfig conventions.\n"
                "         Run `imde menuconfig` or `imde configure` to normalize.",
                file=sys.stderr,
            )
            return


def normalize_with_kconfig(sdk_root: Path, dot_config_path: Path, kconfig_path: Path) -> bool:
    try:
        import kconfiglib
    except ImportError:
        return False

    with _kconfig_env(sdk_root):
        kconf = kconfiglib.Kconfig(str(kconfig_path), warn=False)
        unknown_boards = [
            key for key, value in parse_config_file(dot_config_path).items()
            if key.startswith("CONFIG_BOARD_") and value.value is True
            and (key[7:] not in kconf.syms or not kconf.syms[key[7:]].nodes)
        ]
        if unknown_boards:
            names = ", ".join(sorted(unknown_boards))
            raise ValueError(f"Board options are not available in this SDK: {names}. Select a supported defconfig.")
        kconf.load_config(str(dot_config_path), replace=True)
        kconf.write_config(str(dot_config_path), save_old=False)

    return True


def _config_bool(config_map: dict[str, ConfigValue], key: str) -> bool:
    value = config_map.get(key)
    return value is not None and value.kind == "bool" and bool(value.value)


def apply_sdk_derived_values(config_map: dict[str, ConfigValue]) -> None:
    soc_g32s10 = config_map.get("CONFIG_SOC_SERIES_G32S10")
    if soc_g32s10 is None or not soc_g32s10.value:
        return

    build_core_v0 = config_map.get("CONFIG_BUILD_CORE_V0")
    build_core_v1 = config_map.get("CONFIG_BUILD_CORE_V1")
    build_v0 = (
        build_core_v0 is not None
        and build_core_v0.kind == "bool"
        and bool(build_core_v0.value)
    )
    build_v1 = (
        build_core_v1 is not None
        and build_core_v1.kind == "bool"
        and bool(build_core_v1.value)
    )

    if build_v0 and build_v1:
        config_map["CONFIG_SDK_TARGET_CMAKE_FILE"] = ConfigValue(
            "string", "cmake/targets/g32s10/core_v1_v0.cmake"
        )
    elif build_v0:
        config_map["CONFIG_SDK_TARGET_CMAKE_FILE"] = ConfigValue(
            "string", "cmake/targets/g32s10/core_v0.cmake"
        )
    elif build_v1:
        config_map["CONFIG_SDK_TARGET_CMAKE_FILE"] = ConfigValue(
            "string", "cmake/targets/g32s10/core_v1.cmake"
        )

    if build_v0 or build_v1:
        config_map["CONFIG_SDK_CMAKE_TOOLCHAIN_FILE"] = ConfigValue(
            "string", "cmake/toolchains/riscv32-unknown-elf.cmake"
        )

    driver_plic = config_map.get("CONFIG_DRIVER_PLIC")
    if driver_plic is not None and driver_plic.value:
        config_map["CONFIG_DRIVER_PLIC_V0"] = ConfigValue("bool", bool(build_v0))
        config_map["CONFIG_DRIVER_PLIC_V1"] = ConfigValue("bool", bool(build_v1))
    else:
        config_map["CONFIG_DRIVER_PLIC_V0"] = ConfigValue("bool", False)
        config_map["CONFIG_DRIVER_PLIC_V1"] = ConfigValue("bool", False)



def derive_target_config(
    sdk_root: Path, dot_config_path: Path, target_core: str, kconfig_path: Path
) -> dict[str, ConfigValue]:
    """Derive the generated header view for one firmware target via Kconfig."""
    is_v0 = target_core == "v0"
    is_v1 = target_core == "v1"
    if not is_v0 and not is_v1:
        raise ValueError(f"unsupported target core: {target_core}")

    try:
        import kconfiglib
    except ImportError as exc:
        raise RuntimeError(
            "kconfiglib is required to generate target-specific sdk_config.h"
        ) from exc

    with _kconfig_env(sdk_root):
        kconf = kconfiglib.Kconfig(str(kconfig_path), warn=False)
        kconf.load_config(str(dot_config_path), replace=True)

        for name, enabled in (
            ("BUILD_CORE_V0", is_v0),
            ("BUILD_CORE_V1", is_v1),
        ):
            symbol = kconf.syms.get(name)
            if symbol is None:
                raise ValueError(f"missing Kconfig symbol: {name}")
            symbol.set_value("y" if enabled else "n")

        with tempfile.TemporaryDirectory() as temp_dir:
            target_config_path = Path(temp_dir) / ".config"
            kconf.write_config(str(target_config_path), save_old=False)
            return parse_config_file(target_config_path)


def write_target_headers(
    out_header: Path,
    sdk_root: Path,
    dot_config_path: Path,
    kconfig_path: Path,
    config_map: dict[str, ConfigValue],
) -> None:
    generated_dir = out_header.parent
    if _config_bool(config_map, "CONFIG_BUILD_CORE_V0"):
        write_if_changed(
            generated_dir / "v0" / out_header.name,
            generate_header_content(
                derive_target_config(sdk_root, dot_config_path, "v0", kconfig_path)
            ),
        )
    if _config_bool(config_map, "CONFIG_BUILD_CORE_V1"):
        write_if_changed(
            generated_dir / "v1" / out_header.name,
            generate_header_content(
                derive_target_config(sdk_root, dot_config_path, "v1", kconfig_path)
            ),
        )

def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Synchronize .config and generate derived config outputs."
    )
    parser.add_argument("--sdk-root", default=".", help="SDK root directory.")
    parser.add_argument(
        "--default-defconfig",
        default=None,
        help="Optional defconfig used when .config does not exist.",
    )
    parser.add_argument(
        "--dot-config",
        help="Path to the active .config file. Defaults to <sdk-root>/.config.",
    )
    parser.add_argument("--out-header", help="Optional generated sdk_config.h path.")
    parser.add_argument("--out-cmake", help="Optional generated CMake config path.")
    parser.add_argument("--kconfig", help="Kconfig entry file; defaults to <sdk-root>/Kconfig.")
    parser.add_argument("--quiet", action="store_true", help="Suppress info output.")
    return parser.parse_args()


def main() -> int:
    args = parse_args()

    sdk_root = Path(args.sdk_root).resolve()
    dot_config_path = Path(args.dot_config).resolve() if args.dot_config else sdk_root / ".config"
    kconfig_path = Path(args.kconfig).resolve() if args.kconfig else sdk_root / "Kconfig"
    manifest = _load_manifest(sdk_root)
    _ensure_wheels_on_path(sdk_root)

    created = False
    if not dot_config_path.is_file():
        if not args.default_defconfig:
            print(
                "error: .config not found. Run "
                "`python3 tools/imde/imde.py use-defconfig <source> <config>` first.",
                file=sys.stderr,
            )
            return 1

        try:
            defconfig_path = resolve_defconfig_path(sdk_root, args.default_defconfig)
        except FileNotFoundError as exc:
            print(f"error: {exc}", file=sys.stderr)
            return 1

        created = ensure_dot_config(sdk_root, dot_config_path, defconfig_path)

    # The component Kconfig is read by the kconfiglib parse below (osource), so the
    # source tree is checked before parsing. Repo owns all source checkouts.
    try:
        require_components(sdk_root, dot_config_path)
    except WorkspaceError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    try:
        normalized = normalize_with_kconfig(sdk_root, dot_config_path, kconfig_path)
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    if not normalized:
        _warn_config_n_lines(dot_config_path)

    config_map = parse_config_file(dot_config_path)
    apply_sdk_derived_values(config_map)

    if args.out_header:
        out_header = Path(args.out_header).resolve()
        write_if_changed(out_header, generate_header_content(config_map))
        write_target_headers(out_header, sdk_root, dot_config_path, kconfig_path, config_map)

    if args.out_cmake:
        write_if_changed(Path(args.out_cmake).resolve(), generate_cmake_content(config_map))

    if not args.quiet:
        if created:
            print(f"Created {dot_config_path} from {defconfig_path}")
        elif normalized:
            print(f"Normalized {dot_config_path} with Kconfig")
        else:
            print(f"Using existing {dot_config_path}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
