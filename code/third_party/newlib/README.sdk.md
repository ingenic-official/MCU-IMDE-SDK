# Bundled newlib 4.6.0

This directory contains the upstream newlib
`newlib-4.6.0.20260123` source and the static libraries used by the SDK.

The toolchain compiler is still used, but its own target `libc/libm` are not:

- `include/`: installed newlib 4.6.0 headers
- `include/nano/newlib.h`: V0 nano configuration header
- `lib/rv32imc/ilp32/nano/`: size-optimized V0 libraries
- `lib/rv32imac/ilp32/`: V1 libraries without FPU/AIE
- `lib/rv32imafc/ilp32f/`: V1 libraries with FPU
- `src/newlib-4.6.0.20260123/`: upstream source and license files

The build links `libc.a` and `libm.a` explicitly. The toolchain's legacy
`libc_nano` path is no longer used.

The V0 nano build uses nano formatted I/O and malloc, small reent, lite exit,
and disables optional I/O features to keep the SRAM-only image within 64 KiB.
