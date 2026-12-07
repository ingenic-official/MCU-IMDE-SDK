#!/usr/bin/env python3
"""App-local configuration/build/pack entry; does not invoke the IMDE CLI."""
from __future__ import annotations

import argparse
import contextlib
import hashlib
import importlib
import json
import os
from pathlib import Path
import platform
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True

# ==================== Developer settings ====================
# All relative paths are resolved from the SDK root (the parent of app/).
DEFAULT_BOARD = "g32s107_evb"
DEFAULT_JOBS = 4
DEFAULT_APP = "apps"

# Add a board preset with matching BSP / SPL / Flash values.
# Register supported defaults only; do not infer compatibility from SPL names.
BOARDS = {
    "g32s107_evb": {
        "chip": "g32s107",
        "bsp": "BOARD_G32S107_EVB",  # Without the CONFIG_ prefix.
        "flash": "nand",           # nand / nor
        "spl": "code/soc/g32s10/spl/g32s10-spl-sfcnand-efuse-792-uart0.bin",
        "filesystem": {"type": "yaffs2", "page_size": 2048},
    },
}

# Selectable build presets, NOT the module list of the combined "apps" preset.
# UVC is a separate firmware selection; listing it here does not enable it in "apps".
# Defconfigs include native IMDE defaults; board presets override BSP/Flash/SPL.
APPS = {
    "uvc": {
        "defconfig": "app/config/uvc_app_defconfig",
        "app_dir": "app",
        "images": (),
    },
    "smart_track": {
        "defconfig": "app/config/smart_track_app_defconfig",
        "app_dir": "app",
        "images": ("fs",),
    },
    "setting": {
        "defconfig": "app/config/setting_app_defconfig",
        "app_dir": "app",
        "images": ("fs", "data"),
    },
    "apps": {
        "defconfig": "app/config/apps_defconfig",
        "app_dir": "app",
        "images": ("fs", "data"),
    },
    "face": {
        "defconfig": "app/config/face_app_defconfig",
        "app_dir": "app",
        "images": ("fs", "data"),
    },
    "tts": {
        "defconfig": "app/config/tts_app_defconfig",
        "app_dir": "app",
        "images": ("fs", "data"),
    },
    "bt": {
        "defconfig": "app/config/bt_app_defconfig",
        "app_dir": "app",
        "images": ("fs", "data"),
    },
}

# None: prefer environment/SDK tools, then PATH; never download automatically.
TOOLCHAIN_ROOT = None  # Example: "tools/toolchains/<toolchain-directory>"
CMAKE = None           # Path to the cmake executable.
NINJA = None           # Path to the ninja executable.
BUILD_DIR = "build"
# ================== End developer settings ==================

# Internal SDK build rules, not board settings. The current entry supports V1.
# The CMake default ALL target also packs SPL and stages resources; request the
# raw target internally to preserve compile-only behavior.
_RAW_FIRMWARE_TARGET = "g32s10_core_v1_firmware_bin"
_RAW_FIRMWARE_NAME = "g32s10_v1.bin"
STATE_NAME = "app-build-state.json"
LEGACY_BOARD_ALIASES = {"g32s107": "g32s107_evb", "g32s107ezqc": "g32s107_evb"}


def canonical_board(value: str) -> str:
    return LEGACY_BOARD_ALIASES.get(value, value)


class BuildError(Exception):
    pass


