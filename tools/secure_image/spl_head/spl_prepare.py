#!/usr/bin/env python3
"""Build the BootROM-verifiable SPL image from the vendor base SPL.

The base SPL stays untouched; this script copies it, fills the BootROM
container and writes the result to --output.  Parameter sources are the ones
the firmware packer already uses, so both gates share one set of values:

  * the build ``.config`` for ``CONFIG_SECURE_IMAGE`` (head byte 0x17),
  * the secure image JSON for ``aes_mode``, ``aes_key_cfg_mode``,
    ``spl_body_encrypt``, ``aes_key``, ``aes_iv`` and ``private_key_path``.

``crypto.spl_body_encrypt`` (the GUI's "BootROM 校验 SPL" switch) decides
whether the SPL body is encrypted and signed; it is off by default because a
board without the SC_DEC_EN fuse boots only a plaintext body.  The firmware gate
byte 0x17 does not depend on it: it follows ``CONFIG_SECURE_IMAGE``, so with
packaging on the head is written even when the body stays plaintext and
unsigned.  A base SPL always carries 0x17=0 so an unfused board can boot it.

Steps, in the order the BootROM checks them:

  1. encrypt the stored body ``[0x800, length)`` and put the AES key / IV in
     the head (only when ``CONFIG_SECURE_IMAGE`` is on and an AES mode is
     configured),
  2. write the head fields and refresh the NAND CRC7 over the stored body,
  3. sign the stored body and write the signature / modulus.

Usage:
  spl_prepare.py --base <spl.bin> --output <out.bin> --config <.config>
                 [--json <secure_image.json>]
                 [--scboot-out <fingerprint.bin>] [--boot nand|nor|mmc]
"""
from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

TOOL_DIR = Path(__file__).resolve().parent
HEAD_SIZE = 0x800
LENGTH_OFFSET = 0x10


def read_config_value(path: Path, name: str) -> str:
    """Return the value of one ``CONFIG_*`` line, or an empty string."""
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith(name + "="):
            return line.split("=", 1)[1].strip().strip('"')
    return ""


def json_path(value: object, config_dir: Path) -> Path:
    """Resolve a JSON path value the way secure_image.py does.

    The "@" prefix and a leading "~/" are accepted there as well, so a JSON
    file written for one tool must resolve to the same file in both.
    """
    raw = "" if value is None else str(value)
    candidate = Path(raw.removeprefix("@"))
    if candidate.is_absolute():
        return candidate
    if raw in ("~", "~/") or raw.startswith("~/"):
        return candidate.expanduser()
    return config_dir / candidate


