#!/usr/bin/env python3
"""Encrypt or decrypt the SPL body of a G32S10 BootROM container.

Port of ``scripts/tool/scboot/aes_encrypt`` from the SPL tree: the cipher runs
over the stored body ``[0x800, length)`` and the AES key / IV are written into
the head at 0x600 / 0x620, word swapped, which is what the BootROM reads
before it decrypts the body.

The reference shell scripts call ``openssl enc`` without ``-nopad``, so the
body grows by a PKCS#7 block and the declared length no longer matches the
data.  This port adds no padding at all and refuses a body that is not a whole
number of AES blocks.

Usage:
  spl_crypt.py <image> --encrypt --mode 0..3 --key <file> [--iv <file>]
                       [--key-cfg-mode 0..7] [--out <file>]
  spl_crypt.py <image> --decrypt --mode 0..3 --key <file> [--iv <file>]
                       [--out <file>]

Key and IV files hold raw bytes, or the same bytes as compact hex text.
"""
from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

HEAD_SIZE = 0x800
LENGTH_OFFSET = 0x10
KEY_OFFSET = 0x600
IV_OFFSET = 0x620
KEY_SLOT_SIZE = 32
IV_SLOT_SIZE = 16
BLOCK_SIZE = 16

# Names follow the values stored in the head at 0x014.
AES_MODE_NAMES = {0: "aes128-cbc", 1: "aes256-cbc", 2: "aes128-ecb", 3: "aes256-ecb"}
AES_ECB_MODES = (2, 3)

# Head storage modes from secure_image.py / aes_key_to_spl.c.  Mode 0 keeps the
# complete key in the head, 4/5/6 keep the lower half of an AES-256 key, the
# rest take the key from eFuse and store nothing.
KEY_CFG_NORMAL = 0
KEY_CFG_MAX = 7
KEY_CFG_128_ONLY = (1, 2, 3)
KEY_CFG_256_ONLY = (4, 5, 6, 7)
KEY_CFG_HALF_DIRECT = (4, 5, 6)


def bswap32(data: bytes) -> bytes:
    """Swap the bytes inside every 32-bit word."""
    out = bytearray(len(data))
    for i in range(0, len(data) - len(data) % 4, 4):
        out[i:i + 4] = data[i:i + 4][::-1]
    return bytes(out)


def read_material(path: Path, size: int, what: str) -> bytes:
    """Read a key or IV file given as raw bytes or as compact hex text."""
    try:
        raw = path.read_bytes()
    except OSError as exc:
        raise SystemExit(f"error: cannot read {what} file {path}: {exc}")

    compact = b"".join(raw.split())
    try:
        text = compact.decode("ascii")
    except UnicodeDecodeError:
        text = ""
    if text and len(text) % 2 == 0 and all(c in "0123456789abcdefABCDEF" for c in text):
        raw = bytes.fromhex(text)

    if len(raw) != size:
        raise SystemExit(
            f"error: {what} must be {size} bytes, {path} holds {len(raw)}")
    return raw


def body_range(image: bytes) -> range:
    """Return the covered body ``[0x800, length)`` after checking the head."""
    length = int.from_bytes(image[LENGTH_OFFSET:LENGTH_OFFSET + 4], "little")
    if length <= HEAD_SIZE:
        raise SystemExit(f"error: declared length 0x{length:x} leaves no SPL body")
    if length > len(image):
        raise SystemExit(
            f"error: declared length 0x{length:x} exceeds the file size 0x{len(image):x}")
    body = length - HEAD_SIZE
    if body % BLOCK_SIZE:
        raise SystemExit(
            f"error: SPL body 0x{body:x} is not a whole number of {BLOCK_SIZE}-byte "
            "AES blocks; refusing to add padding")
    return range(HEAD_SIZE, length)


def make_cipher(mode: int, key: bytes, iv: bytes, encrypt: bool):
    """Return an encryptor or decryptor for the requested AES mode."""
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
    except ImportError:
        raise SystemExit("error: the cryptography package is required (pip install cryptography)")

    if mode in AES_ECB_MODES:
        block_mode = modes.ECB()
    else:
        block_mode = modes.CBC(iv)
    cipher = Cipher(algorithms.AES(key), block_mode)
    return cipher.encryptor() if encrypt else cipher.decryptor()


