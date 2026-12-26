# spl_head_config

English | [中文](README.md)

Host tool that writes the G32S10 BootROM container of an SPL image: declared
length, burn parameter version, firmware secure boot enable, AES parameters,
the NAND body CRC7 and the optional SPL environment block.

It is a port of `scripts/tool/spl_head_config.c` from the SPL tree. The
reference selects its behaviour through Kconfig symbols at compile time; this
port takes the same inputs as command-line options so one binary serves every
configuration the packaging step needs. Field semantics and byte layout are
unchanged; the output was compared byte for byte with the reference across the
supported configurations.

## Container layout

| Offset | Field | Written by this tool |
| --- | --- | --- |
| `0x000` | magic `06 05 04 03 02 55 aa 55` | no |
| `0x008` | flash type, NAND CRC7, pages/block, bytes/page | CRC7 only |
| `0x00f` | `burn_params_version` | yes, fixed to 1 |
| `0x010` | declared SPL length | yes |
| `0x014` | `aes_mode` | yes, with `--aes 1` |
| `0x016` | `aes_key_cfg_mode` | yes, with `--aes 1` |
| `0x017` | `firmware_secure_boot_en` | yes |
| `0x040` | SPL environment block (`INGE`) | yes, with `--env` |
| `0x200` | RSA-4096 PSS signature | no, signing step |
| `0x400` | RSA modulus N | no, signing step |
| `0x600` | AES key | no, encryption step |
| `0x620` | AES IV | no, encryption step |
| `0x800` | SPL body | no |

The declared length is what the BootROM loads and what the CRC7 and the
signature cover: `[0x800, length)`. For an encrypted image the packaging order
is **encrypt -> CRC7 -> sign**, mirroring the BootROM order of CRC7 check,
signature verification, then decryption.

`secure_image.py` reads `0x017` from the SPL it is given and never writes it;
this tool is the only producer of that byte.

## Build

```sh
make -C tools/secure_image/spl_head
```

## Usage

```sh
spl_head_config <spl.bin> [options]
```

| Option | Meaning |
| --- | --- |
| `--boot nand\|nor\|mmc` | container layout; `nand` adds the CRC7 (default `nand`) |
| `--msc-index 0\|1` | MSC controller for `--boot mmc` (default 0) |
| `--secure-boot 0\|1` | `firmware_secure_boot_en` at `0x017` (default 0) |
| `--aes 0\|1` | write the AES parameter bytes (default 0) |
| `--aes-mode 0\|1\|2\|3` | `0` AES128-CBC, `1` AES256-CBC, `2` AES128-ECB, `3` AES256-ECB |
| `--aes-key-cfg-mode 0..7` | key storage mode |
| `--length file\|keep` | `file`: length is the whole file (default); `keep`: reuse the value already stored in the head |
| `--env none\|silicon\|fpga` | fill the SPL environment block (default `none`) |
| `--pad 0\|1` | pad the image to 64 bytes (default 1) |

`--length keep` exists for the shipped base image
`code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin`: its declared
length is `0x3400` while the file is `0x8000` bytes with an erased-flash tail.
Rewriting the length to the file size would change what the BootROM loads, so
the tool can keep both the stored length and the CRC7 range, and only touch the
fields it is asked to change.

## Signing

```sh
spl_sign.py <spl.bin> --key <private.pem> [--out <signed.bin>] [--scboot-out <fingerprint.bin>]
```

Writes the RSA signature at `0x200` and the modulus at `0x400`, both word
swapped, signs the stored body `[0x800, length)` with RSASSA-PSS
(SHA-256, MGF1-SHA-256, 32-byte salt) and prints the `SHA256(N)` fingerprint
that the eFuse SCBOOT words have to carry. The image is modified in place
unless `--out` is given.

- The 32-byte salt matches the reference `scboot_tool`: it passes `-1` to
  `RSA_padding_add_PKCS1_PSS()`, which is OpenSSL's `RSA_PSS_SALTLEN_DIGEST`,
  not "maximum". `secure_image.py` uses the same value for the firmware
  header, so both levels sign alike.
- 3072- and 4096-bit keys are accepted, matching the BootROM's RSA types; both
  slots stay at 512 bytes with a zero tail for shorter keys.
- A body that is not 64-byte aligned is refused. The reference rounds the
  declared length up at this point without recomputing the CRC7, which would
  leave a head that fails verification.
- The key must match the SCBOOT fingerprint burned into eFuse; the tool prints
  the fingerprint so it can be compared with the SCBOOT fuses.

Checked against the reference tool with the same key and image: the modulus
slot and the `SHA256(N)` fingerprint are byte identical, and each tool's
signature is accepted by the other side's verifier. The signature bytes
themselves differ because the PSS salt is random.

## Encryption

```sh
spl_crypt.py <spl.bin> --encrypt|--decrypt --mode 0..3 --key <key.bin>
             [--iv <iv.bin>] [--key-cfg-mode 0..7] [--out <spl.bin>]
```

