#!/usr/bin/env python3
"""Generate the eFuse provisioning header used by `efuse_tool provision`.

Everything the provisioning commands program is derived from the same secure
image JSON the SPL is built from, so the fuses can never drift from the image
they belong to:

  * SCBOOT  <- bswap32(SHA256(modulus_word_swapped))
  * modulus <- the 512-byte head slot, compared against flash 0x400
  * OS_KEY  <- first 16 bytes of the resolved eFuse material
  * USER_KEY <- last 16 bytes of the resolved eFuse material

The eFuse material follows `crypto.aes_key_cfg_mode` and is always derived from
`crypto.aes_key`: mode 0 keeps the key in the header as well, modes 1..7 program
it into the fuses. Modes 1 and 4 hold the material in OS_KEY, modes 2 and 5 in
USER_KEY, and the remaining half stays zero. AES-128 modes keep the 16-byte key
in the first half; modes 3 and 6 program the two halves so that their OR is the
key, with the key in OS_KEY and USER_KEY left zero.

The material is word swapped because the eFuse path has no byte-order conversion
of its own: the engine loads every 32-bit fuse word so that its most significant
byte becomes the first key byte, while `crypto.aes_key` holds the key in the byte
order the cipher uses. Measured on the EVB board with the on-board AES
known-answer test: material 00 01 .. 1f makes the engine run the AES-256 cipher
of key 03020100..1f1e1d1c.

A key set the customer brings only changes the secure image JSON, so the header
and the signed SPL always move together.

Usage:
  gen_provision_header.py --json <secure_image.json> --output <header.h>
                          [--key <private.pem>]
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

TOOL_DIR = Path(__file__).resolve().parent
SECURE_DIR = TOOL_DIR.parent
for _path in (TOOL_DIR, SECURE_DIR):
    if str(_path) not in sys.path:
        # Isolated mode (-I) does not add the script directory to sys.path.
        sys.path.insert(0, str(_path))
del _path

import secure_image  # noqa: E402  (path prepared above)
import spl_crypt  # noqa: E402  (path prepared above)
import spl_sign  # noqa: E402  (path prepared above)

# The BootROM reads the modulus slot as 512 bytes whatever the key size is.
SLOT_SIZE = 512
FINGERPRINT_SIZE = 32
# OS_KEY and USER_KEY together hold 32 bytes, whatever the AES key size is.
AES_FUSE_SIZE = 32
SDK_ROOT = SECURE_DIR.parent.parent
HEADER_GUARD = "IM_PROVISION_DATA_H"
ARRAY_BYTES_PER_LINE = 12


def load_crypto(json_path: Path) -> dict:
    """Return the `crypto` object of the secure image JSON."""
    try:
        config = json.loads(json_path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise SystemExit(f"error: cannot read secure image JSON {json_path}: {exc}")
    except ValueError as exc:
        raise SystemExit(f"error: {json_path} is not valid JSON: {exc}")

    crypto = config.get("crypto")
    if not isinstance(crypto, dict):
        raise SystemExit(f"error: {json_path} has no 'crypto' object")
    return crypto


def crypto_int(crypto: dict, field: str, default: int) -> int:
    """Read an integer crypto field; a missing or null value means `default`."""
    value = crypto.get(field)
    if value is None:
        return default
    try:
        return int(value)
    except (TypeError, ValueError):
        raise SystemExit(f"error: 'crypto.{field}' must be an integer, got {value!r}")


def json_material_path(json_path: Path, crypto: dict, field: str) -> Path:
    """Resolve a `crypto` file field the same way the packaging tools do."""
    raw = crypto.get(field)
    if not raw:
        raise SystemExit(f"error: {json_path} has no 'crypto.{field}'")

    path = Path(str(raw))
    return path if path.is_absolute() else json_path.resolve().parent / path


def fuse_material(crypto: dict, json_path: Path, aes_key: bytes, key_cfg_mode: int) -> bytes:
    """Return the 32-byte OS_KEY||USER_KEY material the header programs."""
    if key_cfg_mode == secure_image.AES_KEY_CFG_NORMAL:
        # Mode 0 keeps the key in the header, but the fuses still get the same
        # key material so a later switch to a fuse mode needs no re-provisioning.
        # AES-128 fills the first half only; the second half stays zero.
        return secure_image.efuse_word_swap(aes_key).ljust(AES_FUSE_SIZE, b"\x00")

    material = secure_image.resolve_efuse_material(key_cfg_mode, aes_key)
    if key_cfg_mode in (1, 4):
        return material.ljust(AES_FUSE_SIZE, b"\x00")
    if key_cfg_mode in (2, 5):
        return bytes(AES_FUSE_SIZE // 2) + material
    return material


def format_array(name: str, data: bytes) -> str:
    """Emit one C array initializer, 12 bytes per line."""
    lines = []
    for offset in range(0, len(data), ARRAY_BYTES_PER_LINE):
        chunk = ", ".join(f"0x{value:02x}" for value in data[offset:offset + ARRAY_BYTES_PER_LINE])
        lines.append(f"    {chunk},")
    body = "\n".join(lines)
    return (f"static const uint8_t {name}[{len(data)}] = {{\n{body}\n}};\n")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate the SPL provisioning header.")
    parser.add_argument("--json", type=Path, required=True,
                        help="secure image JSON holding the crypto paths")
    parser.add_argument("--output", type=Path, required=True,
                        help="header to write")
    parser.add_argument("--key", type=Path,
                        help="private key to use instead of the JSON value")
    args = parser.parse_args()

    crypto = load_crypto(args.json)
    aes_mode = crypto_int(crypto, "aes_mode", 0)
    if not 0 <= aes_mode < len(secure_image.AES_MODE_NAMES):
        raise SystemExit(f"error: 'crypto.aes_mode' must be 0..{len(secure_image.AES_MODE_NAMES) - 1}, "
                         f"got {aes_mode}")
    is_aes128 = aes_mode in (0, 2)
    key_cfg_mode = crypto_int(crypto, "aes_key_cfg_mode", secure_image.AES_KEY_CFG_NORMAL)
    if not secure_image.AES_KEY_CFG_NORMAL <= key_cfg_mode <= secure_image.AES_KEY_CFG_MAX:
        raise SystemExit(f"error: 'crypto.aes_key_cfg_mode' must be 0.."
                         f"{secure_image.AES_KEY_CFG_MAX}, got {key_cfg_mode}")
    if key_cfg_mode in secure_image.AES_KEY_CFG_128_ONLY and not is_aes128:
        raise SystemExit(f"error: 'crypto.aes_key_cfg_mode' {key_cfg_mode} only applies to AES-128 modes")
    if key_cfg_mode in secure_image.AES_KEY_CFG_256_ONLY and is_aes128:
        raise SystemExit(f"error: 'crypto.aes_key_cfg_mode' {key_cfg_mode} only applies to AES-256 modes")

    key_path = (args.key if args.key is not None
                else json_material_path(args.json, crypto, "private_key_path"))
    if not key_path.is_file():
        raise SystemExit(f"error: private key not found: {key_path}")

    # The AES key length follows the AES mode: 16 bytes for AES-128, 32 for AES-256.
    aes_key_len = 16 if is_aes128 else 32
    aes_key_path = json_material_path(args.json, crypto, "aes_key")
    aes_key = spl_crypt.read_material(aes_key_path, aes_key_len, "aes key")
    # Fuses carry the material word swapped; the engine swaps it back on load.
    # The conversion also re-checks the measured board vector on first use.
    try:
        aes_material = fuse_material(crypto, args.json, aes_key, key_cfg_mode)
    except secure_image.SecureImageError as exc:
        raise SystemExit(f"error: {exc}")
    if len(aes_material) != AES_FUSE_SIZE:
        raise SystemExit(f"error: eFuse material must be {AES_FUSE_SIZE} bytes, got {len(aes_material)}")

    key = spl_sign.load_private_key(key_path)
    modulus = key.public_key().public_numbers().n.to_bytes(key.key_size // 8, "big")
    modulus_ws = spl_sign.bswap32(modulus).ljust(SLOT_SIZE, b"\x00")
    fingerprint = spl_sign.stored_fingerprint(modulus_ws)

    if key_cfg_mode == secure_image.AES_KEY_CFG_NORMAL and not is_aes128:
        size_comment = "Size of the AES-256 key, split evenly over OS_KEY and USER_KEY."
        array_comment = "AES-256 key, word swapped: first half goes to OS_KEY, second half to USER_KEY."
    elif key_cfg_mode == secure_image.AES_KEY_CFG_NORMAL:
        size_comment = "Size of the staged fuse material; AES-128 fills the first half only."
        array_comment = "AES-128 key, word swapped: the key goes to OS_KEY, USER_KEY stays zero."
    else:
        size_comment = f"Size of the staged OS_KEY||USER_KEY material of key storage mode {key_cfg_mode}."
        if key_cfg_mode in (1, 4):
            array_comment = "eFuse material for OS_KEY, word swapped; USER_KEY stays zero."
        elif key_cfg_mode in (2, 5):
            array_comment = "eFuse material for USER_KEY, word swapped; OS_KEY stays zero."
        else:
            array_comment = ("eFuse material, word swapped: first half goes to OS_KEY, "
                             "second half to USER_KEY.")

    header = f"""/**
 * @file {args.output.name}
 * @brief Generated SPL provisioning data - do not edit.
 *
 * Source key : {key_path.name} ({key.key_size} bit)
 * Source AES : {aes_key_path.name} ({len(aes_key)} byte)
 * Generated by tools/secure_image/spl_head/gen_provision_header.py from the
 * secure image JSON, so it always matches the image being built.
 *
 * SCBOOT holds SHA256 of `im_provision_modulus` with every 32-bit word
 * swapped; `im_provision_modulus` is the SPL head slot at 0x400 that the
 * provisioning command compares against the image on flash. `im_provision_aes_key`
 * holds the AES key word swapped, in fuse address order; the provisioning
 * command writes its first half to OS_KEY and its second half to USER_KEY.
 */