def digest(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest() if hasattr(hashlib, "file_digest") else hashlib.sha256(stream.read()).hexdigest()


def object_hash(value) -> str:
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def write_changed(path: Path, data: bytes) -> None:
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix=path.name + ".", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
        if path.exists():
            shutil.copymode(path, temporary)
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def host_platform() -> str:
    if os.name == "nt":
        return "windows"
    if sys.platform == "darwin":
        return "macos-arm64" if platform.machine() == "arm64" else "macos"
    return "linux" if sys.platform.startswith("linux") else sys.platform


class Builder:
    def __init__(self, root: Path, build_dir: str = BUILD_DIR, jobs: int | None = None):
        self.root = root.resolve()
        self.build_dir = self.path(build_dir)
        # A build directory must never be the SDK, its parent, or a source tree.
        if self.root.is_relative_to(self.build_dir) or any(
            self.build_dir.is_relative_to(self.root / name)
            for name in ("app", "code", "components", "tools", "config", "main", "cmake", "test")
        ):
            raise BuildError("The build directory cannot be the SDK root, its parent, or a source directory. Use build/ or a separate output directory.")
        self.dot_config = self.root / ".config"
        self.state_path = self.build_dir / STATE_NAME
        self.generated = self.build_dir / "generated" / "config"
        self.jobs = DEFAULT_JOBS if jobs is None else jobs
        if self.jobs < 1:
            raise BuildError("--jobs must be greater than 0")
        self.cmake = None
        self.env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")

    def path(self, raw) -> Path:
        path = Path(raw).expanduser()
        return (path if path.is_absolute() else self.root / path).resolve()

    def run(self, args) -> None:
        command = [str(arg) for arg in args]
        print("+ " + (subprocess.list2cmdline(command) if os.name == "nt" else shlex.join(command)), flush=True)
        subprocess.run(command, cwd=self.root, env=self.env, check=True)

    @contextlib.contextmanager
    def locked(self):
        # .config is shared with the SDK, so even different -B paths serialize.
        lock = self.root / ".app-build.lock"
        try:
            fd = os.open(lock, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        except FileExistsError as exc:
            raise BuildError(f"Another app build is using .config. If its process has exited, verify and remove {lock}") from exc
        try:
            with os.fdopen(fd, "w") as stream:
                stream.write(f"pid={os.getpid()}\nbuild={self.build_dir}\n")
            yield
        finally:
            lock.unlink(missing_ok=True)

    def load_state(self, required=True) -> dict:
        if not self.state_path.exists():
            if not required:
                return {}
            raise BuildError("No configuration selected. Run config <app> --board <board> first.")
        try:
            state = json.loads(self.state_path.read_text(encoding="utf-8"))
        except (ValueError, OSError) as exc:
            raise BuildError(f"Cannot read build state {self.state_path}: {exc}") from exc
        if not isinstance(state, dict) or state.get("schema") not in (1, 2, 3) or state.get("sdk_root") != str(self.root):
            raise BuildError("The build state belongs to another SDK. Use a new build directory.")
        if state["schema"] in (1, 2):
            # Preserve the app selection, but never trust old build hashes.
            state["board"] = canonical_board(state.get("board", state.get("chip", "")))
            state["built"] = None
            state["selection_hash"] = "legacy-config-requires-config"
            state["schema"] = 3
            state.pop("chip", None)
        if not {"app", "board", "selection_hash", "built"}.issubset(state):
            raise BuildError("The build state is incomplete. Run config again.")
        state["board"] = canonical_board(state["board"])
        if state.get("app") not in APPS or state.get("board") not in BOARDS:
            raise BuildError("The selected app/board was removed from this script. Run config again.")
        return state

    def save_state(self, state: dict) -> None:
        write_changed(self.state_path, (json.dumps(state, ensure_ascii=False, indent=2) + "\n").encode())

    def selection(self, app: str, board: str) -> str:
        if app not in APPS or board not in BOARDS:
            raise BuildError("Unknown app or board. Run list / boards to see supported entries.")
        source = self.defconfig(app)
        spl = BOARDS[board].get("spl")
        spl_hash = digest(self.path(spl)) if spl and self.path(spl).is_file() else None
        return object_hash({"app": APPS[app], "board_name": board, "board": BOARDS[board], "spl_sha256": spl_hash,
                            "defconfig_sha256": digest(source),
                            "build_rule": [_RAW_FIRMWARE_TARGET, _RAW_FIRMWARE_NAME],
                            "tools": [TOOLCHAIN_ROOT, CMAKE, NINJA]})

    def defconfig(self, app: str) -> Path:
        source = self.path(APPS[app]["defconfig"])
        if not source.is_relative_to(self.root) or not source.is_file():
            raise BuildError(f"The shared app defconfig is missing or outside the SDK: {source}")
        return source

    def payload(self) -> Path:
        return self.build_dir / "artifacts" / _RAW_FIRMWARE_NAME

    def sdk_modules(self):
        sys.path.insert(0, str(self.root / "tools" / "imde"))
        sys.path.insert(0, str(self.root / "tools" / "imde" / "config"))
        try:
            import kconfiglib
        except ImportError:
            wheels = sorted((self.root / "tools" / "imde" / "wheels").glob("kconfiglib-*.whl"))
            if not wheels:
                raise BuildError("kconfiglib is missing. Install it or restore the SDK kconfiglib wheel.")
            sys.path.insert(0, str(wheels[-1]))
            import kconfiglib
        return kconfiglib, importlib.import_module("config.sync_config")

    def kconfig_entry(self) -> Path:
        entry = self.generated / "app-build.Kconfig"
        sources = [self.root / "Kconfig"]
        for manifest in sorted(self.root.glob("*/imde-extension.json")):
            metadata = json.loads(manifest.read_text(encoding="utf-8"))
            source = self.path(metadata["kconfig"])
            if not source.is_file():
                raise BuildError(f"Extension Kconfig does not exist: {source}")
            sources.append(source)
        content = "\n".join('source "' + str(path).replace("\\", "/").replace('"', '\\"') + '"' for path in sources) + "\n"
        write_changed(entry, content.encode())
        return entry

    def load_config(self, source: Path):
        library, sync = self.sdk_modules()
        with sync._kconfig_env(self.root):
            config = library.Kconfig(str(self.kconfig_entry()), warn=False)
            config.load_config(str(source), replace=True)
        return config, sync

    def hardware_values(self, config, board: str) -> dict[str, str]:
        settings = BOARDS[board]
        # Extra Kconfig values express board differences without copying apps.
        values = dict(settings.get("kconfig", {}))
        if any(not isinstance(name, str) or name.startswith("CONFIG_") or not isinstance(value, str)
               for name, value in values.items()):
            raise BuildError("BOARDS kconfig must map symbol names without CONFIG_ to string values.")

        def own(name, value):
            if name in values and values[name] != value:
                raise BuildError(f"Conflicting board settings for CONFIG_{name}.")
            values[name] = value

        bsp = settings.get("bsp")
        if bsp:
            symbol = config.syms.get(bsp)
            if symbol is None or not symbol.nodes or symbol.choice is None:
                raise BuildError(f"The BSP option is missing or is not part of a board choice: {bsp}")
            for name, value in {"BSP_BOARD": "y", "BSP_PINMUX": "y", bsp: "y"}.items():
                own(name, value)
        flash = settings.get("flash")
        if flash is not None:
            if flash not in ("nand", "nor"):
                raise BuildError("BOARDS flash must be nand, nor, or None.")
            for name, value in {"MIDDLEWARE_SFC": "y", "MIDDLEWARE_SFC_NAND": "y" if flash == "nand" else "n",
                                "MIDDLEWARE_SFC_NOR": "y" if flash == "nor" else "n"}.items():
                own(name, value)
        spl = settings.get("spl")
        if spl is not None:
            if not spl or not self.path(spl).is_file():
                raise BuildError(f"SPL file does not exist: {spl}")
            own("FIRMWARE_PREPEND_SPL", "y")
            own("SPL_BIN_FILE", spl)
            if "SPL_BIN_CUSTOM" in config.syms:
                own("SPL_BIN_CUSTOM", "y")

        # Reset peers for every selected choice, including SoC/BSP/Flash/SPL.
        for name, value in list(values.items()):
            symbol = config.syms.get(name)
            if value == "y" and symbol is not None and symbol.choice:
                for peer in symbol.choice.syms:
                    if peer.name != name:
                        own(peer.name, "n")
        return values

    def resolve_config(self, app: str, board: str):
        # Never merge against the old .config: hardware from a previous board
        # must not survive a new selection.
        self.selection(app, board)
        config, sync = self.load_config(self.defconfig(app))
        values = self.hardware_values(config, board)
        for name, value in values.items():
            symbol = config.syms.get(name)
            if symbol is None or not symbol.nodes or not symbol.set_value(value):
                raise BuildError(f"Cannot set CONFIG_{name}={value}")
        self.validate(config, app, board)
        return config, sync

    @staticmethod
    def check_values(config, expected: dict[str, str]) -> None:
        library = importlib.import_module("kconfiglib")
        for name, value in expected.items():
            symbol = config.syms.get(name)
            if symbol is None or not symbol.nodes:
                raise BuildError(f"Kconfig option does not exist: CONFIG_{name}")
            actual = symbol.str_value
            if symbol.type == library.HEX:
                equal = int(actual or "0", 16) == int(value, 16)
            else:
                equal = actual == value
            if not equal:
                raise BuildError(f"CONFIG_{name}: requested {value!r}, actual {actual!r}. Check dependencies or run config again.")

    def validate(self, config, app: str, board: str) -> None:
        self.check_values(config, self.hardware_values(config, board))
        # Application selections have one source of truth: defconfig/.config.
        # Catch Kconfig silently disabling explicitly requested app features,
        # without a second, manually maintained requires list in Python.
        library = importlib.import_module("kconfiglib")
        requested = {symbol.name: "y" for symbol in config.unique_defined_syms
                     if symbol.name.startswith(("APP_", "APPLICATION_"))
                     and symbol.type in (library.BOOL, library.TRISTATE) and symbol.user_value == 2}
        for name, value in config.missing_syms:
            if name.startswith(("APP_", "APPLICATION_")) and value == "y":
                raise BuildError(f"Kconfig option does not exist: CONFIG_{name}")
        self.check_values(config, requested)
        self.check_values(config, {"BUILD_CORE_V1": "y", "BUILD_CORE_V0": "n"})
        if config.syms.get("SECURE_IMAGE") and config.syms["SECURE_IMAGE"].str_value == "y":
            raise BuildError("This version does not support signed secure images. Use the SDK secure packaging workflow.")
        spl = config.syms["SPL_BIN_FILE"].str_value
        if config.syms["FIRMWARE_PREPEND_SPL"].str_value != "y" or not spl or not self.path(spl).is_file():
            raise BuildError("The current configuration has no valid SPL; bootable firmware cannot be generated.")
        # Only catch an obvious media mismatch, not infer support from filenames.
        flash = "nand" if config.syms["MIDDLEWARE_SFC_NAND"].str_value == "y" else "nor"
        if f"sfc{'nor' if flash == 'nand' else 'nand'}" in Path(spl).name.lower():
            raise BuildError("The NAND/NOR type in the SPL filename conflicts with the selected Flash type.")
        if APPS[app].get("images"):
            filesystem = BOARDS[board]["filesystem"]
            if filesystem.get("type") == "yaffs2":
                self.check_values(config, {"DFS_YAFFS": "y", "MIDDLEWARE_SFC_NAND": "y"})
                if filesystem.get("page_size") not in (2048, 4096, 8192, 16384):
                    raise BuildError("Unsupported YAFFS2 page_size.")
            elif filesystem.get("type") == "fat":
                self.check_values(config, {"DFS_ELMFAT": "y"})
                if "size" not in filesystem or "sector_size" not in filesystem:
                    raise BuildError("FAT packaging requires size and sector_size in filesystem settings.")
            else:
                raise BuildError("filesystem.type must be yaffs2 or fat.")

    def prepare_tools(self) -> None:
        platform_key = host_platform()
        platform_keys = [platform_key] + (["macos"] if platform_key == "macos-arm64" else [])

        def executable(name, override, paths):
            candidates = [self.path(override)] if override else list(paths)
            if not override and shutil.which(name):
                candidates.append(Path(shutil.which(name)))
            for path in candidates:
                if path.is_file() and os.access(path, os.X_OK):
                    try:
                        result = subprocess.run([str(path), "--version"], env=self.env, capture_output=True, timeout=10)
                        if result.returncode == 0:
                            return path.resolve()
                    except (OSError, subprocess.SubprocessError):
                        pass
            raise BuildError(f"Cannot find a usable {name}. Set the tool path in build.py or PATH; automatic downloads are disabled.")

        suffix = ".exe" if os.name == "nt" else ""
        toolchain = TOOLCHAIN_ROOT or os.environ.get("RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT")
        roots = [self.path(toolchain)] if toolchain else sorted((self.root / "tools" / "toolchains").glob("*"))
        # Toolchain helper processes on Windows need the DLL directory in PATH.
        compiler = None
        for directory in roots:
            candidate = directory / "bin" / ("riscv32-unknown-elf-gcc" + suffix)
            if candidate.is_file():
                self.env["PATH"] = str(candidate.parent) + os.pathsep + os.environ.get("PATH", "")
                try:
                    compiler = executable("riscv32-unknown-elf-gcc" + suffix, str(candidate), ())
                    break
                except BuildError:
                    if toolchain:
                        raise
        if compiler is None:
            self.env["PATH"] = os.environ.get("PATH", "")
            if toolchain:
                raise BuildError(f"Invalid toolchain path: {toolchain}")
            compiler = executable("riscv32-unknown-elf-gcc" + suffix, None, ())
        self.toolchain = compiler.parent.parent
        self.env["PATH"] = str(compiler.parent) + os.pathsep + os.environ.get("PATH", "")
        cmakes = []
        for key in platform_keys:
            cmakes.extend((self.root / "tools" / "cmake" / key).glob("**/bin/cmake" + suffix))
        self.cmake = executable("cmake" + suffix, CMAKE, cmakes)
        self.ninja = executable("ninja" + suffix, NINJA,
                                (self.root / "tools" / "make" / key / ("ninja" + suffix) for key in platform_keys))

    def cache_check(self, app: str, allow_switch=False) -> None:
        cache = self.build_dir / "CMakeCache.txt"
        if not cache.exists():
            return
        values = {}
        for line in cache.read_text(encoding="utf-8").splitlines():
            if ":" in line and "=" in line and not line.startswith(("#", "//")):
                key, value = line.split("=", 1)
                values[key.split(":", 1)[0]] = value
        if not values.get("CMAKE_HOME_DIRECTORY") or self.path(values["CMAKE_HOME_DIRECTORY"]) != self.root:
            raise BuildError("The CMake cache belongs to another source directory. Select a new directory with -B.")
        if values.get("CMAKE_GENERATOR") != "Ninja":
            raise BuildError("The build directory is not a Ninja project. Select a new directory with -B.")
        if hasattr(self, "toolchain") and values.get("CMAKE_C_COMPILER"):
            cached_compiler = self.path(values["CMAKE_C_COMPILER"])
            expected = self.toolchain / "bin" / ("riscv32-unknown-elf-gcc.exe" if os.name == "nt" else "riscv32-unknown-elf-gcc")
            if cached_compiler != expected.resolve():
                raise BuildError("The cached cross-compiler differs from the selected compiler. Use a new -B build directory.")
        if not allow_switch and (
            not values.get("SDK_APP_DIR") or self.path(values["SDK_APP_DIR"]) != self.path(APPS[app]["app_dir"])
        ):
            raise BuildError("The app entry in the CMake cache has changed. Run config again.")

    def cmake_configure(self, app: str) -> None:
        self.prepare_tools()
        self.cache_check(app, allow_switch=True)
        self.run([self.cmake, "-S", self.root, "-B", self.build_dir, "-G", "Ninja",
                  f"-DSDK_APP_DIR={APPS[app]['app_dir']}", "-DCMAKE_BUILD_TYPE=Debug",
                  "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", f"-DCMAKE_MAKE_PROGRAM={self.ninja}",
                  f"-DRISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT={self.toolchain}", f"-DPython3_EXECUTABLE={sys.executable}"])

    def backup(self, path: Path, data: bytes) -> None:
        if path.exists() and path.read_bytes() != data:
            relative = path.relative_to(self.root)
            destination = self.build_dir / "app-config-backups" / str(time.time_ns()) / relative
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, destination)
            print(f"Backup: {destination}")

    def configure(self, app: str, board: str) -> dict:
        self.selection(app, board)  # Validate selection before touching files.
        if not (self.path(APPS[app]["app_dir"]) / "CMakeLists.txt").is_file():
            raise BuildError("The app directory is missing CMakeLists.txt.")
        self.prepare_tools()
        self.cache_check(app, allow_switch=True)
        config, _ = self.resolve_config(app, board)
        self.build_dir.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="app-config-", dir=self.build_dir) as directory:
            candidate = Path(directory) / ".config"
            config.write_config(str(candidate), save_old=False)
            data = candidate.read_bytes()
        self.backup(self.dot_config, data)
        write_changed(self.dot_config, data)
        state = {"schema": 3, "sdk_root": str(self.root), "app": app, "board": board,
                 "selection_hash": self.selection(app, board), "built": None,
                 "hardware": self.hardware_snapshot(config)}
        self.save_state(state)  # Invalidate old output, including on configure failure.
        self.sync_config(app, board)
        self.cmake_configure(app)
        self.status(state)
        return state

    def sync_config(self, app: str, board: str):
        if not self.dot_config.is_file():
            raise BuildError(".config is missing. Run config again.")
        config, sync = self.load_config(self.dot_config)
        self.validate(config, app, board)
        # Reuse SDK codegen, not the IMDE CLI/bootstrap.
        with sync._kconfig_env(self.root):
            config.write_config(str(self.dot_config), save_old=False)
        # Method 1 snapshot only; native IMDE loads the source defconfig directly.
        write_changed(self.generated / "app-resolved_defconfig", self.dot_config.read_bytes())
        config_map = sync.parse_config_file(self.dot_config)
        sync.apply_sdk_derived_values(config_map)
        write_changed(self.generated / "sdk_config.h", sync.generate_header_content(config_map).encode())
        sync.write_target_headers(self.generated / "sdk_config.h", self.root, self.dot_config,
                                  self.kconfig_entry(), config_map)
        write_changed(self.generated / "sdk_config.cmake", sync.generate_cmake_content(config_map).encode())
        return config

    def current(self, board=None, check_selection=True) -> dict:
        state = self.load_state()
        if board and board != state["board"]:
            raise BuildError(f"The current board is {state['board']}. Run config <app> --board {board} first; clean/pack will not switch boards.")
        if check_selection and state["selection_hash"] != self.selection(state["app"], state["board"]):
            raise BuildError("Python settings, defconfig or SPL have changed (or legacy state was found). Run config again first.")
        return state

    @staticmethod
    def hardware_snapshot(config) -> dict:
        return {
            "bsp": next((symbol.name for symbol in config.unique_defined_syms
                         if symbol.choice and symbol.name.startswith("BOARD_") and symbol.str_value == "y"), ""),
            "flash": "nand" if config.syms["MIDDLEWARE_SFC_NAND"].str_value == "y" else "nor",
            "spl": config.syms["SPL_BIN_FILE"].str_value,
        }

    def build(self, state: dict, *, pack: bool = True) -> None:
        state["built"] = None
        self.save_state(state)
        config = self.sync_config(state["app"], state["board"])
        self.cmake_configure(state["app"])
        before = digest(self.dot_config)
        spl = self.path(config.syms["SPL_BIN_FILE"].str_value)
        spl_hash = digest(spl)
        # Always build the payload first; package once below if requested.
        command = [self.cmake, "--build", self.build_dir, "--target",
                   _RAW_FIRMWARE_TARGET, "--parallel", str(self.jobs)]
        self.run(command)
        if before != digest(self.dot_config) or spl_hash != digest(spl):
            raise BuildError(".config or SPL was modified by another process during the build. Build again.")
        payload = self.payload()
        if not payload.is_file():
            raise BuildError(f"The build did not generate {payload.name}.")
        snapshot = self.generated / "app-built.config"
        write_changed(snapshot, self.dot_config.read_bytes())
        state["built"] = {"config_hash": before, "payload_hash": digest(payload), "spl_hash": spl_hash}
        state["hardware"] = self.hardware_snapshot(config)
        self.save_state(state)
        if pack:
            self.pack(state, "all")
        print("\nBuild completed. Current configuration:")
        self.status(state)
        print(f"Defconfig   : {self.defconfig(state['app'])}")
        print(f"Raw firmware: {payload}")
        if pack:
            print(f"Artifacts   : {self.build_dir / 'artifacts'} (packaged)")
        else:
            print("Packaging skipped. Existing SPL/resource images were not updated; run ./build.sh pack when needed.")

    def pack(self, state: dict, part: str) -> None:
        part = "fw" if part == "firmware" else part
        if part not in ("all", "fw", "fs", "data"):
            raise BuildError("pack supports only all/fw/fs/data")
        images = APPS[state["app"]].get("images", ())
        if part in ("fs", "data") and part not in images:
            raise BuildError(f"App {state['app']} does not require a {part} image.")
        built = state.get("built")
        snapshot = self.generated / "app-built.config"
        payload = self.payload()
        if not built or not snapshot.is_file() or not payload.is_file():
            raise BuildError("No successful build is available. Run build.sh or build.cmd without a subcommand first.")
        if not self.dot_config.is_file() or any(digest(path) != built["config_hash"] for path in (self.dot_config, snapshot)):
            raise BuildError("The build configuration has changed. Refusing to package stale firmware; compile with build.sh or build.cmd first.")
        if digest(payload) != built["payload_hash"]:
            raise BuildError("The raw firmware does not match the successful build record. Compile again with build.sh or build.cmd.")
        config, _ = self.load_config(self.dot_config)
        self.validate(config, state["app"], state["board"])
        if digest(self.path(config.syms["SPL_BIN_FILE"].str_value)) != built.get("spl_hash"):
            raise BuildError("SPL does not match the successful build record. Run config, then compile with build.sh or build.cmd.")
        if part in ("all", "fw"):
            self.run([sys.executable, self.root / "tools/imde/pack/pack_firmware.py", "--payload", payload,
                      "--output", payload.parent / "spl_with_zero.bin", "--config", snapshot, "--sdk-root", self.root])
        selected = images if part == "all" else ((part,) if part in images else ())
        if selected:
            self.prepare_tools()
            self.cache_check(state["app"])
            for image in selected:
                # Only refresh resource staging; never invoke the firmware target.
                self.run([self.cmake, "--build", self.build_dir, "--target", f"{image}_image"])
                module = importlib.import_module("fs_pack.service")
                options = dict(BOARDS[state["board"]]["filesystem"])
                filesystem_type = options.pop("type")
                suffix = "yaffs2" if filesystem_type == "yaffs2" else "fat"
                output = payload.parent / f"{image}.{suffix}"
                module.build_filesystem(filesystem_type, self.build_dir / f"{image}_image", output,
                                        force=True, **options)
                print(f"Image: {output}")
        print("Packaging completed using the last successful firmware build; source files were not recompiled.")

    def clean(self, state: dict) -> None:
        # Validate every deletion target before invoking Ninja or removing files.
        self.cache_check(state["app"])
        artifacts = self.build_dir / "artifacts"
        staging = [self.build_dir / name for name in ("fs_image", "data_image")]
        payload = self.payload()
        for path in [artifacts, *staging]:
            if path.is_symlink():
                raise BuildError(f"Refusing to clean a symlinked staging/artifacts directory: {path}")
        state["built"] = None
        self.save_state(state)
        if (self.build_dir / "CMakeCache.txt").is_file():
            self.prepare_tools()
            self.cache_check(state["app"])
            self.run([self.cmake, "--build", self.build_dir, "--target", "clean"])
        # Fixed generated targets only; never delete the SDK/build root.
        for path in staging:
            if path.is_dir():
                shutil.rmtree(path)
        for name in ("fs.yaffs2", "data.yaffs2", "fs.fat", "data.fat", "spl_with_zero.bin", payload.name):
            (artifacts / name).unlink(missing_ok=True)
        (self.generated / "app-built.config").unlink(missing_ok=True)
        print("Build outputs and resource staging cleaned; they can be regenerated. Source files, defconfig, .config, cache, resolved config, and configuration backups were preserved.")

    def status(self, state=None) -> None:
        state = self.load_state(required=False) if state is None else state
        if not state:
            print("No app build configuration selected.")
            return
        board = state["board"]
        hardware = state.get("hardware", BOARDS[board])
        print(f"Application : {state['app']}\nBoard       : {board}\nChip        : {BOARDS[board]['chip']}\n"
              f"Jobs        : {self.jobs}\nBSP         : {hardware.get('bsp')}\n"
              f"Flash       : {hardware.get('flash')}\nSPL         : {hardware.get('spl')}\n"
              f"Config      : {self.dot_config}\nBuild       : {self.build_dir}")
        if state["selection_hash"] != self.selection(state["app"], board):
            print("Note: script settings, defconfig or SPL have changed (or legacy state was found). Run config again.")


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(
        description=f"App build entry (without the IMDE CLI). With no command, compile the current configuration without packaging; default to {DEFAULT_APP}/{DEFAULT_BOARD} on first use.",
        add_help=False,
        epilog="Examples: build.sh | build.sh all | build.sh config uvc --board g32s107_evb | build.sh pack fw",
    )
    result.add_argument("action", nargs="?", help="list/boards/config/all/clean/pack/status, or an app name; omit to compile only; all cleans, builds, and packages the current app")
    result.add_argument("name", nargs="?", help="app name for config; all/fw/fs/data for pack")
    result.add_argument("--board", "-b", choices=tuple(BOARDS), help="select a board preset defined in build.py")
    result.add_argument("--chip", "-c", dest="legacy_board", type=canonical_board,
                        choices=tuple(BOARDS), help=argparse.SUPPRESS)
    result.add_argument("--build-dir", "-B", default=BUILD_DIR, help="output directory relative to the SDK root (default: build)")
    result.add_argument("--jobs", "-j", type=int, default=DEFAULT_JOBS, help=f"parallel build jobs (default: {DEFAULT_JOBS})")
    result.add_argument("-h", "--help", "-help", action="help", help="show this help message")
    return result


