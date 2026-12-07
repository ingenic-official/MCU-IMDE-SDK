# Secure Image Tool

`secure_image` packages the application firmware into a secure-boot image. It reads security
parameters, signs protected partitions, encrypts the firmware payload, and produces the final image
used by `imde build`.

For the end-to-end workflow in Chinese — switch relationships, key storage modes, GUI and JSON
steps, burning, failure diagnosis, recovery and known limits — see
[secure_boot_guide_zh.md](secure_boot_guide_zh.md). This file stays the parameter reference.

The generated image layout depends on whether the final image should include an SPL:

```text
[SPL][security header][partition headers][encrypted firmware]
[security header][partition headers][encrypted firmware]
```

Use the first layout for a complete image loaded by the production boot flow. Use the second
layout when the SPL is provided separately by the boot medium or test loader.

The standard configuration method is to edit this JSON file directly:

```text
tools/secure_image/secure_image.json
```

The JSON file is the configuration source used by the build. It stores the partition table, protected
partitions, input image paths, and key paths. The repository contains a template with the partition
layout fields already filled; add the paths for the files used by your project.

If a visual editor is preferred, the project currently provides a Linux-only GUI. It edits the same
JSON file and can also import or synchronize an autodev `.cfg` file. The GUI is optional; it is not
required for building a secure image.

## Requirements

- Python 3 and the Python `cryptography` package for secure image packing.
- An SPL built with secure boot enabled.

The optional GUI additionally requires a Linux environment with Qt 5 development files and CMake.

On Ubuntu:

```sh
sudo apt install qtbase5-dev cmake python3 python3-cryptography
```

## Filesystem partition images

Secure-image packaging consumes existing FAT or YAFFS2 partition images; it
does not create the filesystem itself. Generate the filesystem first with:

```sh
tools/imde/bin/imde fs build --type fat --source <resources> --output <fs.fat>
tools/imde/bin/imde fs build --type yaffs2 --source <resources> --output <fs.yaffs2>
```

Then set the generated path in the matching partition's `image` field in
`secure_image.json`. See `tools/imde/fs_pack/README.md` for the complete CLI.

## Configure the JSON (recommended)

Edit the configuration file directly:

```sh
${EDITOR:-vi} tools/secure_image/secure_image.json
```

At minimum, fill in these fields under `crypto`:

- `private_key_path`: RSA private key in PEM format.
- `aes_key`: AES key file; 16 bytes for AES-128 and 32 bytes for AES-256.
- `aes_iv`: 16-byte IV for CBC modes; leave it empty for ECB modes.

Then review the `partitions` and `protect` fields. `uboot` is protected automatically, and its
`image` field selects the firmware the build packages: when it is set, that file is signed and
encrypted instead of the payload produced by the build itself. For every additional protected
partition, add its input image path in that partition's `image` field.

