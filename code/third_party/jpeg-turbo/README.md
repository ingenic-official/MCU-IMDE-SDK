# TurboJPEG third-party library

This is the libjpeg-turbo 2.0.4 source used by the working FreeRTOS JPEGD
port (`third_party/jpeg-turbo`). The CMake source list matches that port's
Makefile, including `jsimd_none.c`, `jmemnobs.c`, and the BMP/PPM helpers used
by the TurboJPEG API. Existing source copyright notices are retained.

Enable `CONFIG_THIRD_PARTY_JPEG_TURBO=y` and declare `REQUIRES jpeg_turbo`
(or `PRIV_REQUIRES jpeg_turbo`) in a consumer component. IMVF JPEGD selects
this option automatically. The library lives in `code/third_party/jpeg-turbo`; public headers are in `src/`.

This component performs CPU software decoding. It has no dependency on
`CONFIG_DRIVER_JPEGD` or `CONFIG_MIDDLEWARE_JPEGD`.

The only codec configuration change from the working port is deriving
`SIZEOF_SIZE_T` from the compiler when available. It remains 4 on the
RISC-V 32-bit SDK.

Upstream license files are from the official 2.0.4 tag:
https://github.com/libjpeg-turbo/libjpeg-turbo/tree/2.0.4
See LICENSE.md, README.ijg, and src/jsimdext.inc.

This software is based in part on the work of the Independent JPEG Group.