def check_key_cfg_mode(mode: int, key_cfg_mode: int) -> None:
    if not KEY_CFG_NORMAL <= key_cfg_mode <= KEY_CFG_MAX:
        raise SystemExit(f"error: --key-cfg-mode must be 0..{KEY_CFG_MAX}")
    is_aes128 = mode not in (1, 3)
    if key_cfg_mode in KEY_CFG_128_ONLY and not is_aes128:
        raise SystemExit(f"error: key storage mode {key_cfg_mode} only applies to AES-128")
    if key_cfg_mode in KEY_CFG_256_ONLY and is_aes128:
        raise SystemExit(f"error: key storage mode {key_cfg_mode} only applies to AES-256")


def write_key_slot(image: bytearray, key_cfg_mode: int, key: bytes, iv: bytes) -> str:
    """Write the head key / IV slots the way the BootROM reads them."""
    if key_cfg_mode == KEY_CFG_NORMAL:
        slot = key.ljust(KEY_SLOT_SIZE, b"\x00")
    elif key_cfg_mode in KEY_CFG_HALF_DIRECT:
        slot = key[16:]
    else:
        slot = b""

    notes = []
    if slot:
        image[KEY_OFFSET:KEY_OFFSET + len(slot)] = bswap32(slot)
        notes.append(f"key {len(slot)} B at 0x{KEY_OFFSET:03x}")
    else:
        notes.append("key from eFuse, head key slot untouched")
    # A CBC run always takes its IV from the head: aes_perpare_key() loads
    # AES_IV_FIFO from 0x620 without looking at the key storage mode.
    if iv:
        image[IV_OFFSET:IV_OFFSET + IV_SLOT_SIZE] = bswap32(iv)
        notes.append(f"IV 16 B at 0x{IV_OFFSET:03x}")
    return ", ".join(notes)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Encrypt or decrypt the SPL body of a BootROM container")
    parser.add_argument("image", type=Path)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--encrypt", action="store_true")
    action.add_argument("--decrypt", action="store_true")
    parser.add_argument("--mode", type=int, required=True, choices=sorted(AES_MODE_NAMES),
                        help="0 aes128-cbc, 1 aes256-cbc, 2 aes128-ecb, 3 aes256-ecb")
    parser.add_argument("--key", type=Path, required=True)
    parser.add_argument("--iv", type=Path, help="required for CBC modes")
    parser.add_argument("--key-cfg-mode", type=int, default=KEY_CFG_NORMAL,
                        help="head key storage mode, written with --encrypt only")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()

    mode = args.mode
    is_ecb = mode in AES_ECB_MODES
    key_size = 32 if mode in (1, 3) else 16
    key = read_material(args.key, key_size, "AES key")
    if is_ecb:
        if args.iv is not None:
            raise SystemExit(f"error: {AES_MODE_NAMES[mode]} takes no IV")
        iv = b""
    else:
        if args.iv is None:
            raise SystemExit(f"error: {AES_MODE_NAMES[mode]} requires --iv")
        iv = read_material(args.iv, IV_SLOT_SIZE, "AES IV")
    check_key_cfg_mode(mode, args.key_cfg_mode)

    image = bytearray(args.image.read_bytes())
    region = body_range(image)
    body = bytes(image[region.start:region.stop])

    cryptor = make_cipher(mode, key, iv, args.encrypt)
    result = cryptor.update(body) + cryptor.finalize()
    if len(result) != len(body):
        raise SystemExit("error: cipher changed the body length")
    image[region.start:region.stop] = result

    slot_note = ""
    if args.encrypt:
        slot_note = write_key_slot(image, args.key_cfg_mode, key, iv)

    out = args.out or args.image
    out.write_bytes(image)

    print(f"{out}: {AES_MODE_NAMES[mode]} "
          f"{'encrypted' if args.encrypt else 'decrypted'} "
          f"body 0x{region.start:x}..0x{region.stop:x} ({len(body)} bytes), "
          f"sha256 {hashlib.sha256(result).hexdigest()[:16]}")
    if slot_note:
        print(f"{out}: {slot_note}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