def main(argv=None) -> int:
    arguments = parser()
    args = arguments.parse_args(argv)
    if args.board and args.legacy_board:
        arguments.error("use --board only; do not combine --board and legacy --chip")
    if args.legacy_board:
        print("Note: --chip is deprecated; use --board " + args.legacy_board + ".")
        args.board = args.legacy_board
    if args.jobs is not None and args.jobs < 1:
        arguments.error("--jobs must be greater than 0")
    compile_only = args.action is None
    if args.action == "build":
        arguments.error("the build subcommand was removed; use build.sh -j8 (compile only) or build.sh all (clean, compile, and package)")
    if args.action not in (None, "list", "boards", "chips", "config", "all", "clean", "pack", "status") and args.action not in APPS:
        arguments.error("unknown command or app; use --help or list")
    if args.name and args.action not in ("config", "pack"):
        arguments.error("this command does not accept a second positional argument")
    if args.action == "config" and args.name and args.name not in APPS:
        arguments.error("unknown app; run list")
    if args.action == "pack" and args.name not in (None, "all", "fw", "firmware", "fs", "data"):
        arguments.error("pack supports only all/fw/fs/data")
    if args.action == "list":
        for name, app in APPS.items():
            print(f"{name:<14} {app['defconfig']}  images={','.join(app['images']) or '-'}")
        return 0
    if args.action in ("boards", "chips"):
        for name, board in BOARDS.items():
            print(f"{name}: chip={board['chip']} BSP={board['bsp']} flash={board['flash']}\n"
                  f"  SPL={board['spl']}")
        return 0
    builder = Builder(Path(__file__).resolve().parent.parent, args.build_dir, args.jobs)
    if args.action == "status":
        builder.status()
        return 0
    with builder.locked():
        if args.action == "config" or args.action in APPS:
            previous = builder.load_state(required=False)
            app = args.action if args.action in APPS else args.name or previous.get("app", DEFAULT_APP)
            board = args.board or previous.get("board", DEFAULT_BOARD)
            state = builder.configure(app, board)
            if args.action != "config":
                builder.build(state)
        elif args.action in (None, "all"):
            state = builder.load_state(required=False)
            if not state:
                board = args.board or DEFAULT_BOARD
                print(f"No configuration selected; using default app {DEFAULT_APP} / {board}.")
                state = builder.configure(DEFAULT_APP, board)
            elif args.board and args.board != state["board"]:
                state = builder.configure(state["app"], args.board)
            else:
                state = builder.current(args.board)
            if args.action == "all":
                print("Full rebuild of the current app: clean -> build -> package (not every app).")
                builder.clean(state)
            builder.build(state, pack=not compile_only)
        elif args.action == "clean":
            if not builder.load_state(required=False):
                print("No app build selection; nothing owned by this script was cleaned.")
            else:
                builder.clean(builder.current(args.board, check_selection=False))
        elif args.action == "pack":
            builder.pack(builder.current(args.board), args.name or "all")
    return 0


if __name__ == "__main__":
    try:
        if sys.version_info < (3, 10):
            raise BuildError("Python 3.10 or newer is required.")
        raise SystemExit(main())
    except KeyboardInterrupt:
        print("\nBuild interrupted.", file=sys.stderr)
        raise SystemExit(130)
    except subprocess.CalledProcessError as error:
        print(f"Error: command failed with exit code {error.returncode}.", file=sys.stderr)
        raise SystemExit(error.returncode if error.returncode > 0 else 1)
    except (BuildError, OSError, ValueError, ImportError) as error:
        print(f"Error: {error}", file=sys.stderr)
        raise SystemExit(1)
