# FatFs SDK Notes

This directory stores the upstream FatFs source used by the DFS ElmFat backend.

- Version: FatFs R0.14b.
- Upstream-owned files stay here: `ff.c`, `ff.h`, `ffunicode.c`, `diskio.h`.
- SDK integration stays in `code/middleware/filesystem/dfs/backends/elmfat/`.
- FatFs configuration is kept at `code/middleware/filesystem/dfs/backends/elmfat/ffconf.h`.

When upgrading FatFs, update this directory as one change and verify DFS mount,
mkfs, directory, and file read/write flows separately from SDK integration
refactors.
