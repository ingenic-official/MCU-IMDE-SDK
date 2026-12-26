# Filesystem Image Packaging

English | [中文](README.md)

`imde fs` creates FAT and YAFFS2 filesystem images directly from a directory.
It does not mount the generated image, require administrator privileges, or
depend on host tools such as `mkfs.fat` or `mkyaffs2`.

## Supported Types

| Type | Output | Notes |
| --- | --- | --- |
| `fat` | FAT12, FAT16, or FAT32 | Automatically selected from image size and cluster geometry; VFAT long file names are supported. |
| `yaffs2` | YAFFS2 with in-band tags | Matches the legacy `mkyaffs2 -i` layout used for SPI NAND partitions. |

## CLI

List the supported image types:

```sh
tools/imde/bin/imde fs list-types --json
```

Build a 64 MiB FAT image:

```sh
tools/imde/bin/imde fs build \
  --type fat \
  --source path/to/resources \
  --output build/artifacts/fs.fat \
  --size 64M \
  --sector-size 4096 \
  --volume-label IMDE
```

FAT logical sector size must match the block-device sector geometry used at
runtime. Use `4096` for a 4 KiB NOR erase block, the board's larger erase block
size for parts such as 32 KiB-block NOR, and `512` for RAM disks or SD/eMMC.
`CONFIG_DFS_ELM_MAX_SECTOR_SIZE` must also be at least the selected value.

Build a YAFFS2 image for 2 KiB NAND pages:

```sh
tools/imde/bin/imde fs build \
  --type yaffs2 \
  --source path/to/resources \
  --output build/artifacts/fs.yaffs2 \
  --page-size 2048
```

If `--output` is omitted, the image is written to
`<build-dir>/artifacts/fs.fat` or `<build-dir>/artifacts/fs.yaffs2`.
Existing output images are preserved unless `--force` is specified.

Inspect an image:

```sh
tools/imde/bin/imde fs inspect build/artifacts/fs.fat --json
tools/imde/bin/imde fs inspect build/artifacts/fs.yaffs2 --json
tools/imde/bin/imde fs inspect build/artifacts/fs.yaffs2 --page-size 4096 --json
```

## Machine-readable contract

Every `--json` response contains `schemaVersion`, `ok`, and `type`.
The complete response contract is available in
[`contract.schema.json`](contract.schema.json).
Successful build responses also contain:

- `source`, `output`, `imageSize`
- `fileCount`, `directoryCount`, `symlinkCount`, `payloadBytes`
- FAT: `fatType`, `sectorSize`, `clusterSize`, `totalClusters`,
  `usedClusters`, `freeClusters`, `volumeLabel`
- YAFFS2: `pageSize`, `dataBytesPerPage`, `inbandTags`, `objects`, `pages`

Errors emitted by `imde` after command dispatch use:

```json
{
  "schemaVersion": 1,
  "ok": false,
  "error": {
    "code": "filesystem_pack_error",
    "message": "..."
  }
}
```

VS Code integrations should discover available types with `fs list-types`
instead of hard-coding option metadata, and should use the absolute `output`
path returned by a successful build.

## Determinism and source metadata

- Entries are sorted before packing so directory traversal order is stable.
- FAT preserves modification timestamps and UTF-16 long names.
- YAFFS2 preserves Unix mode and timestamps on POSIX hosts and uses root
  ownership (`uid=0`, `gid=0`), matching `mkyaffs2 --all-root`.
- FAT rejects symbolic links by default. Use `--follow-symlinks` only when the
  referenced content is intentionally part of the image.
- YAFFS2 stores symbolic links as YAFFS2 symbolic-link objects.

Secure-image signing is a separate operation. The generated FAT/YAFFS2 image
can be referenced as a partition image by `tools/secure_image` when secure
boot packaging is enabled.
