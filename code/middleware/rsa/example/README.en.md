# RSA Middleware Example

English | [中文](README.md)

This in-tree application validates the G32S10 RSA middleware with shared
96-, 1024-, 2048-, and 4096-bit raw modular-exponentiation vectors. Each case
performs and verifies these two operations:

1. **Public exponentiation**: `M^E mod N == G`.
2. **Private exponentiation**: `G^D mod N == M`.

The example intentionally uses only the middleware public API:

```c
im_rsa_config_struct_init();
im_rsa_init();
im_rsa_modexp();
im_rsa_deinit();
```

SoC IRQ registration, `N_CFG_DONE` and `INT_DONE` handling, waiters, timeout
recovery, RSA state transitions, and result FIFO access are owned by the
middleware. Applications must not register the RSA IRQ, install HAL callbacks,
or call the HAL directly for requests managed by `im_rsa_t`.

The shared vectors are stored as MSW-first `uint32_t` arrays, while the
middleware API accepts unsigned big-endian byte arrays. `main/main.c` converts
the vectors explicitly before making each request. This conversion is
intentional: copying the word arrays directly would produce an incorrect byte
order on the little-endian RISC-V target.

The example uses `RSA` and `IRQ_RSA` from the selected SoC target. It has no
board-specific pin configuration, but the selected board must provide the RSA
clock and IRQ routing expected by the target BSP. The 4096-bit private
operation is substantially slower than public exponentiation. The example
passes `0U` for `im_rsa_modexp()` timeout, so middleware selects its automatic
bit-length-based timeout: 200 ms for 96 bit, 500 ms for 1024 bit, 2000 ms for
2048 bit, and 8000 ms for 4096 bit.

## Build

Run these commands from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/rsa/example/rsa_example_defconfig
# Apply the RSA example defconfig first, then select the target board from
# `menuconfig`. Confirm that the selected target provides `RSA` and `IRQ_RSA`.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/rsa/example configure
tools/imde/bin/imde build
```

The example defconfig enables the FreeRTOS OS API, PLIC/IRQ framework, RSA
driver, RSA middleware, UART1 console output, and the shell middleware.

`SDK_APP_DIR` selects this example's `main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

## Expected Output

A successful run reports a `PASS` line for every modulus size and a final
application pass line:

```text
RSA middleware example: bits=96 PASS
RSA middleware example: bits=1024 PASS
RSA middleware example: bits=2048 PASS
RSA middleware example: bits=4096 PASS
RSA middleware example: PASS
```

## Return To The Default Application

The default build directory caches `SDK_APP_DIR`. Clear the selection and
configure again before returning to `main/core_v1/main.c`:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