#ifndef {HEADER_GUARD}
#define {HEADER_GUARD}

#include <stdint.h>

/** Bit size of the key the SPL was signed with. */
#define IM_PROVISION_KEY_BITS ({key.key_size}U)

/** Size of the SCBOOT fuse segment the fingerprint fills. */
#define IM_PROVISION_FINGERPRINT_SIZE ({FINGERPRINT_SIZE}U)

/** Size of the RSA modulus slot in the SPL head. */
#define IM_PROVISION_MODULUS_SIZE ({SLOT_SIZE}U)

/** {size_comment} */
#define IM_PROVISION_AES_KEY_SIZE ({AES_FUSE_SIZE}U)

/** Word-swapped RSA modulus as stored in the SPL head at 0x400. */
{format_array("im_provision_modulus", modulus_ws)}
/** Expected SCBOOT fuse content: bswap32(SHA256(im_provision_modulus)). */
{format_array("im_provision_fingerprint", fingerprint)}
/** {array_comment} */
{format_array("im_provision_aes_key", aes_material)}
#endif /* {HEADER_GUARD} */
"""

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(header, encoding="utf-8")

    print(f"provision header: {args.output} (key {key_path.name}, "
          f"{key.key_size} bit; aes key {aes_key_path.name}, "
          f"{secure_image.AES_MODE_NAMES[aes_mode]}, storage mode {key_cfg_mode})")
    print(f"scboot fingerprint: {fingerprint.hex()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
