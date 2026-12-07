#!/usr/bin/env python3
"""Sign a G32S10 SPL image for BootROM verification.

Writes the RSA-4096 signature into the BootROM container at 0x200 and the
modulus at 0x400, both stored word-swapped, and prints the eFuse SCBOOT
fingerprint derived from the stored modulus.

This is the SDK port of ``scboot_tool.c`` from the SPL tree.  It signs the
stored SPL body ``[0x800, length)`` with RSASSA-PSS (SHA-256, MGF1-SHA-256),
the same range the BootROM hashes after it has verified the CRC7 and before it
decrypts, so the packaging order for an encrypted image is
**encrypt -> CRC7 -> sign**.

The PSS salt length is 32 bytes: the reference passes ``-1`` to
``RSA_padding_add_PKCS1_PSS()``, which is OpenSSL's ``RSA_PSS_SALTLEN_DIGEST``,
and the firmware header signer in ``secure_image.py`` uses the same value.  The
BootROM verifier accepts any salt length, this only keeps the two levels equal.

Usage:
  spl_sign.py <image.bin> --key <private.pem> [--out <image.bin>]
              [--scboot-out <fingerprint.bin>]

The image is modified in place unless --out is given.  It must already have a
64-byte aligned body, which is what BootROM rejects otherwise.
"""
from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa

HEAD_SIZE = 0x800
SIG_OFFSET = 0x200
MODULUS_OFFSET = 0x400
SLOT_SIZE = 0x200
LENGTH_OFFSET = 0x10
SUPPORTED_KEY_BITS = (3072, 4096)


def bswap32(data: bytes) -> bytes:
    """Swap the bytes inside every 32-bit word.

    The BootROM reads both the signature and the modulus as 32-bit words and
    byte-swaps each word before use, so they are stored word-swapped in the
    container and in the SCBOOT fingerprint.
    """
    out = bytearray(len(data))
    for i in range(0, len(data) - len(data) % 4, 4):
        out[i:i + 4] = data[i:i + 4][::-1]
    return bytes(out)


def stored_fingerprint(modulus_word_swapped: bytes) -> bytes:
    """SHA256 of the stored modulus, word-swapped, as written to eFuse SCBOOT."""
    return bswap32(hashlib.sha256(modulus_word_swapped).digest())


def read_declared_length(image: bytes) -> int:
    """Return the declared SPL length and reject layouts the BootROM refuses."""
    if len(image) <= LENGTH_OFFSET + 4:
        raise SystemExit("error: image is shorter than the SPL head")
    length = int.from_bytes(image[LENGTH_OFFSET:LENGTH_OFFSET + 4], "little")
    if length <= HEAD_SIZE:
        raise SystemExit(f"error: declared length 0x{length:x} does not cover a body")
    if length > len(image):
        raise SystemExit(
            f"error: declared length 0x{length:x} exceeds the image size 0x{len(image):x}")
    body_len = length - HEAD_SIZE
    if body_len % 64:
        # The reference tool silently rounds the length up here, which leaves
        # the CRC7 computed over the shorter body.  Refuse instead.
        raise SystemExit(
            f"error: body length 0x{body_len:x} is not 64-byte aligned; "
            "run spl_head_config first")
    return length


def load_private_key(path: Path) -> rsa.RSAPrivateKey:
    key = serialization.load_pem_private_key(path.read_bytes(), password=None)
    if not isinstance(key, rsa.RSAPrivateKey):
        raise SystemExit(f"error: {path} is not an RSA private key")
    if key.key_size not in SUPPORTED_KEY_BITS:
        raise SystemExit(
            f"error: key size {key.key_size} is not supported by the BootROM "
            f"(expected one of {SUPPORTED_KEY_BITS})")
    return key


def sign(image: bytearray, key: rsa.RSAPrivateKey) -> tuple[int, bytes]:
    """Sign the stored body and patch the container.

    @return (declared length, word-swapped modulus bytes)
    """
    length = read_declared_length(bytes(image))
    body = bytes(image[HEAD_SIZE:length])

    # 32-byte salt == the reference's RSA_PSS_SALTLEN_DIGEST and the firmware
    # header signer; the BootROM accepts any salt length.
    signature = key.sign(
        body,
        padding.PSS(mgf=padding.MGF1(hashes.SHA256()), salt_length=32),
        hashes.SHA256())

    modulus = key.public_key().public_numbers().n.to_bytes(key.key_size // 8, "big")
    modulus_ws = bswap32(modulus)
    signature_ws = bswap32(signature)

    # Both slots are fixed at 512 bytes; shorter keys leave a zero tail.
    image[SIG_OFFSET:SIG_OFFSET + SLOT_SIZE] = signature_ws.ljust(SLOT_SIZE, b"\x00")
    image[MODULUS_OFFSET:MODULUS_OFFSET + SLOT_SIZE] = modulus_ws.ljust(SLOT_SIZE, b"\x00")
    return length, modulus_ws


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Write the BootROM signature and modulus into a G32S10 SPL image.")
    parser.add_argument("image", type=Path, help="SPL image with a configured head")
    parser.add_argument("--key", type=Path, required=True, help="RSA private key (PEM)")
    parser.add_argument("--out", type=Path,
                        help="write the signed image here instead of in place")
    parser.add_argument("--scboot-out", type=Path,
                        help="write the 32-byte eFuse SCBOOT fingerprint here")
    args = parser.parse_args()

    image = bytearray(args.image.read_bytes())
    key = load_private_key(args.key)
    length, modulus_ws = sign(image, key)

    out_path = args.out or args.image
    out_path.write_bytes(image)

    fingerprint = stored_fingerprint(modulus_ws)
    if args.scboot_out:
        args.scboot_out.write_bytes(fingerprint)

    print(f"image      : {out_path} ({len(image)} bytes)")
    print(f"body       : 0x{HEAD_SIZE:x}..0x{length:x} "
          f"sha256 {hashlib.sha256(bytes(image[HEAD_SIZE:length])).hexdigest()}")
    print(f"key        : {args.key} ({key.key_size} bit)")
    print(f"signature  : 0x{SIG_OFFSET:x}..0x{SIG_OFFSET + SLOT_SIZE - 1:x}")
    print(f"modulus    : 0x{MODULUS_OFFSET:x}..0x{MODULUS_OFFSET + SLOT_SIZE - 1:x}")
    print(f"SCBOOT sha : {fingerprint.hex()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
