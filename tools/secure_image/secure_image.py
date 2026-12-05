#!/usr/bin/env python3
"""Build, inspect, and verify G32S10X downstream secure boot images.

This is a host release tool.  It owns the security-header serialization only; SPL's
BootROM container remains an input and its 0x17 mode byte is never modified.
When invoked with packing options and no subcommand, it defaults to ``pack``.
"""

from __future__ import annotations

import argparse
import configparser
import hashlib
import json
import os
import struct
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

# Load cryptography only for commands that need signing or encryption.
hashes = serialization = padding = rsa = Cipher = algorithms = modes = None

TOOL_VERSION = "1.0"
SPL_FIRMWARE_SECURE_BOOT_EN_OFFSET = 0x17
SECURITY_HEADER_MAGIC = 0x53424831
# First eight bytes of the SPL container that the boot ROM loads; an input image that starts
# with it already carries an SPL and must not be used as the uboot payload.
SPL_CONTAINER_MAGIC = b"\x06\x05\x04\x03\x02\x55\xaa\x55"
TOTAL_HEADER_SIZE = 580
PARTITION_HEADER_SIZE = 576
# The RSA fields and AES key offsets use a fixed 512-byte slot.
RSA_SLOT_BYTES = 512
# The valid modulus length is 384 bytes for RSA-3072 and 512 bytes for RSA-4096.
RSA_KEY_BYTES = {3072: 384, 4096: 512}
PARTITION_NAME_BYTES = 32
PROTECT_SIGN_ONLY = 0x00000001
PROTECT_SIGN_AND_DECRYPT = 0x00000002
AES_MODE_NAMES = ("aes128-cbc", "aes256-cbc", "aes128-ecb", "aes256-ecb")
CONFIG_SCHEMA_VERSION = 1
# aes_key_cfg_mode values follow SC_AES ASCR.EKEY_MODE.
AES_KEY_CFG_NORMAL = 0
AES_KEY_CFG_MAX = 7
# Modes 1-3 apply to AES-128; modes 4-7 apply to AES-256.
AES_KEY_CFG_128_ONLY = (1, 2, 3)
AES_KEY_CFG_256_ONLY = (4, 5, 6, 7)
# Modes 4-6 store the last 16 bytes of the AES-256 key in the header slot.
AES_KEY_CFG_HALF_DIRECT = (4, 5, 6)
# Modes 3 and 6 combine os_key and user_key; their eFuse material is not reversible.
AES_KEY_CFG_FUSED = (3, 6)
# Required eFuse material lengths, in bytes. The material carries the AES key
# with every 32-bit word byte swapped; see efuse_word_swap() for the measurement.
AES_EFUSE_MATERIAL_LEN = {1: 16, 2: 16, 3: 32, 4: 16, 5: 16, 6: 32, 7: 32}
# File names, header reg_key lengths, and descriptions for each key mode.
AES_KEY_CFG_KEY_FILE = {
    0: ("aes_key256_reg.hex", 0, "reg key（写进统一安全头）"),
    1: ("aes_key128_os.hex", 0, "eFuse os_key"),
    2: ("aes_key128_user.hex", 0, "eFuse user_key"),
    3: ("aes_key128_os_or_user.hex", 0, "eFuse os_key | user_key"),
    4: ("aes_key256_os_reg.hex", 16, "eFuse os_key + reg_key"),
    5: ("aes_key256_user_reg.hex", 16, "eFuse user_key + reg_key"),
    6: ("aes_key256_os_or_user_reg.hex", 16, "eFuse os_key | user_key + reg_key"),
    7: ("aes_key256_os_user.hex", 0, "eFuse {os_key, user_key}"),
}
# Mode 0 uses the AES cipher mode to determine the key length.
AES_KEY_CFG_NORMAL_KEY_LENGTHS = (16, 32)
# The default SDK root is derived from this tool's location.
SDK_ROOT_BY_LOCATION = Path(__file__).resolve().parent.parent.parent
# Installation guidance shown when the cryptography backend is unavailable.
CRYPTO_INSTALL_HINT = (
    "cryptography is required for signing and encryption; install it with "
    "'sudo apt install python3-cryptography' or 'python3 -m pip install cryptography'"
)
# Compatibility fields that do not affect image layout or packaging.
LEGACY_CONFIG_KEYS = ("firmware_offset", "project_type")
# Physical partition table sections of the current autodev profile format; the
# [storage] default= key selects the active one.
STORAGE_PARTITION_SECTIONS = ("storage.nand", "storage.nor")
# [firmware] keys that name a bundle descriptor instead of a partition image.
FIRMWARE_NON_IMAGE_KEYS = ("config",)


class SecureImageError(Exception):
    """A release input or protocol validation error."""


def require_cryptography() -> None:
    """Import cryptography on demand and report an actionable dependency error."""
    global hashes, serialization, padding, rsa, Cipher, algorithms, modes
    if rsa is not None:
        return
    try:
        from cryptography.hazmat.primitives import hashes as hashes
        from cryptography.hazmat.primitives import serialization as serialization
        from cryptography.hazmat.primitives.asymmetric import padding as padding
        from cryptography.hazmat.primitives.asymmetric import rsa as rsa
        from cryptography.hazmat.primitives.ciphers import Cipher as Cipher
        from cryptography.hazmat.primitives.ciphers import algorithms as algorithms
        from cryptography.hazmat.primitives.ciphers import modes as modes
    except ImportError as exc:
        raise SecureImageError(CRYPTO_INSTALL_HINT) from exc


def resolve_sdk_path(raw_path: str, sdk_root: Path) -> Path:
    """Resolve an SDK path; relative paths use the SDK root as their base."""
    candidate = Path(raw_path)
    resolved = candidate if candidate.is_absolute() else sdk_root / candidate
    if not resolved.is_file():
        raise SecureImageError(
            f"cannot resolve {raw_path!r}: looked for {resolved}; set the path to an absolute "
            "path or one relative to the SDK root"
        )
    return resolved.resolve()


def ensure_key_outside_sdk(path: Path, field: str, sdk_root: Path) -> Path:
    """Validate that a key path is outside the SDK tree and return its absolute path."""
    resolved = path.resolve()
    if resolved.is_relative_to(sdk_root.resolve()):
        raise SecureImageError(
            f"{field} {resolved} is inside the SDK tree; key material must stay outside the "
            "repository (see the secure image packaging rules)"
        )
    return resolved


@dataclass(frozen=True)
class PhysicalPartition:
    name: str
    offset: int
    size: int


@dataclass(frozen=True)
class Policy:
    label: str
    attribute: str


@dataclass(frozen=True)
class Layout:
    partitions: tuple[PhysicalPartition, ...]
    policies: tuple[Policy, ...]

    def partition(self, name: str) -> PhysicalPartition:
        for partition in self.partitions:
            if partition.name == name:
                return partition
        raise SecureImageError(f"physical partition not found in the autodev cfg: {name}")

    def policy(self, name: str) -> Policy:
        for policy in self.policies:
            if policy.label == name:
                return policy
        raise SecureImageError(
            f"input image mapping not found for protected partition: {name}"
        )


@dataclass
class Entry:
    name: str
    payload: bytes
    protect_mode: int
    signature: bytes = bytes(RSA_SLOT_BYTES)
    declared_size: int | None = None

    @property
    def payload_size(self) -> int:
        return len(self.payload) if self.declared_size is None else self.declared_size

    @property
    def header_without_signature(self) -> bytes:
        return encode_partition_header(self.name, self.payload_size, self.protect_mode)

    def encoded_header(self) -> bytes:
        header = bytearray(self.header_without_signature)
        header[0x2C : 0x2C + len(self.signature)] = self.signature
        return bytes(header)


def parse_integer(value: str, field: str) -> int:
    try:
        parsed = int(value.strip(), 0)
    except ValueError as exc:
        raise SecureImageError(f"invalid {field}: {value!r}") from exc
    if parsed < 0 or parsed > 0xFFFFFFFF:
        raise SecureImageError(f"{field} is outside uint32 range: {value!r}")
    return parsed


def validate_partition_name(name: str) -> None:
    try:
        encoded = name.encode("ascii")
    except UnicodeEncodeError as exc:
        raise SecureImageError(f"partition name is not ASCII: {name!r}") from exc
    if not 1 <= len(encoded) < PARTITION_NAME_BYTES:
        raise SecureImageError(f"partition name must be 1..31 ASCII bytes: {name!r}")
    if any(byte < 0x20 or byte > 0x7E for byte in encoded):
        raise SecureImageError(f"partition name has non-printable ASCII: {name!r}")


def remove_outer_quotes(value: str) -> str:
    value = value.strip()
    if len(value) >= 2 and value[0] == value[-1] and value[0] in "\"'":
        return value[1:-1]
    return value


def make_physical_partition(name: str, offset_text: str, size_text: str,
                            field: str) -> PhysicalPartition:
    """Validate one table row and return its physical partition."""
    validate_partition_name(name)
    partition = PhysicalPartition(
        name=name,
        offset=parse_integer(offset_text, f"{field}.offset"),
        size=parse_integer(size_text, f"{field}.size"),
    )
    if partition.size == 0:
        raise SecureImageError(f"physical partition has zero capacity: {partition.name}")
    if partition.offset + partition.size > 0x100000000:
        raise SecureImageError(f"physical partition exceeds uint32 Flash space: {partition.name}")
    return partition