def load_crypto_json(path: Path) -> dict:
    import json

    try:
        config = json.loads(path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise SystemExit(f"error: cannot read secure image JSON {path}: {exc}")
    except ValueError as exc:
        raise SystemExit(f"error: {path} is not valid JSON: {exc}")
    crypto = config.get("crypto")
    if not isinstance(crypto, dict):
        raise SystemExit(f"error: {path} has no 'crypto' object")
    return crypto


def run(command: list[str]) -> None:
    """Run one packaging step and stream its output into the build log."""
    result = subprocess.run(command, capture_output=True, text=True)
    if result.stdout:
        print(result.stdout, end="")
    if result.returncode != 0:
        if result.stderr:
            print(result.stderr, end="", file=sys.stderr)
        raise SystemExit(f"error: {' '.join(command)} failed ({result.returncode})")


def head_tool() -> Path:
    """Return the header tool, building it with the system compiler on demand."""
    tool = TOOL_DIR / "spl_head_config"
    sources = [TOOL_DIR / "spl_head_config.c", TOOL_DIR / "spl_head_config.h"]
    if tool.is_file() and all(tool.stat().st_mtime >= src.stat().st_mtime
                              for src in sources if src.is_file()):
        return tool
    subprocess.run(["make", "-s", "-C", str(TOOL_DIR)], check=True)
    return tool


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Fill the BootROM container of the base SPL and sign it")
    parser.add_argument("--base", type=Path, required=True, help="vendor base SPL")
    parser.add_argument("--output", type=Path, required=True, help="processed SPL")
    parser.add_argument("--config", type=Path, required=True,
                        help="build .config; supplies CONFIG_SECURE_IMAGE")
    parser.add_argument("--json", type=Path,
                        default=TOOL_DIR.parent / "secure_image.json",
                        help="secure image JSON; supplies the RSA/AES parameters")
    parser.add_argument("--boot", choices=("nand", "nor", "mmc"), default="nand",
                        help="container layout; the shipped base SPL is SFC NAND")
    parser.add_argument("--scboot-out", type=Path,
                        help="write the 32-byte eFuse SCBOOT fingerprint here")
    args = parser.parse_args()

    for path, what in ((args.base, "base SPL"), (args.config, "build config"),
                       (args.json, "secure image JSON")):
        if not path.is_file():
            raise SystemExit(f"error: {what} not found: {path}")

    secure_boot = read_config_value(args.config, "CONFIG_SECURE_IMAGE") == "y"
    crypto = load_crypto_json(args.json)
    config_dir = args.json.resolve().parent
    # The early return below writes --output directly, so its directory has to
    # exist before the first write.
    args.output.parent.mkdir(parents=True, exist_ok=True)

    # "BootROM 校验 SPL" (crypto.spl_body_encrypt) controls the protection of
    # the SPL body only: encryption and signature. Body protection and the
    # firmware gate are separate decisions, because the firmware is packed
    # behind a security header whenever CONFIG_SECURE_IMAGE is on, and the SPL
    # must then enter its verification path (0x17=1) even while its own body
    # stays plaintext. A base SPL built with the SPL-side secure-boot switches
    # off carries 0x17=0, so the head has to be written here regardless of the
    # body switch; only encryption and signing are skipped with it off.
    body_encrypt = crypto.get("spl_body_encrypt", False)
    if not isinstance(body_encrypt, bool):
        raise SystemExit("error: crypto.spl_body_encrypt must be true or false")
    if not body_encrypt:
        if not secure_boot:
            args.output.write_bytes(args.base.read_bytes())
            print(f"secure boot: SPL shipped unchanged "
                  f"(crypto.spl_body_encrypt=false), {args.base.stat().st_size} bytes")
            return 0
        with tempfile.TemporaryDirectory() as tmp_name:
            work = Path(tmp_name) / args.base.name
            work.write_bytes(args.base.read_bytes())
            run([str(head_tool()), str(work), "--boot", args.boot,
                 "--secure-boot", "1", "--length", "keep"])
            args.output.write_bytes(work.read_bytes())
        print(f"secure boot: gate on, body plaintext, not signed (0x17=1), "
              f"{args.base.stat().st_size} bytes")
        print("warning    : this image boots nowhere: a blank board has no "
              "SCBOOT fingerprint for the SPL to verify the firmware against, "
              "and a fused board rejects the plaintext, unsigned SPL body; "
              "enable crypto.spl_body_encrypt before burning the fuses")
        return 0

    aes_mode = crypto.get("aes_mode")
    key_cfg_mode = crypto.get("aes_key_cfg_mode", 0)
    key_path = json_path(crypto.get("aes_key"), config_dir)
    iv_path = json_path(crypto.get("aes_iv"), config_dir)
    private_key = json_path(crypto.get("private_key_path"), config_dir)

    if not private_key.is_file():
        raise SystemExit(f"error: private key not found: {private_key}; "
                         "set crypto.private_key_path in the JSON")
    # The BootROM decrypts the SPL body only when the SC_DEC_EN fuse is set
    # (sfc_boot.c gates decrypt_spl() on is_boot_dec_enabled()).
    encrypt = secure_boot and aes_mode is not None

    with tempfile.TemporaryDirectory() as tmp_name:
        work = Path(tmp_name) / args.base.name
        work.write_bytes(args.base.read_bytes())
        length = int.from_bytes(work.read_bytes()[LENGTH_OFFSET:LENGTH_OFFSET + 4], "little")
        body = work.read_bytes()[HEAD_SIZE:length]

        if encrypt:
            if aes_mode not in (0, 1, 2, 3):
                raise SystemExit(f"error: crypto.aes_mode {aes_mode} is outside 0..3")
            for path, what in ((key_path, "AES key"), (iv_path, "AES IV")):
                if what == "AES IV" and aes_mode in (2, 3):
                    continue
                if not path.is_file():
                    raise SystemExit(
                        f"error: {what} not found: {path}; set it in the JSON crypto block")
            command = [sys.executable, "-I", str(TOOL_DIR / "spl_crypt.py"), str(work),
                       "--encrypt", "--mode", str(aes_mode), "--key", str(key_path),
                       "--key-cfg-mode", str(key_cfg_mode)]
            if aes_mode in (0, 1):
                command += ["--iv", str(iv_path)]
            run(command)
            body = work.read_bytes()[HEAD_SIZE:length]

        run([str(head_tool()), str(work), "--boot", args.boot,
             "--secure-boot", "1" if secure_boot else "0",
             "--aes", "1" if encrypt else "0",
             "--aes-mode", str(aes_mode if encrypt else 0),
             "--aes-key-cfg-mode", str(key_cfg_mode if encrypt else 0),
             "--length", "keep"])

        sign = [sys.executable, "-I", str(TOOL_DIR / "spl_sign.py"), str(work),
                "--key", str(private_key)]
        if args.scboot_out:
            sign += ["--scboot-out", str(args.scboot_out)]
        run(sign)

        image = work.read_bytes()
        if int.from_bytes(image[LENGTH_OFFSET:LENGTH_OFFSET + 4], "little") != length:
            raise SystemExit("error: the declared length changed during preparation")
        args.output.write_bytes(image)

    print(f"prepared   : {args.output} ({len(image)} bytes, length 0x{length:x})")
    print(f"secure boot: gate {'on' if secure_boot else 'off'}, "
          f"body {'encrypted' if encrypt else 'plaintext'}"
          f" (0x17={'1' if secure_boot else '0'})")
    print(f"body       : sha256 {hashlib.sha256(body).hexdigest()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