The complete field description and an example are in [Edit JSON directly](#edit-json-directly).

## Configure with the Linux GUI (optional)

The GUI is available only in a Linux environment. From the SDK root, run:

```sh
./tools/secure_image/secure_image_gui.sh
```

The launcher configures and builds the GUI when needed, then starts it. It opens the same
`tools/secure_image/secure_image.json` used by the build. Use `--sdk-root PATH` when the SDK root
cannot be inferred from the script location:

```sh
./tools/secure_image/secure_image_gui.sh --sdk-root /path/to/imde_sdk
```

The first run requires Qt 5 and CMake. The launcher builds the GUI under `build/secure_image_gui`;
this directory is a local build directory and is not part of the configuration.

Under WSLg the launcher selects Qt's X11 plugin (`QT_QPA_PLATFORM=xcb`) before starting the GUI.
The WSLg Wayland compositor places every window itself and ignores the position Qt requests, which
puts message boxes in the screen's top-left corner; with the X11 plugin Qt centres each dialog on
the main window. Set `QT_QPA_PLATFORM` in the environment to override the choice.

### Partition table

- Import an existing autodev `.cfg` file.
- Add or remove partitions and edit their offsets and sizes.
- Select partitions for additional signature protection. `uboot` is protected automatically.
- Set the input image for each partition that must be included: type the path in the image cell,
  or press the 「浏览…」 button at the end of the row, which opens the file dialog in
  `build/artifacts`.
- Save the configuration. The JSON stores the complete partition table, so it can be used without
  a `.cfg` file. When a `.cfg` path is set, saving also synchronizes the edited partition table to
  that file and keeps it available for the autodev workflow.
- The GUI reopens the JSON saved last time on startup; when that file no longer exists it falls
  back to `tools/secure_image/secure_image.json`. Closing the window with unsaved edits asks for
  confirmation first.

#### autodev `.cfg` format

The GUI and the `--cfg` option accept the profile `.cfg` exported by the current autodev burning
tool:

```ini
[storage]
kinds=nor,nand
default=nand

[storage.nand]
Partition0="uboot,0x0,0x800000,0,MTD_MODE,0,"
Partition1="fs,0x800000,0x2800000,0,MTD_MODE,0,"

[firmware]
uboot=firmware/bundles/g32s10/uboot.bin
fs=fs.yaffs2
```

- `[storage]` `default=` selects the active `[storage.nand]` or `[storage.nor]` table. A cfg that
  carries both tables without `default=` is rejected.
- `PartitionN` rows start with `name`, `offset`, and `size`; the autodev fields after them are kept
  verbatim on write-back.
- `[firmware]` maps a partition name to its input image. `config=` names a bundle descriptor, not a
  partition image. Relative paths are resolved against the cfg directory.

A `.cfg` written by the previous burning tool (`[spiPartition]` plus `[policyN]`) is no longer
supported and is rejected with an error. On write-back the GUI rewrites only the `PartitionN` rows
and the `[firmware]` image paths, leaves every other section and line tail unchanged, and saves a
`<name>.bak` backup first.

### Security parameters

- Select the RSA private key in PEM format; RSA-3072 and RSA-4096 are supported, see
  [RSA key size](#rsa-key-size).
- Select the AES cipher mode: `0: AES-128-CBC`, `1: AES-256-CBC`, `2: AES-128-ECB`, or
  `3: AES-256-ECB`.
- Select an existing AES key or generate one with the GUI. Generation follows the selected key
  storage mode and refuses a mode that does not match the selected AES mode. One round also
  creates an RSA-4096 private key (`rsa4096_private.pem`) and a 16-byte IV (`aes_iv.hex`) in the
  chosen output directory and fills all three path fields with them; a board whose fuses are
  already burned keeps the key it was provisioned with, so replacing the RSA key or the AES key
  produces an image that cannot boot on it.
- Select a 16-byte IV for CBC modes. ECB modes do not use an IV and may leave it empty.
- Select the AES key storage mode `0` through `7`.
- `BootROM 校验 SPL`: unchecked by default, because a board that has not been provisioned has the
  `SC_EN` and `SC_DEC_EN` fuses clear and boots only a plaintext SPL body. When checked, packing
  signs the SPL body and encrypts it; this requires `SC_EN` and `SC_DEC_EN` to be burned in the
  same round. The SPL head is written either way: byte `0x17` follows `CONFIG_SECURE_IMAGE`, so
  with secure packaging on the SPL verifies the firmware behind its security header. While
  unchecked the body stays plaintext and unsigned. The round `?` button next to the checkbox shows
  the same hint on hover and on click.

Modes `1` through `3` apply to AES-128 and modes `4` through `7` to AES-256. The GUI and
`secure_image.py` accept the same modes and reject a mode that does not match the AES mode. Modes
`3` and `6` OR `OS_KEY` with `USER_KEY`; their material is resolved by keeping the whole key in
`OS_KEY` and leaving `USER_KEY` at zero, so the two halves still OR back to the key.

Key files must be stored outside the SDK tree. The configuration stores file paths, not key data.

The total header carries the RSA modulus and, for key storage mode `0`, the AES key and IV in the
byte order the secure engine loads them: each 32-bit word is stored word swapped. `secure_image.py`
swaps on write and on read back, so key files keep their normal byte order.

### RSA key size

Only RSA-3072 and RSA-4096 are supported; any other size is rejected by `spl_sign.py` and
`secure_image.py`.

| Bits | Modulus / signature | Container slots |
| --- | --- | --- |
| 3072 | 384 bytes | `0x200` and `0x400`, each padded to 512 bytes |
| 4096 | 512 bytes | `0x200` and `0x400`, each filled completely |

Neither the image nor its header declares the key size. Both levels read it from the eFuse field
`SC_RSA_TYPE_SEL`, the two bits that follow the `PROT` segment: the BootROM reads the 32-bit word
at `0x0c` once, where `PROT` occupies bits 0..15 and bits 16..17 carry the type selection.

| Value | BootROM type | Accepted by the SPL firmware verifier |
| --- | --- | --- |
| `0` | RSA-4096, hardware engine | yes |
| `1` | RSA-3072, hardware engine | yes |
| `2`, `3` | software RSA variants | no |

The BootROM uses that value for the SPL signature and the SPL uses it again for the firmware
header, so a board runs one key size for both levels. Values `2` and `3` are accepted by the
BootROM but fail the firmware header check, so the packaging tools never produce them.

Read the two halves with read-only eFuse commands. `PROT` and the type field are separate segments
(`PROT` at `0x0c`, 2 bytes; the type field at `0x0e`, 2 bytes), and the SDK eFuse middleware
rejects a transfer that spans two segments, so `0x0c` must be read as 2 bytes and the type from
`0x0e`:

```text
efuse_tool r 0x0c 2   # reply 09 00 -> SC_EN (bit 0) and SC_DEC_EN (bit 3) set
efuse_tool r 0x0e 2   # bits 0..1 of the reply are SC_RSA_TYPE_SEL
```

`efuse_tool r 0x0c 4` is rejected for the same reason, so the two segments must be read
separately and the type shifted by 16 bits to get the value the BootROM sees. This toolchain
never programs the type field, so on a board it provisioned the field still reads back as zero:
type `0`, RSA-4096.

The public exponent must be 65537. `PROT` bit 2 (`SC_RSA_E3`) selects `e = 3`,
which no tool here generates, so that bit must stay clear. `generate-key` always creates an
RSA-4096 key (`rsa4096_private.pem`); to use 3072, supply your own PEM in `crypto.private_key_path`
on a board whose fuses select type `1`. A key whose size does not match the fuses boots no
further than `reset in 4ms`, with no SPL output on the serial port.

### eFuse AES key material

Key storage modes `1` through `7` take the AES key from eFuse, and the engine applies the same
per-word order there: it loads each 32-bit fuse word with its most significant byte first. The
material burned into `OS_KEY`/`USER_KEY` therefore holds the AES key with every 32-bit word byte
swapped, in fuse address order (`OS_KEY` first), while `crypto.aes_key`, `--aes-key`, and the
`generate-key` / `export-key` key file stay in normal cipher byte order.

`secure_image.py` converts between the two with `efuse_word_swap()`: `generate-key`, `export-key`,
the `build` and the `key.bin` artifact write the swapped material, and `gen_provision_header.py`
emits `im_provision_aes_key` swapped for `efuse_tool provision key`. The material is always derived
from `crypto.aes_key`; there is no separate material file to supply. That header follows
`crypto.aes_mode` and `crypto.aes_key_cfg_mode`: an AES-128 key occupies the first half of the
32-byte array and the second half stays zero, modes `1` and `4` fill `OS_KEY`, modes `2` and `5`
fill `USER_KEY`, modes `3` and `6` fill `OS_KEY` and leave `USER_KEY` zero (the OR of the two halves
is then the key itself), and mode `7` fills both halves in fuse address order. Burning normal-order
key bytes would leave the engine with a different key and the SPL would fail silently right after
`reset in 4ms`.

The conversion therefore checks itself: on its first use in a process it reproduces the measured
board vector (material `00..1f` must derive key `03020100..1f1e1d1c`) and raises instead of
packaging when it does not. Every `build`, `export-key`, `generate-key` and provisioning-header
generation for a key mode `1`..`7` passes through it, so a regression fails the build, not the
board. `secure_image.py self-test` prints the vector on demand.

One consequence for a board whose fuses already hold material: its AES key is the swapped material,
so `crypto.aes_key` must be set to that swapped value for the image to match the fuses. The tool
cannot check the fuses themselves; keeping the two in step is the customer's responsibility, and a
mismatch shows up as a board that reboots right after `reset in 4ms`.

### Provisioning data in the firmware image

With `CONFIG_SECURE_IMAGE` and `CONFIG_MIDDLEWARE_SHELL_CMD_EFUSE` both enabled, the build generates
`generated/im_provision_data.h` from the same JSON and compiles it into the firmware. It carries the
SCBOOT fingerprint and `im_provision_aes_key`, so `efuse_tool <gpio> provision write|key|enable`
runs on the target without a host-side key file, and the values it burns cannot drift from the
image the board is going to run.

That convenience has a cost: the eFuse material derived from `crypto.aes_key` is inside the firmware
image and can be read back from it, and the fingerprint identifies the signing key. This is
acceptable for a provisioning image that stays with the line that burns the fuses, but it is not the
recommended shape for a released or field-updated image. Build those without the provisioning
command — drop `CONFIG_MIDDLEWARE_SHELL_CMD_EFUSE`, or build them without `CONFIG_SECURE_IMAGE` —
and keep a separate provisioning build for the burning step. Only the board that programs the fuses
needs the material; a provisioned board only needs the matching key on the host side.

### Save and load

The default JSON file is:

```text
tools/secure_image/secure_image.json
```

The GUI loads this file when it exists. Save to this location for the default build flow, or set
`CONFIG_SECURE_IMAGE_CONFIG` to another JSON file. Relative paths are resolved relative to the JSON
file. Without the GUI, edit the JSON directly; no `.cfg` file is required when `partitions` is
complete.

## Enable secure packaging

Start from the board configuration already selected for the application. Keep that configuration;
do not replace it with a separate secure-image configuration.

For a new project, `config/g32s10/g32s10_v1_secure_template_defconfig` is a ready starting point: a
minimal V1 configuration with `CONFIG_SECURE_IMAGE`, `CONFIG_FIRMWARE_PREPEND_SPL` and
`CONFIG_SPL_BIN_FILE` already set, and `CONFIG_SECURE_IMAGE_CONFIG` pointing at
`tools/secure_image/secure_image.json`. It is a template, not a buildable project: fill in the JSON
key paths and partition images before the first build.

For a new build, select the board configuration first:

```sh
tools/imde/bin/imde list-defconfigs
tools/imde/bin/imde use-defconfig g32s10 g32s10_v1_mini_defconfig
```

If `.config` already exists, keep it. Open the configuration menu:

```sh
tools/imde/bin/imde menuconfig --configure-if-needed
```

In the menu, enable **Secure Image Packaging**. This preserves the selected board and application
settings and enables the secure packaging path. Enable **Prepend SPL binary to final firmware
image** and set `CONFIG_SPL_BIN_FILE` to the actual secure-boot-enabled SPL only when the final
image must include the SPL. Leave that option disabled when the final image starts with the
security header.

The build requires:

- `CONFIG_SECURE_IMAGE=y`;
- a valid JSON file containing the RSA private key and AES key paths;
- a 16-byte IV for CBC modes;
- a partition table in JSON, or an autodev `.cfg` file;
- input images for any additional protected partitions.

When `CONFIG_FIRMWARE_PREPEND_SPL=y`, also set `CONFIG_SPL_BIN_FILE` to a secure-boot-enabled SPL.

The build fails with a clear error when a required path, key, IV, or secure-boot SPL is missing or
invalid. It never falls back to an ordinary image.

## Build

After editing `secure_image.json` directly, or saving it with the optional GUI, run:

```sh
tools/imde/bin/imde configure
tools/imde/bin/imde build
```

`imde build` reads the JSON and performs the firmware build and secure packaging. The GUI only
maintains the configuration files; it does not build the firmware or program eFuse.

## Edit JSON directly

The JSON file is the normal configuration entry point, whether or not the GUI is installed:

```text
tools/secure_image/secure_image.json
```

The repository template lists every field under `crypto`, left unset so the schema is visible
before any key exists: a path is `""`, a numeric option is `null`, and `null` selects the tool
default (`aes_mode` 1 = AES-256-CBC, `aes_key_cfg_mode` 0 = key in the security header).
`spl_body_encrypt` accepts only `true` or `false` and defaults to `false`.

Example:

```json
{
  "schema_version": 1,
  "cfg_path": "",
  "partitions": [
    {"name": "uboot", "offset": "0x0", "size": "0x800000"},
    {"name": "fs", "offset": "0x800000", "size": "0x2800000", "image": "/path/to/fs.yaffs2"},
    {"name": "data", "offset": "0x3000000", "size": "0x5000000"}
  ],
  "protect": ["fs"],
  "crypto": {
    "private_key_path": "/path/to/rsa4096_private.pem",
    "aes_key": "/path/to/aes_key.bin",
    "aes_iv": "/path/to/aes_iv.bin",
    "aes_mode": 1,
    "aes_key_cfg_mode": 0,
    "spl_body_encrypt": false
  }
}
```

Important fields:

- `partitions`: complete partition table. Each item contains `name`, `offset`, and `size`; add
  `image` when that partition is protected and needs an input image. The `uboot` entry accepts an
  `image` as well, and it is authoritative for the packed firmware; without it the payload the
  build produced is packaged. The file must be the raw application firmware: a file that starts
  with an SPL container header or with a secure image header is rejected, and so is a file that
  does not fit its partition once padded to the 64-byte AES block.
- `cfg_path`: optional autodev `.cfg` path. When present, the GUI reads it on load and synchronizes
  changes back to it on save. The build can use the JSON table when this is empty or unavailable.
- `protect`: partitions requiring additional signature protection. `uboot` is automatic.
- `partition_images`: accepted for compatibility with older JSON files; new files should put the
  image path in the corresponding `partitions` item.
- `crypto.private_key_path`: RSA private key path; required for secure packaging. RSA-3072 and
  RSA-4096 are supported, see [RSA key size](#rsa-key-size).
- `crypto.aes_key`: AES key path; required for secure packaging.
- `crypto.aes_iv`: 16-byte IV for CBC modes; omit it for ECB modes.
- `crypto.aes_mode`: AES mode `0` through `3`.
- `crypto.aes_key_cfg_mode`: AES key storage mode `0` through `7`. `0` stores the key in the
  security header. `1` and `2` take an AES-128 key from `OS_KEY` and from `USER_KEY`. `3` ORs
  `OS_KEY` with `USER_KEY`. `7` takes an AES-256 key from `OS_KEY` followed by `USER_KEY`. `4` and
  `5` take the first 16 bytes from `OS_KEY` and from `USER_KEY` and the last 16 bytes from the
  header; `6` ORs the two fuse halves for the first 16 bytes and takes the last 16 bytes from the
  header. Modes `1` through `3` require an AES-128 mode, modes `4` through `7` an AES-256 mode.
  The eFuse material for every mode is derived from `crypto.aes_key` as described in
  [eFuse AES key material](#efuse-aes-key-material); no field supplies it and there is no
  `crypto.efuse_key` any more. Burning fuses cannot be undone, so the GUI asks for confirmation
  before saving a configuration whose key storage mode is not `0`.
- `crypto.spl_body_encrypt`: `false` (default) or `true`; the "BootROM 校验 SPL" switch, and the
  only control over the SPL body. `true` encrypts the body `[0x800, length)` and signs the SPL;
  `false` keeps the body plaintext and unsigned. The head is written either way: byte `0x17`
  (`firmware_secure_boot_en`) follows `CONFIG_SECURE_IMAGE`, not this switch, because with secure
  packaging on the firmware always sits behind a security header and the SPL has to verify it. A
  base SPL built with the SPL-side secure-boot switches off carries `0x17=0`, so leaving the head
  alone would boot the firmware through the ordinary path and fail. A board whose `SC_EN` fuse is
  burned cannot boot a plaintext body, so `true` must be set once the fuses are burned; the `false`
  default keeps a freshly delivered board, whose fuses are still clear, bootable without any extra
  step. There is no separate build option for the SPL.

## Verify the output

Inspect the generated image without an SPL prefix:

```sh
python3 tools/secure_image/secure_image.py inspect \
    --image <secure_image.bin>
```

Inspect an image with a prepended SPL:

```sh
python3 tools/secure_image/secure_image.py inspect \
    --spl <spl.bin> --image <secure_image.bin>
```

Verify an image without an SPL prefix:

```sh
python3 tools/secure_image/secure_image.py verify \
    --image <secure_image.bin> \
    --cfg <autodev.cfg> --public-key <rsa_public.pem>
```

Verify an image with a prepended SPL:

```sh
python3 tools/secure_image/secure_image.py verify \
    --spl <spl.bin> --image <secure_image.bin> \
    --cfg <autodev.cfg> --public-key <rsa_public.pem>
```

`verify` reports `"verified": "secure"` when the image passes validation.

Check the eFuse AES key material convention on its own:

```sh
python3 tools/secure_image/secure_image.py self-test
```

It prints the measured material, the key derived from it, and the expected key, with
`"result": "pass"` and exit code 0 when the conversion still matches the board.