def select_storage_section(parser: configparser.ConfigParser) -> str:
    """Return the active ``[storage.<kind>]`` section of an autodev profile file."""
    available = [name for name in STORAGE_PARTITION_SECTIONS if parser.has_section(name)]
    if not available:
        if parser.has_section("spiPartition"):
            raise SecureImageError(
                "autodev cfg uses the retired [spiPartition]/[policyN] layout; export a "
                "profile cfg from the current autodev tool ([storage.nand]/[storage.nor] "
                "plus [firmware])"
            )
        raise SecureImageError(
            "autodev cfg has no [storage.nand]/[storage.nor] partition table"
        )
    if parser.has_option("storage", "default"):
        kind = remove_outer_quotes(parser.get("storage", "default"))
        active = f"storage.{kind}"
        if active not in available:
            raise SecureImageError(
                f"[storage] default={kind} selects a missing [{active}] section"
            )
        return active
    if len(available) > 1:
        raise SecureImageError(
            "autodev cfg describes both [storage.nor] and [storage.nand]; "
            "set [storage] default= to the table this image flashes"
        )
    return available[0]


def parse_storage_partition_table(parser: configparser.ConfigParser) -> list[PhysicalPartition]:
    """Read the ``PartitionN`` rows of the active ``[storage.<kind>]`` section.

    Rows keep the autodev field order ``name,offset,size,mask_flags,manager_mode``
    and may carry further autodev-only fields, which this tool ignores.
    """
    section = select_storage_section(parser)
    partitions: list[PhysicalPartition] = []
    seen_names: set[str] = set()
    index = 0
    while parser.has_option(section, f"Partition{index}"):
        key = f"Partition{index}"
        fields = [field.strip() for field in remove_outer_quotes(parser.get(section, key)).split(",")]
        if len(fields) < 5:
            raise SecureImageError(f"invalid [{section}] {key} entry")
        validate_partition_name(fields[0])
        if fields[0] in seen_names:
            raise SecureImageError(f"duplicate physical partition in autodev cfg: {fields[0]}")
        seen_names.add(fields[0])
        partitions.append(make_physical_partition(fields[0], fields[1], fields[2],
                                                 f"{section}.{key}"))
        index += 1
    if not partitions:
        raise SecureImageError(f"autodev cfg [{section}] lists no PartitionN entry")
    # The loop above stops at the first missing index, so a table numbered
    # 0, 2, 3 would silently lose every row after the gap.
    for option in parser.options(section):
        suffix = option[len("Partition"):]
        if option.startswith("Partition") and suffix.isdigit() and int(suffix) >= index:
            raise SecureImageError(
                f"autodev cfg [{section}] skips Partition{index}: {option} follows "
                f"Partition{index - 1}; the rows must be numbered from 0 without gaps"
            )
    return partitions


def parse_firmware_images(parser: configparser.ConfigParser, cfg_dir: Path,
                          partitions: Iterable[PhysicalPartition]) -> list[Policy]:
    """Map ``[firmware]`` image paths onto partitions of the same name.

    Each ``<partition>=<path>`` key supplies the input image for that partition
    and a relative path is resolved against the cfg directory.
    """
    if not parser.has_section("firmware"):
        return []
    known = {partition.name for partition in partitions}
    policies: list[Policy] = []
    for key, raw_value in parser.items("firmware"):
        if key in FIRMWARE_NON_IMAGE_KEYS or key not in known:
            continue
        value = remove_outer_quotes(raw_value)
        if not value:
            continue
        policies.append(Policy(label=key, attribute=str(cfg_dir / value)))
    return policies


def parse_autodev_cfg(path: Path) -> Layout:
    """Load the partition table and input images from an autodev profile cfg.

    The table lives in ``[storage.nor]``/``[storage.nand]`` and the input images
    in ``[firmware]``; the retired ``[spiPartition]``/``[policyN]`` layout is not
    accepted.
    """
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    try:
        with path.open("r", encoding="utf-8-sig") as cfg_file:
            parser.read_file(cfg_file)
    except OSError as exc:
        raise SecureImageError(f"cannot read autodev cfg {path}: {exc}") from exc
    except configparser.Error as exc:
        raise SecureImageError(f"cannot parse autodev cfg {path}: {exc}") from exc

    partitions = parse_storage_partition_table(parser)
    policies = parse_firmware_images(parser, path.parent, partitions)

    layout = Layout(tuple(partitions), tuple(policies))
    for policy in layout.policies:
        layout.partition(policy.label)
    return layout


def parse_json_layout(config: dict, config_dir: Path) -> Layout:
    """Read the standalone partition layout stored in secure_image.json."""
    raw_partitions = config.get("partitions")
    if raw_partitions is None:
        return Layout((), ())
    if not isinstance(raw_partitions, list):
        raise SecureImageError("config 'partitions' must be a list")

    partitions: list[PhysicalPartition] = []
    policies: list[Policy] = []
    seen: set[str] = set()
    for index, raw in enumerate(raw_partitions):
        if not isinstance(raw, dict):
            raise SecureImageError(f"config.partitions[{index}] must be an object")
        name = raw.get("name")
        if not isinstance(name, str):
            raise SecureImageError(f"config.partitions[{index}].name must be a string")
        validate_partition_name(name)
        if name in seen:
            raise SecureImageError(f"duplicate partition in config.partitions: {name}")
        seen.add(name)

        values: dict[str, int] = {}
        for field in ("offset", "size"):
            value = raw.get(field)
            if isinstance(value, bool) or value is None:
                raise SecureImageError(f"config.partitions[{index}].{field} is required")
            values[field] = parse_integer(str(value), f"config.partitions[{index}].{field}")
        if values["size"] == 0:
            raise SecureImageError(f"config.partitions[{index}].size must not be zero")
        if values["offset"] + values["size"] > 0x100000000:
            raise SecureImageError(
                f"config.partitions[{index}] exceeds uint32 Flash space: {name}"
            )
        partitions.append(PhysicalPartition(name, values["offset"], values["size"]))

        image = raw.get("image", "")
        if image is None:
            image = ""
        if not isinstance(image, str):
            raise SecureImageError(f"config.partitions[{index}].image must be a string")
        if image:
            policies.append(Policy(name, config_path_value(config_dir, image)))

    return Layout(tuple(partitions), tuple(policies))


def read_spl_mode(spl: bytes) -> int:
    if len(spl) <= SPL_FIRMWARE_SECURE_BOOT_EN_OFFSET:
        raise SecureImageError(
            f"spl.bin is shorter than spl_info + 0x{SPL_FIRMWARE_SECURE_BOOT_EN_OFFSET:02x}"
        )
    mode = spl[SPL_FIRMWARE_SECURE_BOOT_EN_OFFSET]
    if mode not in (0, 1):
        raise SecureImageError(f"invalid firmware_secure_boot_en at spl_info + 0x17: {mode}")
    return mode


def parse_mode_argument(value: str | None) -> int | None:
    if value is None:
        return None
    mode = parse_integer(value, "secure_boot")
    if mode not in (0, 1):
        raise SecureImageError("secure_boot must be 0 or 1")
    return mode