Ciphers the stored body `[0x800, length)` with AES-128/256 in CBC or ECB and,
with `--encrypt`, stores the key at `0x600` and the IV at `0x620` word
swapped. Key and IV files hold raw bytes or the same bytes as hex text. The
image is modified in place unless `--out` is given.

| `--mode` | Cipher | Key file | IV |
| --- | --- | --- | --- |
| `0` | AES-128-CBC | 16 B | required |
| `1` | AES-256-CBC | 32 B | required |
| `2` | AES-128-ECB | 16 B | none |
| `3` | AES-256-ECB | 32 B | none |

`--key-cfg-mode` selects what the head carries; it matches the
`aes_key_cfg_mode` values of `secure_image.py` and `aes_key_to_spl.c`:

| Value | Head key slot |
| --- | --- |
| `0` | complete key, zero padded to 32 B (AES-128 stores 16 key bytes + 16 zero bytes) |
| `4`, `5`, `6` | lower 16 bytes of an AES-256 key, rest untouched |
| `1`, `2`, `3`, `7` | untouched; the key comes from eFuse |

This tool only writes the head slots; the eFuse material itself is produced by
`secure_image.py`, which stores the key word swapped as the engine loads it.
`gen_provision_header.py` uses the same conversion, so every provisioning header
built here re-checks the measured board vector and fails instead of emitting
material that would not program the key the SPL was encrypted with.

No padding is added: a body that is not a whole number of AES blocks is
refused, because the declared length must keep describing the stored data.
The reference `aes_encrypt.sh` calls `openssl enc` without `-nopad`, which
appends a PKCS#7 block and leaves `length` short of the real body; it also
encrypts everything behind 0x800, including the erased tail of the shipped
base image. Both differ here on purpose.

## Preparation and build wiring

`spl_prepare.py` produces the bootable secure SPL from the untouched base
image in one step: head fields and CRC7, then encryption and signature (both
only when the body switch is on).

```sh
spl_prepare.py --base <base.bin> --output <out.bin> --config <.config>
               [--json <secure_image.json>] [--boot nand|nor|mmc]
```

The parameters come from the same two files the firmware packer uses, so the
BootROM-SPL gate and the SPL-firmware gate cannot drift apart:

- `.config` supplies `CONFIG_SECURE_IMAGE`, which becomes head byte `0x17`;
- the secure image JSON supplies `aes_mode`, `aes_key_cfg_mode`,
  `spl_body_encrypt`, `aes_key`, `aes_iv` and `private_key_path`.

`crypto.spl_body_encrypt` in the secure image JSON (the GUI's
"BootROM 校验 SPL" switch) controls the protection of the SPL body —
encryption and signature — and nothing else; no Kconfig symbol decides it. It
is off by default, because a delivered board has the `SC_EN` and `SC_DEC_EN`
fuses clear and boots only a plaintext body. The firmware gate byte `0x17`
does not follow this switch: it comes from `CONFIG_SECURE_IMAGE`. With
packaging on the firmware always sits behind a security header, so the SPL has
to enter its verification path, and a base SPL built with the SPL-side
secure-boot switches off carries `0x17=0`. The head is therefore written in
both modes: with the switch off the body stays plaintext and unsigned, with it
on the body is encrypted and signed as well. Only when `CONFIG_SECURE_IMAGE`
is off too is the base file copied byte for byte — the one form that boots a
board with the `SC_EN` fuse clear and no security header in the firmware.

The BootROM decrypts the body under the `SC_DEC_EN` fuse alone — `sfc_boot.c`
gates `decrypt_spl()` on `is_boot_dec_enabled()` and ignores head byte `0x14`
when that fuse is clear — so `SC_EN` and `SC_DEC_EN` must be burned in the same
round. The firmware payload is always encrypted: the SPL verifier decrypts it
unconditionally with the key carried in the firmware total header.

| Setting | Effect |
| --- | --- |
| `crypto.spl_body_encrypt: false` (default) | write the head (`0x17` from `CONFIG_SECURE_IMAGE`, declared length, CRC7), keep the body plaintext and unsigned |
| `crypto.spl_body_encrypt: true` | same head, then encrypt the body and sign it |
| `CONFIG_SECURE_IMAGE` off | `CONFIG_SPL_BIN_FILE` is prepended byte for byte, `0x17` stays as delivered |

The pack tools take the processed image through `--spl`; the `.config` keeps
pointing at the base SPL, which stays the single input artifact.

## Differences from the reference implementation

- Kconfig symbols are replaced by command-line options; no `autoconf.h`
  dependency, so the same binary serves every configuration.
- Padding no longer rewrites the declared length on its own; the length is
  written once, after padding, from the same value the CRC7 range uses. Final
  images are byte identical.
- Images shorter than `0x800` or longer than 1 MiB are rejected instead of
  being silently extended or truncated.
- `--length keep` is new, see above.
- Encryption refuses to pad, and only covers the declared body; see above.
- Signing refuses a body that is not 64-byte aligned instead of rounding the
  declared length up without recomputing the CRC7.

## Status

The tools are wired into the build behind `crypto.spl_body_encrypt`; see
"Preparation and build wiring".
