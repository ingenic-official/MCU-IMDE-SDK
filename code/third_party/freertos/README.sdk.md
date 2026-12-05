# FreeRTOS Kernel (vendored)

- Upstream repository: `https://github.com/FreeRTOS/FreeRTOS-Kernel`
- Imported tag: `V11.3.0`
- Imported commit: `9b777ae5c5b8e9e456065a00294d1e5f5f9facf5`

This directory keeps an unmodified snapshot of the upstream kernel files used by
the SDK OS FreeRTOS backend.

Local integration files remain outside this directory:
- `code/os/freertos/` for OS wrappers and port glue.
- `code/os/freertos/port/FreeRTOSConfig.h` for project-specific kernel config.
