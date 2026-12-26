# 文件系统镜像打包

[English](README.en.md) | 中文

`imde fs` 可直接从目录创建 FAT 和 YAFFS2 文件系统镜像。它不挂载生成的镜像，不需要管理员权限，也不依赖 `mkfs.fat` 或 `mkyaffs2` 等主机工具。

## 支持类型

| 类型 | 输出 | 说明 |
| --- | --- | --- |
| `fat` | FAT12、FAT16 或 FAT32 | 根据镜像大小和簇几何参数自动选择；支持 VFAT 长文件名。 |
| `yaffs2` | 带内嵌标签的 YAFFS2 | 与 SPI NAND 分区使用的旧版 `mkyaffs2 -i` 布局一致。 |

## CLI

列出支持的镜像类型：

```sh
tools/imde/bin/imde fs list-types --json
```

构建 64 MiB FAT 镜像：

```sh
tools/imde/bin/imde fs build \
  --type fat \
  --source path/to/resources \
  --output build/artifacts/fs.fat \
  --size 64M \
  --sector-size 4096 \
  --volume-label IMDE
```

FAT 逻辑扇区大小必须与运行时使用的块设备扇区几何参数一致。4 KiB NOR 擦除块使用 `4096`，32 KiB 块 NOR 等器件使用板卡对应的较大擦除块大小，RAM 磁盘或 SD/eMMC 使用 `512`。`CONFIG_DFS_ELM_MAX_SECTOR_SIZE` 也必须至少不小于所选值。

为 2 KiB NAND 页构建 YAFFS2 镜像：

```sh
tools/imde/bin/imde fs build \
  --type yaffs2 \
  --source path/to/resources \
  --output build/artifacts/fs.yaffs2 \
  --page-size 2048
```

如果省略 `--output`，镜像写入 `<build-dir>/artifacts/fs.fat` 或 `<build-dir>/artifacts/fs.yaffs2`。除非指定 `--force`，否则保留已有输出镜像。

检查镜像：

```sh
tools/imde/bin/imde fs inspect build/artifacts/fs.fat --json
tools/imde/bin/imde fs inspect build/artifacts/fs.yaffs2 --json
tools/imde/bin/imde fs inspect build/artifacts/fs.yaffs2 --page-size 4096 --json
```

## 机器可读接口约定

每个 `--json` 响应都包含 `schemaVersion`、`ok` 和 `type`。完整响应约定见 [`contract.schema.json`](contract.schema.json)。

成功的构建响应还包含：

- `source`、`output`、`imageSize`
- `fileCount`、`directoryCount`、`symlinkCount`、`payloadBytes`
- FAT：`fatType`、`sectorSize`、`clusterSize`、`totalClusters`、`usedClusters`、`freeClusters`、`volumeLabel`
- YAFFS2：`pageSize`、`dataBytesPerPage`、`inbandTags`、`objects`、`pages`

命令分发后由 `imde` 发出的错误使用：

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

VS Code 集成应通过 `fs list-types` 发现可用类型，而不是硬编码选项元数据；并应使用成功构建返回的绝对 `output` 路径。

## 确定性与源元数据

- 打包前对条目排序，使目录遍历顺序稳定。
- FAT 保留修改时间戳和 UTF-16 长文件名。
- YAFFS2 在 POSIX 主机上保留 Unix 权限和时间戳，并使用 root 所有权（`uid=0`、`gid=0`），与 `mkyaffs2 --all-root` 一致。
- FAT 默认拒绝符号链接。仅当目标内容确实需要包含在镜像中时才使用 `--follow-symlinks`。
- YAFFS2 将符号链接保存为 YAFFS2 符号链接对象。

安全镜像签名是独立操作。启用安全启动打包时，生成的 FAT/YAFFS2 镜像可作为分区镜像被 `tools/secure_image` 引用。
