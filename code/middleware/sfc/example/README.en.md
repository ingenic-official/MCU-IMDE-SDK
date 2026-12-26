# SFC Middleware Example

English | [中文](README.md)

This in-tree application demonstrates the Common SFC layer (`im_sfc.h`), the
smallest shared surface of the SFC middleware: controller init, hand-built
CDT command chains and one synchronous transfer per chain. No NOR/NAND
middleware, MTD or DFS involvement and no Burner parameter block required.

The example builds four CDT chains:

- `READ_ID` 0x9F: read 3 JEDEC ID bytes.
- `READ` 0x03 + 3-byte row address: read 32 bytes.
- `ERASE` 0x06 WREN -> 0x20 4 KB sector erase -> 0x05 RDSR hardware poll
  (WIP==0): erase the sector under test.
- `WRITE` 0x06 WREN -> 0x02 page program -> 0x05 RDSR hardware poll
  (WIP==0): program 32 bytes. This chain shows the CDT write flow: linked
  command phases and a trailing status-poll phase that the hardware waits
  on, so the driver never busy-loops.

Data path: erase the sector at `SFC_EXAMPLE_TEST_OFFSET` (0x00FFF000), program
the pattern, read it back through the `READ` chain and compare.

The opcodes are all from the common JEDEC set, but the chains are
NOR-semantic: `0x03`/`0x02` access the NOR array directly and `0x05` polls
the NOR status register. On SPI NAND the same opcodes move the cache
register instead (`0x02` needs a `0x10` execute) and busy status comes from
`0x0F`/`0xC0` Get Feature.

## Prerequisites

- The test erases and writes the final 4 KB sector of a 16 MB NOR. This is
  destructive; make sure that sector is not used by firmware or persistent
  data on the target board.
- The example defconfig targets the G32S107 SK full board with console UART0
  at 115200. It builds the payload only; enable `CONFIG_FIRMWARE_PREPEND_SPL`
  and set `CONFIG_SPL_BIN_FILE` when a complete flash image is required. SFC
  bus clock is set to 10 MHz in `main.c`.

## Build

Run these commands from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/sfc/example/sfc_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/sfc/example \
    --no-preset -B build/sfc-example-nor configure
tools/imde/bin/imde --no-preset -B build/sfc-example-nor build
```

`SDK_APP_DIR` selects this example's `main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

## Expected Output

```
JEDEC ID: ef 40 18
sector erase at 0x00fff000 done
SFC common-layer example PASS
```

## Return To The Default Application

The default build directory caches `SDK_APP_DIR`. Clear the selection and
configure again before returning to `main/core_v1/main.c`:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
