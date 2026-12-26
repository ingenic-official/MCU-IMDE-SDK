# AES Middleware Example

English | [中文](README.md)

This in-tree application demonstrates one AES-128 ECB DMA encrypt/decrypt
round trip through the shared AES middleware. `main.c` uses the NIST SP 800-38A
single-block known-answer vector and verifies both the ciphertext and recovered
plaintext.

The example uses the middleware public API only:

```c
im_aes_config_struct_init();
im_aes_init();
im_aes_crypt();
im_aes_deinit();
```

SoC IRQ registration, AES DMA_DONE handling, waiters, timeout recovery, cache
maintenance, address conversion, CBC IV chaining across DMA segments, and EFUSE
preparation are owned by the middleware. Applications must not register the AES
IRQ or call the HAL directly for requests managed by `im_aes_t`.

## Build

Run these commands from the SDK project root in WSL/Linux:

```sh
tools/imde/bin/imde use-defconfig code/middleware/aes/example/aes_example_defconfig
# Apply the AES example defconfig first, then select the target board from
# `menuconfig`. Confirm that the selected target provides `AES` and `IRQ_AES`.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/aes/example configure
tools/imde/bin/imde build
```

The example defconfig should enable the FreeRTOS OS API, PLIC/IRQ framework,
AES driver, AES middleware, UART1 console output, and the shell middleware.

`SDK_APP_DIR` selects this example's `main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

## Return To The Default Application

The default build directory caches `SDK_APP_DIR`. Clear the selection and
configure again before returning to `main/core_v1/main.c`:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