def load_config(path: Path) -> dict:
    """Read and validate the tool's JSON configuration file.

    This file is a parameter config; explicit command line arguments win.
    The JSON `partitions` list is the standalone layout input; `cfg_path` is
    an optional autodev-compatible source that takes precedence when present.
    """
    try:
        config = json.loads(path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise SecureImageError(f"cannot read config {path}: {exc}") from exc
    except json.JSONDecodeError as exc:
        raise SecureImageError(f"cannot parse config {path}: {exc}") from exc
    if not isinstance(config, dict):
        raise SecureImageError(f"config must be a JSON object: {path}")
    version = config.get("schema_version")
    if isinstance(version, bool) or version != CONFIG_SCHEMA_VERSION:
        raise SecureImageError(
            f"unsupported config schema_version {version!r} "
            f"(expected {CONFIG_SCHEMA_VERSION})"
        )
    # Report compatibility fields without using them for image layout.
    legacy = sorted(key for key in LEGACY_CONFIG_KEYS if key in config)
    if legacy:
        print(
            f"secure_image: warning: ignoring legacy config field(s) "
            f"{', '.join(legacy)} in {path}; the firmware partition offset is derived from "
            "the SPL size and the current JSON/cfg partition layout are the layout inputs",
            file=sys.stderr,
        )
    return config


def default_config_path(sdk_root: Path) -> Path:
    """Return the default JSON path used when CONFIG_SECURE_IMAGE_CONFIG is empty."""
    return sdk_root / "tools" / "secure_image" / "secure_image.json"


def config_path_value(config_dir: Path, value: object) -> str:
    """Resolve relative paths from the JSON directory; preserve empty values and prefixes."""
    raw = "" if value is None else str(value)
    if not raw:
        return ""
    prefix = "@" if raw.startswith("@") else ""
    candidate = Path(raw.removeprefix("@"))
    if candidate.is_absolute():
        return raw
    if raw in ("~", "~/") or raw.startswith("~/"):
        return str(candidate.expanduser())
    return prefix + str(config_dir / candidate)


def apply_config(args: argparse.Namespace, config: dict, config_dir: Path) -> None:
    """Fill unset parameters from JSON; explicit command-line flags win.

    The build-graph ``pack`` command passes no security parameters from
    ``.config``. Manual ``build`` calls may still provide one-off CLI values.
    Path-like values are resolved against ``config_dir`` rather than the
    current working directory.
    """
    if args.cfg is None and config.get("cfg_path"):
        args.cfg = config_path_value(config_dir, config["cfg_path"])
    if not args.protect and config.get("protect"):
        protect = config["protect"]
        if not isinstance(protect, list):
            raise SecureImageError("config 'protect' must be a list of partition names")
        args.protect = [str(name) for name in protect]
    if not args.partition_image and "partitions" in config:
        raw_partitions = config["partitions"]
        if not isinstance(raw_partitions, list):
            raise SecureImageError("config 'partitions' must be a list")
        partition_images: dict[str, str] = {}
        for index, item in enumerate(raw_partitions):
            if not isinstance(item, dict):
                raise SecureImageError(f"config.partitions[{index}] must be an object")
            if item.get("image"):
                if not isinstance(item.get("name"), str) or not isinstance(item["image"], str):
                    raise SecureImageError(
                        f"config.partitions[{index}] name and image must be strings"
                    )
                partition_images[item["name"]] = item["image"]
        args.partition_image = config_partition_image_values(partition_images, config_dir)
    if not args.partition_image and "partition_images" in config:
        # Keep reading the pre-partitions schema, but let the new partition
        # records remain the single authoritative source when present.
        args.partition_image = config_partition_image_values(config["partition_images"], config_dir)
    crypto = config.get("crypto") or {}
    if not isinstance(crypto, dict):
        raise SecureImageError("config 'crypto' must be an object")
    if args.private_key is None and crypto.get("private_key_path"):
        args.private_key = config_path_value(config_dir, crypto["private_key_path"])
    if args.aes_mode is None and crypto.get("aes_mode") is not None:
        args.aes_mode = parse_integer(str(crypto["aes_mode"]), "crypto.aes_mode")
    if args.aes_key_cfg_mode is None and crypto.get("aes_key_cfg_mode") is not None:
        args.aes_key_cfg_mode = parse_integer(
            str(crypto["aes_key_cfg_mode"]), "crypto.aes_key_cfg_mode"
        )
    if args.aes_key is None and crypto.get("aes_key"):
        args.aes_key = config_path_value(config_dir, crypto["aes_key"])
    if args.aes_iv is None and crypto.get("aes_iv"):
        args.aes_iv = config_path_value(config_dir, crypto["aes_iv"])


def config_partition_image_values(value: object, config_dir: Path) -> list[str]:
    """Convert JSON partition overrides to the CLI-compatible ``name=path`` form.

    The JSON schema uses an object so each partition name has exactly one
    source path. Relative paths follow the same rule as all other JSON paths.
    """
    if not isinstance(value, dict):
        raise SecureImageError("config 'partition_images' must be an object of name: path pairs")
    values: list[str] = []
    for name, path in value.items():
        if not isinstance(name, str) or not isinstance(path, str) or not path:
            raise SecureImageError(
                "config 'partition_images' entries must map a partition name to a non-empty path"
            )
        values.append(f"{name}={config_path_value(config_dir, path)}")
    return values


def key_parameter_hint(args: argparse.Namespace, json_field: str, cli_flag: str) -> str:
    """Return the next place to fill a missing key parameter."""
    if args.command == "pack":
        config = args.config or str(default_config_path(Path(args.sdk_root)))
        return f"crypto.{json_field} in {config}"
    if args.config:
        return f"{cli_flag} or crypto.{json_field} in {args.config}"
    return cli_flag


def bswap_words(data: bytes) -> bytes:
    if len(data) % 4:
        raise SecureImageError("RSA field length is not a multiple of 4")
    return b"".join(data[index : index + 4][::-1] for index in range(0, len(data), 4))


# Measured on the G32S10 EVB board with the on-board AES known-answer test
# (eFuse key source, mode 3): this material makes the engine run the AES-256
# cipher of this key. Every use of eFuse material re-checks the pair, so a
# regression in the conversion fails the build instead of the board.
EFUSE_KAT_MATERIAL = bytes(range(0x20))
EFUSE_KAT_KEY = bytes.fromhex("03020100070605040b0a09080f0e0d0c"
                              "13121110171615141b1a19181f1e1d1c")
_efuse_convention_ok: bool | None = None


def _swap_words(data: bytes) -> bytes:
    """Reverse the bytes inside every 32-bit word."""
    return b"".join(data[index : index + 4][::-1] for index in range(0, len(data), 4))


def efuse_word_swap(data: bytes) -> bytes:
    """Convert AES key bytes to eFuse material, and material back to key bytes.

    The AES engine loads every 32-bit eFuse word with its most significant byte
    as the first key byte, while fuse material and the provisioning header carry
    the bytes in fuse address order. The conversion is therefore a byte swap
    inside every word, and it is its own inverse.

    The first call in a process runs the measured vector above. A mismatch means
    the conversion no longer describes the hardware, so it raises instead of
    producing material that would make the board fail silently after reset.
    """
    global _efuse_convention_ok
    if _efuse_convention_ok is None:
        _efuse_convention_ok = _swap_words(EFUSE_KAT_MATERIAL) == EFUSE_KAT_KEY
    if not _efuse_convention_ok:
        raise SecureImageError(
            "eFuse AES key word swap does not reproduce the measured board vector; "
            "run `secure_image.py self-test` to check the conversion")
    if len(data) % 4:
        raise SecureImageError("eFuse key material length is not a multiple of 4")
    return _swap_words(data)


def read_key_file(value: str, field: str, sdk_root: Path | None = None) -> bytes:
    """Read a key file; accept compact hex text or raw bytes outside the SDK tree."""
    source = Path(value[1:]) if value.startswith("@") else Path(value)
    if sdk_root is not None:
        ensure_key_outside_sdk(source, field, sdk_root)
    try:
        raw = source.read_bytes()
    except OSError as exc:
        raise SecureImageError(
            f"cannot read {field} file {source}: {exc}; {field} must be a readable file path "
            "(inline hex values are no longer accepted)"
        ) from exc
    compact = b"".join(raw.split())
    try:
        text = compact.decode("ascii")
    except UnicodeDecodeError:
        return raw
    if text and len(text) % 2 == 0 and all(char in "0123456789abcdefABCDEF" for char in text):
        return bytes.fromhex(text)
    return raw


def fuse_os_user(os_key: bytes, user_key: bytes) -> bytes:
    """Combine os_key and user_key with a bitwise OR."""
    return bytes(a | b for a, b in zip(os_key, user_key))


def aes_key_from_material(key_cfg_mode: int, material: bytes, reg_key: bytes) -> bytes:
    """Derive the AES key the hardware sees from eFuse material and reg_key.

    The eFuse halves are stored in fuse address order and enter the key word
    swapped (`efuse_word_swap`); the OR of modes 3 and 6 is applied afterwards,
    in key byte order. reg_key comes from the header slot, which already keeps
    its own byte order, so it is used as is.
    """
    if key_cfg_mode in (1, 2, 7):
        return efuse_word_swap(material)
    if key_cfg_mode == 3:
        return fuse_os_user(efuse_word_swap(material[:16]),
                            efuse_word_swap(material[16:32]))
    if key_cfg_mode in (4, 5):
        return efuse_word_swap(material) + reg_key
    if key_cfg_mode == 6:
        return fuse_os_user(efuse_word_swap(material[:16]),
                            efuse_word_swap(material[16:32])) + reg_key
    raise SecureImageError(f"aes_key_cfg_mode {key_cfg_mode} carries no eFuse material")


def derived_efuse_material(key_cfg_mode: int, aes_key: bytes) -> bytes:
    """Derive the eFuse material that programs ``aes_key`` for a key storage mode.

    Modes 3 and 6 OR the two fuse halves, so the key does not identify a unique
    material pair. The material is synthesized with the whole key in the first
    half and a zero second half, which the engine reads back as the same key.
    """
    if key_cfg_mode in (1, 2, 7):
        return efuse_word_swap(aes_key)
    if key_cfg_mode in (4, 5):
        return efuse_word_swap(aes_key[:16])
    if key_cfg_mode in (3, 6):
        return efuse_word_swap(aes_key[:16]) + bytes(16)
    return b""


def resolve_efuse_material(key_cfg_mode: int, aes_key: bytes) -> bytes:
    """Return the eFuse material that programs the AES key for a key storage mode."""
    material = derived_efuse_material(key_cfg_mode, aes_key)
    if not material:
        raise SecureImageError(
            f"aes_key_cfg_mode {key_cfg_mode} carries no eFuse material"
        )
    required = AES_EFUSE_MATERIAL_LEN[key_cfg_mode]
    if len(material) != required:
        raise SecureImageError(
            f"aes_key_cfg_mode {key_cfg_mode} requires {required} bytes of eFuse material, "
            f"derived {len(material)}"
        )
    return material


def aes_parameters(args: argparse.Namespace) -> tuple[int, bytes, bytes, int, bytes]:
    """Return the AES mode, key, IV, key-storage mode, and eFuse material."""
    # Report the missing key parameter directly.
    if args.aes_key is None:
        hint = key_parameter_hint(args, "aes_key", "--aes-key")
        raise SecureImageError(f"secure mode requires an AES key; set {hint}")
    mode = args.aes_mode
    if not 0 <= mode < len(AES_MODE_NAMES):
        raise SecureImageError("aes mode must be 0..3")
    is_ecb = mode in (2, 3)
    if args.aes_iv is None and not is_ecb:
        hint = key_parameter_hint(args, "aes_iv", "--aes-iv")
        raise SecureImageError(f"CBC mode requires an AES IV; set {hint}")
    key_cfg_mode = args.aes_key_cfg_mode if args.aes_key_cfg_mode is not None else AES_KEY_CFG_NORMAL
    if not AES_KEY_CFG_NORMAL <= key_cfg_mode <= AES_KEY_CFG_MAX:
        raise SecureImageError(f"aes_key_cfg_mode must be 0..{AES_KEY_CFG_MAX}")
    is_aes128 = mode in (0, 2)
    if key_cfg_mode in AES_KEY_CFG_128_ONLY and not is_aes128:
        raise SecureImageError(
            f"aes_key_cfg_mode {key_cfg_mode} only applies to AES-128 aes_mode "
            f"(0 or 2), got aes_mode {mode}"
        )
    if key_cfg_mode in AES_KEY_CFG_256_ONLY and is_aes128:
        raise SecureImageError(
            f"aes_key_cfg_mode {key_cfg_mode} only applies to AES-256 aes_mode "
            f"(1 or 3), got aes_mode {mode}"
        )
    sdk_root = Path(args.sdk_root)
    aes_key = read_key_file(args.aes_key, "AES key", sdk_root)
    required_key_len = 16 if is_aes128 else 32
    if len(aes_key) != required_key_len:
        raise SecureImageError(
            f"AES mode {mode} requires a {required_key_len}-byte AES key, got {len(aes_key)}"
        )
    if key_cfg_mode == AES_KEY_CFG_NORMAL:
        efuse_material = b""
    else:
        efuse_material = resolve_efuse_material(key_cfg_mode, aes_key)
    if args.aes_iv is None:
        # ECB has no IV; keep the fixed-size header field deterministic.
        iv = bytes(16)
    else:
        iv = read_key_file(args.aes_iv, "AES IV", sdk_root)
        if len(iv) != 16:
            raise SecureImageError(f"AES IV must be 16 bytes, got {len(iv)}")
    return mode, aes_key, iv, key_cfg_mode, efuse_material


def aes_header_key_slot(key_cfg_mode: int, aes_key: bytes) -> bytes:
    """Return the 32-byte AES key slot stored in the security header."""
    if key_cfg_mode == AES_KEY_CFG_NORMAL:
        return aes_key.ljust(32, b"\x00")[:32]
    if key_cfg_mode in AES_KEY_CFG_HALF_DIRECT:
        return aes_key[16:32].ljust(32, b"\x00")
    return bytes(32)


def efuse_key_bytes(key_cfg_mode: int, efuse_material: bytes) -> bytes:
    """Return the eFuse bytes; mode 0 has no eFuse material."""
    if key_cfg_mode == AES_KEY_CFG_NORMAL:
        return b""
    return efuse_material


def encrypt_or_decrypt(payload: bytes, mode: int, key: bytes, iv: bytes, encrypt: bool) -> bytes:
    require_cryptography()
    if len(payload) == 0 or len(payload) % 64:
        raise SecureImageError("AES payload must be non-zero and 64-byte aligned")
    if mode in (0, 2):
        if len(key) < 16:
            raise SecureImageError("AES-128 requires a 16-byte key")
        key = key[:16]
    elif mode in (1, 3):
        if len(key) != 32:
            raise SecureImageError("AES-256 requires a 32-byte key")
    else:
        raise SecureImageError(f"unsupported AES mode: {mode}")
    cipher_mode = modes.CBC(iv) if mode in (0, 1) else modes.ECB()
    operation = Cipher(algorithms.AES(key), cipher_mode).encryptor() if encrypt else \
        Cipher(algorithms.AES(key), cipher_mode).decryptor()
    return operation.update(payload) + operation.finalize()


def load_private_key(path: Path) -> rsa.RSAPrivateKey:
    require_cryptography()
    try:
        key = serialization.load_pem_private_key(path.read_bytes(), password=None)
    except (OSError, ValueError, TypeError) as exc:
        raise SecureImageError(f"cannot load RSA private key {path}: {exc}") from exc
    if not isinstance(key, rsa.RSAPrivateKey) or key.key_size not in RSA_KEY_BYTES:
        raise SecureImageError(
            "RSA private key must be one of " + "/".join(f"RSA-{bits}" for bits in sorted(RSA_KEY_BYTES))
        )
    return key


def load_public_key(path: Path) -> rsa.RSAPublicKey:
    require_cryptography()
    try:
        encoded = path.read_bytes()
        try:
            key = serialization.load_pem_public_key(encoded)
        except ValueError:
            key = serialization.load_pem_private_key(encoded, password=None).public_key()
    except (OSError, ValueError, TypeError) as exc:
        raise SecureImageError(f"cannot load RSA public key {path}: {exc}") from exc
    if not isinstance(key, rsa.RSAPublicKey) or key.key_size not in RSA_KEY_BYTES:
        raise SecureImageError(
            "RSA public key must be one of " + "/".join(f"RSA-{bits}" for bits in sorted(RSA_KEY_BYTES))
        )
    return key


def selected_rsa_bytes(args: argparse.Namespace) -> int:
    """Return the RSA modulus length for inspect, defaulting to 512 bytes."""
    return getattr(args, "rsa_bytes", None) or RSA_SLOT_BYTES


def resolve_rsa_bytes(args: argparse.Namespace,
                      key: "rsa.RSAPublicKey | None" = None) -> int:
    """Resolve the RSA modulus length from the option or the supplied key."""
    declared = getattr(args, "rsa_bytes", None)
    from_key = key_bytes_for_bits(key.key_size) if key is not None else None
    if declared and from_key and declared != from_key:
        raise SecureImageError(
            f"--rsa-bytes {declared} conflicts with the supplied RSA-{key.key_size} key"
        )
    return declared or from_key or RSA_SLOT_BYTES


def key_bytes_for_bits(bits: int) -> int:
    """Map an RSA key size to its valid modulus length."""
    if bits not in RSA_KEY_BYTES:
        raise SecureImageError(
            f"unsupported RSA key size: {bits} bit (expected one of {sorted(RSA_KEY_BYTES)})"
        )
    return RSA_KEY_BYTES[bits]


def public_key_from_encoded_modulus(encoded_n: bytes, exponent: int = 65537) -> rsa.RSAPublicKey:
    """Reconstruct an RSA public key from the encoded modulus and exponent."""
    require_cryptography()
    if len(encoded_n) not in RSA_KEY_BYTES.values():
        raise SecureImageError(
            f"security header rsa_n is not one of {sorted(RSA_KEY_BYTES.values())} bytes"
        )
    modulus = int.from_bytes(bswap_words(encoded_n), "big")
    try:
        return rsa.RSAPublicNumbers(exponent, modulus).public_key()
    except ValueError as exc:
        raise SecureImageError(
            f"security header rsa_n is not a valid RSA-{len(encoded_n) * 8} modulus"
        ) from exc


def encoded_modulus(key: rsa.RSAPrivateKey | rsa.RSAPublicKey) -> bytes:
    """Encode the RSA modulus using the valid slot length for its key size."""
    require_cryptography()
    modulus = key.public_key().public_numbers().n if isinstance(key, rsa.RSAPrivateKey) else key.public_numbers().n
    return bswap_words(modulus.to_bytes(key_bytes_for_bits(key.key_size), "big"))


def sign_pss(key: rsa.RSAPrivateKey, message: bytes) -> bytes:
    require_cryptography()
    signature = key.sign(
        message,
        padding.PSS(mgf=padding.MGF1(hashes.SHA256()), salt_length=32),
        hashes.SHA256(),
    )
    if len(signature) != key_bytes_for_bits(key.key_size):
        raise SecureImageError(
            f"RSA-{key.key_size} did not generate a {key_bytes_for_bits(key.key_size)}-byte signature"
        )
    return bswap_words(signature)


def verify_pss(key: rsa.RSAPublicKey, encoded_signature: bytes, message: bytes, label: str) -> None:
    require_cryptography()
    if len(encoded_signature) != key_bytes_for_bits(key.key_size):
        raise SecureImageError(
            f"{label}: RSA signature is not {key_bytes_for_bits(key.key_size)} bytes"
        )
    try:
        key.verify(
            bswap_words(encoded_signature),
            message,
            padding.PSS(mgf=padding.MGF1(hashes.SHA256()), salt_length=32),
            hashes.SHA256(),
        )
    except Exception as exc:
        raise SecureImageError(f"{label}: RSA-PSS verification failed") from exc


def align_up(value: int, alignment: int) -> int:
    return (value + alignment - 1) // alignment * alignment


def encode_total_header(encoded_n: bytes, aes_key: bytes, aes_iv: bytes, aes_mode: int,
                        count: int, key_cfg_mode: int = AES_KEY_CFG_NORMAL) -> bytes:
    if len(encoded_n) not in RSA_KEY_BYTES.values() or len(aes_key) != 32 or len(aes_iv) != 16:
        raise SecureImageError("invalid total-header field size")
    header = bytearray(TOTAL_HEADER_SIZE)
    struct.pack_into("<II", header, 0, SECURITY_HEADER_MAGIC, count)
    # Leave the unused slot tail zero-filled for RSA-3072.
    header[0x008 : 0x008 + len(encoded_n)] = encoded_n
    # Key and IV are stored word swapped: the SPL copies each slot word straight
    # into ASKY/ASIV (secure_hw.c sb_aes_read_word), the same byte order the
    # modulus slot uses.
    header[0x208 : 0x208 + 32] = bswap_words(aes_key)
    header[0x228 : 0x228 + 16] = bswap_words(aes_iv)
    header[0x238] = aes_mode
    # 0x239 keeps its zero default: it is the AES key scramble switch, and the images
    # built here never turn it on.
    header[0x23A] = key_cfg_mode
    return bytes(header)


def encode_partition_header(name: str, payload_size: int, protect_mode: int) -> bytes:
    validate_partition_name(name)
    if payload_size == 0 or payload_size > 0xFFFFFFFF:
        raise SecureImageError(f"payload size is invalid for {name}: {payload_size}")
    if protect_mode not in (PROTECT_SIGN_ONLY, PROTECT_SIGN_AND_DECRYPT):
        raise SecureImageError(f"invalid protect mode for {name}")
    header = bytearray(PARTITION_HEADER_SIZE)
    name_bytes = name.encode("ascii")
    header[: len(name_bytes)] = name_bytes
    struct.pack_into("<III", header, 0x20, 0, payload_size, protect_mode)
    return bytes(header)


def entry_signing_prefix(entry: Entry, total_header: bytes | None) -> bytes:
    header = entry.header_without_signature
    prefix = header[:0x2C] + header[0x22C:]
    return (total_header + prefix) if total_header is not None else prefix


def parse_partition_images(values: Iterable[str]) -> dict[str, Path]:
    images: dict[str, Path] = {}
    for value in values:
        name, separator, raw_path = value.partition("=")
        if not separator or not name or not raw_path:
            raise SecureImageError("--partition-image must be physical-name=path")
        validate_partition_name(name)
        if name in images:
            raise SecureImageError(f"duplicate --partition-image for {name}")
        images[name] = Path(raw_path)
    return images


def load_uboot_image(path: Path, layout: Layout | None) -> bytes:
    """Return the application firmware configured as the uboot partition image.

    The JSON ``image`` field of the uboot partition is authoritative for the payload, so the
    image the customer selects is exactly the one that gets signed and encrypted. Files that
    already carry an SPL prefix or a security header are rejected: the build adds both itself,
    and packaging either one again would produce an image the boot ROM cannot accept.
    """
    try:
        data = path.read_bytes()
    except OSError as exc:
        raise SecureImageError(f"cannot read uboot image {path}: {exc}") from exc
    if not data:
        raise SecureImageError(f"uboot image {path} is empty")
    if data.startswith(SPL_CONTAINER_MAGIC):
        raise SecureImageError(
            f"uboot image {path} starts with an SPL container header; provide the application "
            "firmware without an SPL prefix, the build prepends the SPL itself"
        )
    if len(data) >= 4 and struct.unpack_from("<I", data)[0] == SECURITY_HEADER_MAGIC:
        raise SecureImageError(
            f"uboot image {path} already contains a secure image header; provide the raw "
            "application firmware, the build signs and encrypts it"
        )
    if layout is not None:
        capacity = layout.partition("uboot").size
        padded = align_up(len(data), 64)
        if padded > capacity:
            raise SecureImageError(
                f"uboot image {path} occupies 0x{padded:x} bytes after padding, which exceeds "
                f"the uboot partition size 0x{capacity:x}"
            )
    return data


def payload_for_partition(layout: Layout, overrides: dict[str, Path], name: str) -> bytes:
    layout.partition(name)
    path = overrides.get(name)
    if path is None:
        try:
            path = Path(layout.policy(name).attribute)
        except SecureImageError as exc:
            raise SecureImageError(
                f"no input image for protected partition {name}; set its JSON 'image' "
                "field, map it in the autodev cfg, or pass --partition-image"
            ) from exc
    if not str(path):
        raise SecureImageError(f"no image path for protected partition {name}")
    try:
        return path.read_bytes()
    except OSError as exc:
        raise SecureImageError(f"cannot read protected partition image {name} at {path}: {exc}") from exc


def protected_partitions(layout: Layout, requested: Iterable[str]) -> list[str]:
    protected = ["uboot"]
    for name in requested:
        validate_partition_name(name)
        layout.partition(name)
        if name == "uboot":
            continue
        if name not in protected:
            protected.append(name)
    return protected


def write_atomic(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(prefix=f".{path.name}.", dir=path.parent)
    try:
        with os.fdopen(descriptor, "wb") as output:
            output.write(data)
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, path)
    except BaseException:
        try:
            os.unlink(temporary)
        except FileNotFoundError:
            pass
        raise


def artifact_paths(args: argparse.Namespace) -> Path:
    return Path(args.artifact_dir) if args.artifact_dir else Path(args.output).parent / "secure_image_artifacts"


def build_manifest(mode: int, layout: Layout, output: Path, firmware_offset: int | None,
                   source_size: int, entries: list[Entry], header_size: int = 0) -> dict:
    """Build the output manifest and include physical layout when available."""
    has_layout = bool(layout.partitions)
    partitions: list[dict] = []
    for entry in entries:
        record: dict = {"name": entry.name}
        if has_layout:
            physical = layout.partition(entry.name)
            record["physical_offset"] = physical.offset
            record["physical_capacity"] = physical.size
        record["payload_size"] = entry.payload_size
        record["protect_mode"] = entry.protect_mode
        record["signature_coverage"] = (
            "total-header+entry+ciphertext" if entry.protect_mode == PROTECT_SIGN_AND_DECRYPT
            else "entry+plaintext"
        )
        partitions.append(record)
    return {
        "tool_version": TOOL_VERSION,
        "firmware_secure_boot_en": mode,
        "output": str(output),
        "firmware_partition_offset": firmware_offset,
        "source_zero_size": source_size,
        "secure_header_size": header_size,
        "partitions": partitions,
    }


def write_ordinary_image(args: argparse.Namespace, output_path: Path, spl: bytes,
                         zero: bytes, layout: Layout, mode: int) -> None:
    """Emit an ordinary image with an optional SPL prefix."""
    write_atomic(output_path, spl + zero)
    # The ordinary image also places the payload immediately after the SPL.
    manifest = build_manifest(mode, layout, output_path, len(spl), len(zero), [])
    artifacts = artifact_paths(args)
    artifacts.mkdir(parents=True, exist_ok=True)
    (artifacts / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(manifest, sort_keys=True))


def command_build(args: argparse.Namespace) -> int:
    prepend_setting = getattr(args, "prepend_spl", None)
    prepend_spl = (args.spl is not None if prepend_setting is None else prepend_setting)
    spl_path = Path(args.spl) if args.spl else None
    zero_path = Path(args.zero)
    output_path = Path(args.output)
    try:
        spl = spl_path.read_bytes() if spl_path else b""
        zero = zero_path.read_bytes()
    except OSError as exc:
        raise SecureImageError(f"cannot read build input: {exc}") from exc
    if not zero:
        raise SecureImageError("zero.bin must not be empty")
    requested_mode = parse_mode_argument(args.secure_boot)
    mode = read_spl_mode(spl) if spl else requested_mode
    if mode is None:
        raise SecureImageError(
            "secure image without an SPL prefix requires --secure-boot 1"
        )
    if requested_mode is not None and requested_mode != mode:
        raise SecureImageError(
            f"secure_boot={requested_mode} conflicts with spl_info + 0x17 value {mode}"
        )
    if prepend_spl and not spl:
        raise SecureImageError("SPL prepending requires --spl")
    if not prepend_spl:
        spl = b""
    config: dict = {}
    config_dir = Path.cwd()
    # JSON provides persistent security parameters; CLI flags override them for this build.
    if args.config:
        config_path = Path(args.config)
        config = load_config(config_path)
        config_dir = config_path.parent
        apply_config(args, config, config_path.parent)
    if args.aes_mode is None:
        args.aes_mode = 1
    overrides = parse_partition_images(args.partition_image)

    uboot_image = overrides.get("uboot")
    if mode == 0:
        # Ordinary images use only the SPL mode byte; autodev layout is not consumed.
        if uboot_image is not None:
            zero = load_uboot_image(uboot_image, None)
        write_ordinary_image(args, output_path, spl, zero, Layout((), ()), 0)
        return 0

    # A supplied .cfg remains the autodev-compatible source. Without it, use the
    # standalone layout saved in JSON so manual JSON configuration is sufficient.
    if args.cfg and Path(args.cfg).is_file():
        layout = parse_autodev_cfg(Path(args.cfg))
    elif args.cfg and not config.get("partitions"):
        layout = parse_autodev_cfg(Path(args.cfg))
    else:
        layout = parse_json_layout(config, config_dir)
    if not layout.partitions:
        raise SecureImageError(
            "secure mode requires a partition table; provide a valid .cfg or configure "
            "the JSON 'partitions' list"
        )
    # A configured uboot image replaces the --payload input for this build.
    if uboot_image is not None:
        zero = load_uboot_image(uboot_image, layout)

    # FPGA receives the security image without an SPL; NAND keeps the SPL prefix.
    firmware_offset = len(spl)
    key = None
    if args.private_key:
        key_path = ensure_key_outside_sdk(Path(args.private_key), "private key", Path(args.sdk_root))
        key = load_private_key(key_path)
    if key is None:
        hint = key_parameter_hint(args, "private_key_path", "--private-key")
        raise SecureImageError(f"secure mode requires a private key; set {hint}")
    aes_mode, aes_key, iv, key_cfg_mode, efuse_material = aes_parameters(args)
    key_slot = aes_header_key_slot(key_cfg_mode, aes_key)
    protects = protected_partitions(layout, args.protect)

    n_bytes = key_bytes_for_bits(key.key_size)
    padded_zero = zero.ljust(align_up(len(zero), 64), b"\x00")
    ciphertext = encrypt_or_decrypt(padded_zero, aes_mode, aes_key, iv, encrypt=True)
    entries: list[Entry] = [Entry("uboot", ciphertext, PROTECT_SIGN_AND_DECRYPT)]
    for name in protects[1:]:
        plaintext = payload_for_partition(layout, overrides, name)
        if not plaintext:
            raise SecureImageError(f"protected partition image must not be empty: {name}")
        entries.append(Entry(name, plaintext, PROTECT_SIGN_ONLY))

    header_size = TOTAL_HEADER_SIZE + len(entries) * PARTITION_HEADER_SIZE
    uboot_capacity = layout.partition("uboot").size
    image_size = len(spl) + header_size + len(ciphertext)
    if image_size > uboot_capacity:
        raise SecureImageError(
            f"the image occupies 0x{image_size:x} bytes (SPL 0x{len(spl):x} + headers "
            f"0x{header_size:x} + payload 0x{len(ciphertext):x}), which exceeds the uboot "
            f"partition size 0x{uboot_capacity:x}"
        )

    total_header = encode_total_header(
        encoded_modulus(key), key_slot, iv, aes_mode, len(entries), key_cfg_mode
    )
    for entry in entries:
        signed_total = total_header if entry.protect_mode == PROTECT_SIGN_AND_DECRYPT else None
        entry.signature = sign_pss(key, entry_signing_prefix(entry, signed_total) + entry.payload)
    partition_headers = b"".join(entry.encoded_header() for entry in entries)
    combined = spl + total_header + partition_headers + ciphertext
    write_atomic(output_path, combined)

    artifacts = artifact_paths(args)
    artifacts.mkdir(parents=True, exist_ok=True)
    # rsa_mod_n.bin contains only the valid modulus bytes used for the eFuse fingerprint.
    encoded_n = total_header[0x008 : 0x008 + n_bytes]
    write_atomic(artifacts / "rsa_mod_n.bin", encoded_n)
    write_atomic(artifacts / "rsa_mod_n_sha256.bin", bswap_words(hashlib.sha256(encoded_n).digest()))
    efuse_key = efuse_key_bytes(key_cfg_mode, efuse_material)
    if efuse_key:
        # The autodev tool controls whether and when this material is programmed.
        write_atomic(artifacts / "key.bin", efuse_key)
    manifest = build_manifest(mode, layout, output_path, firmware_offset, len(zero), entries, header_size)
    manifest["combined_size"] = len(combined)
    manifest["payload_size"] = len(ciphertext)
    manifest["aes_mode"] = aes_mode
    manifest["aes_key_cfg_mode"] = key_cfg_mode
    manifest["efuse_key_size"] = len(efuse_key)
    manifest["rsa_bits"] = key.key_size
    manifest["rsa_bytes"] = n_bytes
    (artifacts / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(manifest, sort_keys=True))
    return 0


def parse_secure_image(image: bytes, firmware_offset: int,
                       rsa_bytes: int = RSA_SLOT_BYTES) -> tuple[bytes, list[Entry], int]:
    if firmware_offset < 0 or len(image) < firmware_offset + TOTAL_HEADER_SIZE:
        raise SecureImageError("combined image is too short for the security header")
    total_header = image[firmware_offset : firmware_offset + TOTAL_HEADER_SIZE]
    magic, count = struct.unpack_from("<II", total_header)
    if magic != SECURITY_HEADER_MAGIC:
        raise SecureImageError("security header marker is absent at firmware partition offset")
    if any(total_header[0x23B:]):
        raise SecureImageError("security header reserved bytes are not zero")
    if total_header[0x238] not in range(4) or total_header[0x239] != 0:
        raise SecureImageError("security header AES settings are unsupported")
    key_cfg_mode = total_header[0x23A]
    if not AES_KEY_CFG_NORMAL <= key_cfg_mode <= AES_KEY_CFG_MAX:
        raise SecureImageError(f"security header aes_key_cfg_mode is out of range: {key_cfg_mode}")
    is_aes128 = total_header[0x238] in (0, 2)
    if key_cfg_mode in AES_KEY_CFG_128_ONLY and not is_aes128:
        raise SecureImageError("security header aes_key_cfg_mode only applies to AES-128 modes")
    if key_cfg_mode in AES_KEY_CFG_256_ONLY and is_aes128:
        raise SecureImageError("security header aes_key_cfg_mode only applies to AES-256 modes")
    header_size = TOTAL_HEADER_SIZE + count * PARTITION_HEADER_SIZE
    if header_size > len(image) - firmware_offset:
        raise SecureImageError("security header partition_count exceeds combined image size")
    entries: list[Entry] = []
    for index in range(count):
        offset = firmware_offset + TOTAL_HEADER_SIZE + index * PARTITION_HEADER_SIZE
        raw = image[offset : offset + PARTITION_HEADER_SIZE]
        nul = raw[:PARTITION_NAME_BYTES].find(b"\x00")
        if nul <= 0 or any(raw[nul + 1 : PARTITION_NAME_BYTES]):
            raise SecureImageError(f"security header entry {index} has invalid partition name encoding")
        try:
            name = raw[:nul].decode("ascii")
        except UnicodeDecodeError as exc:
            raise SecureImageError(f"security header entry {index} has non-ASCII partition name") from exc
        validate_partition_name(name)
        partition_offset, payload_size, protect_mode = struct.unpack_from("<III", raw, 0x20)
        if partition_offset != 0 or payload_size == 0 or protect_mode not in (PROTECT_SIGN_ONLY, PROTECT_SIGN_AND_DECRYPT):
            raise SecureImageError(f"security header entry {index} has invalid fields")
        if any(raw[0x22C:]):
            raise SecureImageError(f"security header entry {index} reserved bytes are not zero")
        if any(raw[0x2C + rsa_bytes : 0x2C + RSA_SLOT_BYTES]):
            raise SecureImageError(
                f"security header entry {index} signature slot tail is not zero"
            )
        entries.append(Entry(name, b"", protect_mode, raw[0x2C : 0x2C + rsa_bytes], payload_size))
    return total_header, entries, header_size


def inspect_dict(spl: bytes, image: bytes, rsa_bytes: int = RSA_SLOT_BYTES) -> dict:
    mode = read_spl_mode(spl) if spl else 1
    result: dict = {
        "tool_version": TOOL_VERSION,
        "firmware_secure_boot_en": mode,
        "spl_size": len(spl),
        "combined_size": len(image),
    }
    if mode == 0:
        result["layout"] = "ordinary"
        result["payload_offset"] = len(spl)
        return result
    # Derive the security-header offset from the SPL size.
    firmware_offset = len(spl)
    total_header, entries, header_size = parse_secure_image(image, firmware_offset, rsa_bytes)
    result.update(
        {
            "layout": "secure",
            "rsa_bits": rsa_bytes * 8,
            "rsa_bytes": rsa_bytes,
            "firmware_partition_offset": firmware_offset,
            "secure_header_offset": firmware_offset,
            "secure_header_size": header_size,
            "payload_offset": firmware_offset + header_size,
            "aes_mode": total_header[0x238],
            "partition_count": len(entries),
            "partitions": [
                {
                    "name": entry.name,
                    "payload_size": entry.payload_size,
                    "protect_mode": entry.protect_mode,
                }
                for entry in entries
            ],
        }
    )
    return result


def command_inspect(args: argparse.Namespace) -> int:
    try:
        spl = Path(args.spl).read_bytes() if args.spl else b""
        image = Path(args.image).read_bytes()
    except OSError as exc:
        raise SecureImageError(f"cannot read inspect input: {exc}") from exc
    print(json.dumps(inspect_dict(spl, image, selected_rsa_bytes(args)), indent=2, sort_keys=True))
    return 0


def command_verify(args: argparse.Namespace) -> int:
    try:
        spl = Path(args.spl).read_bytes() if args.spl else b""
        image = Path(args.image).read_bytes()
    except OSError as exc:
        raise SecureImageError(f"cannot read verify input: {exc}") from exc
    requested_mode = parse_mode_argument(args.secure_boot)
    mode = read_spl_mode(spl) if spl else (requested_mode if requested_mode is not None else 1)
    if requested_mode is not None and requested_mode != mode:
        raise SecureImageError(
            f"secure_boot={requested_mode} conflicts with spl_info + 0x17 value {mode}"
        )
    if mode == 0:
        expected = spl + Path(args.zero).read_bytes() if args.zero else None
        if expected is not None and image != expected:
            raise SecureImageError("ordinary combined image is not spl.bin + zero.bin")
        print(json.dumps({"firmware_secure_boot_en": 0, "verified": "ordinary"}, sort_keys=True))
        return 0

    # Keep the SPL and security header adjacent with no padding.
    offset = len(spl)
    if spl and (len(image) < len(spl) or image[: len(spl)] != spl):
        raise SecureImageError("combined image does not start with the supplied spl.bin")
    # The autodev cfg is needed only when sign-only partitions require input images.
    layout = parse_autodev_cfg(Path(args.cfg)) if args.cfg else Layout((), ())
    supplied_public_key = load_public_key(Path(args.public_key)) if args.public_key else None
    rsa_bytes = resolve_rsa_bytes(args, supplied_public_key)
    total_header, entries, header_size = parse_secure_image(image, offset, rsa_bytes)
    if any(total_header[0x008 + rsa_bytes : 0x008 + RSA_SLOT_BYTES]):
        raise SecureImageError("security header rsa_n slot tail is not zero")
    header_modulus = total_header[0x008 : 0x008 + rsa_bytes]
    public_key = public_key_from_encoded_modulus(header_modulus, args.rsa_exponent)
    if supplied_public_key is not None and header_modulus != encoded_modulus(supplied_public_key):
        raise SecureImageError("security header rsa_n does not match the supplied public key")
    overrides = parse_partition_images(args.partition_image)
    payload_offset = offset + header_size
    decrypt_entry: Entry | None = None
    for entry in entries:
        if entry.protect_mode == PROTECT_SIGN_AND_DECRYPT:
            if entry.name != "uboot":
                raise SecureImageError("SIGN_AND_DECRYPT is only valid for uboot")
            if decrypt_entry is not None:
                raise SecureImageError("multiple SIGN_AND_DECRYPT entries are not supported")
            end = payload_offset + entry.payload_size
            if end > len(image):
                raise SecureImageError("encrypted zero.bin is outside the combined image")
            actual_payload = image[payload_offset:end]
            prefix = entry_signing_prefix(entry, total_header)
            verify_pss(public_key, entry.signature, prefix + actual_payload, entry.name)
            decrypt_entry = Entry(entry.name, actual_payload, entry.protect_mode, entry.signature)
        else:
            actual_payload = payload_for_partition(layout, overrides, entry.name)
            if len(actual_payload) != entry.payload_size:
                raise SecureImageError(f"protected partition length changed since signing: {entry.name}")
            verify_pss(public_key, entry.signature, entry_signing_prefix(entry, None) + actual_payload, entry.name)
    if decrypt_entry is None:
        raise SecureImageError("secure image has no uboot SIGN_AND_DECRYPT entry")
    key_cfg_mode = total_header[0x23A]
    aes_mode = total_header[0x238]
    # The header keeps the hardware byte order; swap back before decrypting.
    header_slot = bswap_words(total_header[0x208 : 0x208 + 32])
    decrypted = False
    if key_cfg_mode == AES_KEY_CFG_NORMAL:
        # The complete key is carried in the image; decrypt and compare in place.
        plaintext = encrypt_or_decrypt(
            decrypt_entry.payload, aes_mode, header_slot,
            bswap_words(total_header[0x228 : 0x228 + 16]),
            encrypt=False,
        )
        if args.zero:
            source = Path(args.zero).read_bytes()
            if plaintext != source.ljust(len(plaintext), b"\x00"):
                raise SecureImageError("AES plaintext does not match zero.bin plus zero padding")
        decrypted = True
    elif args.aes_key:
        # eFuse modes require the AES key; CBC also requires the original IV.
        if args.aes_iv is None and aes_mode in (0, 1):
            raise SecureImageError("verifying an eFuse-key CBC image requires --aes-iv")
        sdk_root = Path(args.sdk_root)
        key = read_key_file(args.aes_key, "AES key", sdk_root)
        iv = (bytes(16) if args.aes_iv is None
              else read_key_file(args.aes_iv, "AES IV", sdk_root))
        if len(iv) != 16:
            raise SecureImageError(f"AES IV must be 16 bytes, got {len(iv)}")
        plaintext = encrypt_or_decrypt(decrypt_entry.payload, aes_mode, key, iv, encrypt=False)
        if args.zero:
            source = Path(args.zero).read_bytes()
            if plaintext != source.ljust(len(plaintext), b"\x00"):
                raise SecureImageError("AES plaintext does not match zero.bin plus zero padding")
        decrypted = True
    result = {
        "firmware_secure_boot_en": 1,
        "verified": "secure",
        "partition_count": len(entries),
        "aes_key_cfg_mode": key_cfg_mode,
        "aes_decrypt_checked": decrypted,
    }
    print(json.dumps(result, sort_keys=True))
    return 0


def command_export_key(args: argparse.Namespace) -> int:
    """Write the eFuse burn file for a key source mode."""
    key_cfg_mode = args.aes_key_cfg_mode if args.aes_key_cfg_mode is not None else AES_KEY_CFG_NORMAL
    if not AES_KEY_CFG_NORMAL <= key_cfg_mode <= AES_KEY_CFG_MAX:
        raise SecureImageError(f"aes_key_cfg_mode must be 0..{AES_KEY_CFG_MAX}")
    if key_cfg_mode == AES_KEY_CFG_NORMAL:
        print(json.dumps({
            "aes_key_cfg_mode": 0,
            "output": None,
            "note": "mode 0 key is carried in the total header; no eFuse burn file",
        }, sort_keys=True))
        return 0
    if args.aes_key is None:
        raise SecureImageError("export-key requires --aes-key for aes_key_cfg_mode 1..7")
    key_len = 16 if key_cfg_mode in AES_KEY_CFG_128_ONLY else 32
    sdk_root = Path(args.sdk_root)
    aes_key = read_key_file(args.aes_key, "AES key", sdk_root)
    if len(aes_key) != key_len:
        raise SecureImageError(
            f"aes_key_cfg_mode {key_cfg_mode} requires a {key_len}-byte AES key, got {len(aes_key)}"
        )
    material = resolve_efuse_material(key_cfg_mode, aes_key)
    efuse = efuse_key_bytes(key_cfg_mode, material)
    write_atomic(Path(args.output), efuse)
    print(json.dumps({
        "aes_key_cfg_mode": key_cfg_mode,
        "output": str(args.output),
        "size": len(efuse),
    }, sort_keys=True))
    return 0


def command_generate_key(args: argparse.Namespace) -> int:
    """Generate AES key material and the corresponding autodev output files."""
    key_cfg_mode = args.aes_key_cfg_mode
    if not AES_KEY_CFG_NORMAL <= key_cfg_mode <= AES_KEY_CFG_MAX:
        raise SecureImageError(f"aes_key_cfg_mode must be 0..{AES_KEY_CFG_MAX}")
    sdk_root = Path(args.sdk_root)
    out_dir = ensure_key_outside_sdk(Path(args.out_dir), "--out-dir", sdk_root)
    name, reg_len, description = AES_KEY_CFG_KEY_FILE[key_cfg_mode]
    raw_len = AES_EFUSE_MATERIAL_LEN.get(key_cfg_mode, 0)
    key_dir = out_dir / "key"
    efuse_burn: Path | None = None
    efuse_hex: Path | None = None

    if key_cfg_mode == AES_KEY_CFG_NORMAL:
        # Emit both supported key lengths; the file name contains the key size.
        lengths = AES_KEY_CFG_NORMAL_KEY_LENGTHS
        key_files = {}
        for length in lengths:
            target = key_dir / f"aes_key{length * 8}_reg.hex"
            write_atomic(target, os.urandom(length).hex().encode("ascii") + b"\n")
            key_files[length] = target
        # Report the 256-bit key as the primary output and list the 128-bit variant separately.
        primary = key_files[max(lengths)]
    else:
        material = os.urandom(raw_len)
        reg_key = os.urandom(reg_len) if reg_len else b""
        aes_key = aes_key_from_material(key_cfg_mode, material, reg_key)
        primary = key_dir / name
        write_atomic(primary, aes_key.hex().encode("ascii") + b"\n")
        efuse_hex = key_dir / f"{name[:-len('.hex')]}_efuse.hex"
        write_atomic(efuse_hex, material.hex().encode("ascii") + b"\n")
        efuse_burn = out_dir / "out" / "key.bin"
        write_atomic(efuse_burn, material)
        key_files = {}

    rsa_key_path: Path | None = None
    if args.rsa_key:
        require_cryptography()
        # RSA-4096: the size the SPL signature block reserves (512-byte modulus).
        private_key = rsa.generate_private_key(public_exponent=65537, key_size=4096)
        rsa_key_path = key_dir / "rsa4096_private.pem"
        write_atomic(rsa_key_path, private_key.private_bytes(
            encoding=serialization.Encoding.PEM,
            format=serialization.PrivateFormat.PKCS8,
            encryption_algorithm=serialization.NoEncryption(),
        ))

    aes_iv_path: Path | None = None
    if args.aes_iv:
        aes_iv_path = key_dir / "aes_iv.hex"
        write_atomic(aes_iv_path, os.urandom(16).hex().encode("ascii") + b"\n")

    print(json.dumps({
        "aes_key_cfg_mode": key_cfg_mode,
        "description": description,
        # key_file is the encryption key passed to --aes-key.
        "key_file": str(primary),
        # Mode 0 also provides a 128-bit variant; other modes have no second variant.
        "key_file_128": str(key_files[16]) if 16 in key_files else None,
        "efuse_hex_file": str(efuse_hex) if efuse_hex else None,
        # Raw material for the autodev tool; mode 0 has none.
        "efuse_file": str(efuse_burn) if efuse_burn else None,
        "efuse_size": raw_len,
        # Optional companions for --rsa-key and --aes-iv; None when not requested.
        "rsa_private_key": str(rsa_key_path) if rsa_key_path else None,
        "aes_iv_file": str(aes_iv_path) if aes_iv_path else None,
    }, sort_keys=True))
    return 0


def command_self_test(args: argparse.Namespace) -> int:
    """Check the eFuse AES key material convention against the board vector."""
    del args
    # Report through the raw swap: a broken conversion must print its result
    # instead of raising, so the mismatch is visible in the output.
    derived = _swap_words(EFUSE_KAT_MATERIAL)
    round_trip = _swap_words(EFUSE_KAT_KEY) == EFUSE_KAT_MATERIAL
    ok = (derived == EFUSE_KAT_KEY) and round_trip
    print(json.dumps({
        "efuse_material": EFUSE_KAT_MATERIAL.hex(),
        "derived_key": derived.hex(),
        "expected_key": EFUSE_KAT_KEY.hex(),
        "round_trip": round_trip,
        "result": "pass" if ok else "fail",
    }, sort_keys=True))
    return 0 if ok else 1


def command_pack(args: argparse.Namespace) -> int:
    """Read build inputs from .config and security parameters from JSON."""
    sdk_root = Path(args.sdk_root).resolve()
    dot_config = Path(args.config).resolve()
    if not dot_config.is_file():
        raise SecureImageError(f"cannot read build config {dot_config}")

    # Read build parameters from the SDK .config format.
    config_utils_dir = sdk_root / "tools" / "imde"
    if str(config_utils_dir) not in sys.path:
        sys.path.insert(0, str(config_utils_dir))
    try:
        from config.config_utils import read_config_value
    except ImportError as exc:
        raise SecureImageError(
            f"cannot load {config_utils_dir}/config/config_utils.py: {exc}; "
            "run pack from the SDK build graph or pass a valid --sdk-root"
        ) from exc

    def setting(name: str) -> str:
        return read_config_value(dot_config, name) or ""

    prepend_spl = setting("CONFIG_FIRMWARE_PREPEND_SPL") == "y"
    # An explicit path is the processed SPL from the build graph; the config
    # value stays the vendor base image.
    spl_setting = args.spl or setting("CONFIG_SPL_BIN_FILE")
    spl_path = None
    if prepend_spl:
        if not spl_setting:
            raise SecureImageError(
                "CONFIG_FIRMWARE_PREPEND_SPL is enabled but CONFIG_SPL_BIN_FILE is empty"
            )
        spl_path = resolve_sdk_path(spl_setting, sdk_root)
        try:
            spl = spl_path.read_bytes()
        except OSError as exc:
            raise SecureImageError(f"cannot read SPL binary {spl_path}: {exc}") from exc
        if read_spl_mode(spl) == 0:
            raise SecureImageError(
                f"{spl_path} has firmware_secure_boot_en=0 at "
                f"spl_info + 0x{SPL_FIRMWARE_SECURE_BOOT_EN_OFFSET:02x}; CONFIG_SECURE_IMAGE is "
                "enabled, which requires an SPL built with CONFIG_SPL_FIRMWARE_SECURE_BOOT_EN=y"
            )

    # Select one JSON source; .config stores only its path.
    config_setting = setting("CONFIG_SECURE_IMAGE_CONFIG")
    if config_setting:
        config_candidate = Path(config_setting)
        if not config_candidate.is_absolute():
            config_candidate = sdk_root / config_candidate
        if not config_candidate.is_file():
            raise SecureImageError(f"secure image parameter JSON does not exist: {config_candidate}")
        config_path = str(config_candidate.resolve())
    else:
        default_config = default_config_path(sdk_root)
        if default_config.is_file():
            config_path = str(default_config)
            print(
                f"secure_image: using config {default_config} "
                "(CONFIG_SECURE_IMAGE_CONFIG is empty)",
                file=sys.stderr,
            )
        else:
            raise SecureImageError(
                "secure image parameter JSON was not found; create "
                f"{default_config} or set CONFIG_SECURE_IMAGE_CONFIG"
            )

    # command_build loads all security values from JSON.
    return command_build(argparse.Namespace(
        command="pack",
        spl=str(spl_path) if spl_path else None,
        zero=args.payload,
        output=args.output,
        config=config_path,
        cfg=None,
        # The SPL byte is the authoritative secure-boot setting.
        secure_boot="1",
        prepend_spl=prepend_spl,
        private_key=None,
        aes_key=None,
        aes_iv=None,
        aes_mode=None,
        aes_key_cfg_mode=None,
        protect=[],
        partition_image=[],
        artifact_dir=None,
        sdk_root=str(sdk_root),
    ))


def make_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", action="version", version=TOOL_VERSION)
    commands = parser.add_subparsers(dest="command", required=True)

    build = commands.add_parser("build", help="generate a combined image")
    build.add_argument("--spl", help="SPL binary to prepend; omit for the FPGA secure image layout")
    prepend = build.add_mutually_exclusive_group()
    prepend.add_argument("--prepend-spl", dest="prepend_spl", action="store_true")
    prepend.add_argument("--without-spl", dest="prepend_spl", action="store_false")
    build.set_defaults(prepend_spl=None)
    build.add_argument("--zero", required=True)
    build.add_argument("--config", help="JSON parameter file; explicit flags win")
    build.add_argument("--cfg", help="optional autodev profile cfg ([storage.nand]/[storage.nor] plus [firmware]); JSON partitions are used when omitted")
    build.add_argument("--output", required=True)
    build.add_argument("--secure-boot", choices=("0", "1"), help="expected SPL 0x17 mode; never modifies SPL")
    build.add_argument("--private-key", help="RSA-3072/RSA-4096 PEM file path; required when SPL en=1")
    build.add_argument("--aes-mode", type=int, choices=range(4), help="AES mode 0..3; defaults to config value or 1")
    build.add_argument("--aes-key-cfg-mode", type=int, choices=range(8), help="aes_key_cfg_mode 0..7; defaults to config value or 0")
    build.add_argument("--aes-key", help="AES key file path (16 or 32 bytes); required when SPL en=1")
    build.add_argument("--aes-iv", help="16-byte AES IV file path; required for CBC, unused by ECB")
    build.add_argument("--protect", action="append", default=[], metavar="PARTITION", help="additional sign-only physical partition; repeatable")
    build.add_argument("--partition-image", action="append", default=[], metavar="PARTITION=PATH", help="override the cfg or JSON input image; repeatable")
    build.add_argument("--artifact-dir", help="optional directory for modulus, fingerprint, and manifest")
    build.add_argument("--sdk-root", default=str(SDK_ROOT_BY_LOCATION), help="SDK root used to reject key paths inside the repository")
    build.set_defaults(handler=command_build)

    inspect = commands.add_parser("inspect", help="parse a combined image")
    inspect.add_argument("--spl", help="optional prepended SPL; omit for the FPGA secure image layout")
    inspect.add_argument("--image", required=True)
    inspect.add_argument("--rsa-bytes", type=int, choices=sorted(RSA_KEY_BYTES.values()),
                         help="modulus/signature effective size: 512 for RSA-4096, 384 for RSA-3072; default 512")
    inspect.set_defaults(handler=command_inspect)

    verify = commands.add_parser("verify", help="verify signatures and decrypt zero.bin on the host")
    verify.add_argument("--spl", help="optional prepended SPL; omit for the FPGA secure image layout")
    verify.add_argument("--image", required=True)
    verify.add_argument("--rsa-bytes", type=int, choices=sorted(RSA_KEY_BYTES.values()),
                        help="modulus/signature effective size: 512 for RSA-4096, 384 for RSA-3072; default 512")
    verify.add_argument("--rsa-exponent", type=int, choices=(3, 65537), default=65537,
                        help="RSA public exponent selected by the eFuse; default 65537")
    verify.add_argument("--cfg", help="autodev cfg; needed only when the image carries sign-only partitions")
    verify.add_argument("--public-key", help="RSA-3072/RSA-4096 PEM public or private key required when SPL en=1")
    verify.add_argument("--zero", help="optional original zero.bin for AES plaintext comparison")
    verify.add_argument("--aes-key", help="AES key file path; only needed for eFuse-key images")
    verify.add_argument("--aes-iv", help="16-byte AES IV file path; required for eFuse-key CBC images")
    verify.add_argument("--secure-boot", choices=("0", "1"), help="expected SPL 0x17 mode")
    verify.add_argument("--partition-image", action="append", default=[], metavar="PARTITION=PATH")
    verify.add_argument("--sdk-root", default=str(SDK_ROOT_BY_LOCATION), help="SDK root used to reject key paths inside the repository")
    verify.set_defaults(handler=command_verify)

    export_key = commands.add_parser("export-key", help="write the eFuse burn file for a key source mode")
    export_key.add_argument("--aes-key-cfg-mode", type=int, choices=range(8), required=True)
    export_key.add_argument("--aes-key", help="AES key file path; required when aes_key_cfg_mode is 1..7")
    export_key.add_argument("--output", required=True)
    export_key.add_argument("--sdk-root", default=str(SDK_ROOT_BY_LOCATION), help="SDK root used to reject key paths inside the repository")
    export_key.set_defaults(handler=command_export_key)

    generate_key = commands.add_parser(
        "generate-key", help="generate fresh eFuse material and the matching AES key for a key source mode"
    )
    generate_key.add_argument("--aes-key-cfg-mode", type=int, choices=range(8), required=True)
    generate_key.add_argument("--out-dir", required=True, help="output directory; must be outside the SDK tree")
    generate_key.add_argument("--rsa-key", action="store_true",
                              help="also generate an RSA-4096 signing key in PEM form")
    generate_key.add_argument("--aes-iv", action="store_true",
                              help="also generate a 16-byte AES IV")
    generate_key.add_argument("--sdk-root", default=str(SDK_ROOT_BY_LOCATION), help="SDK root used to reject key paths inside the repository")
    generate_key.set_defaults(handler=command_generate_key)

    self_test = commands.add_parser(
        "self-test", help="check the eFuse AES key material convention against the board vector"
    )
    self_test.set_defaults(handler=command_self_test)

    # Build-graph entry called by CMake; secure-boot state comes from the SPL byte.
    pack = commands.add_parser("pack", help="build-graph entry: produce a secure image from a build .config")
    pack.add_argument("--payload", required=True, help="application payload binary (zero.bin)")
    pack.add_argument("--output", required=True, help="path to the packed output image")
    pack.add_argument(
        "--config", required=True,
        help="build .config supplying the SPL input; secure parameters come from JSON",
    )
    pack.add_argument("--spl", help="SPL to prepend; overrides CONFIG_SPL_BIN_FILE from the config")
    pack.add_argument("--sdk-root", default=str(SDK_ROOT_BY_LOCATION), help="SDK root used to resolve relative paths")
    pack.set_defaults(handler=command_pack)
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = make_parser()
    if argv is None:
        argv = sys.argv[1:]
    else:
        argv = list(argv)
    # The build graph passes pack options directly; explicit commands remain available
    # for manual build, inspection, verification, and key-management workflows.
    if argv and argv[0].startswith("-") and argv[0] not in ("-h", "--help", "--version"):
        argv.insert(0, "pack")
    args = parser.parse_args(argv)
    try:
        return args.handler(args)
    except SecureImageError as exc:
        print(f"secure_image: error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
