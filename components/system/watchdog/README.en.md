# System watchdog component

English | [中文](README.md)

`components/system/watchdog` is the system-level watchdog service. Instead of
letting every caller configure `HP_WDT` itself, this component owns one policy:
an armed watchdog, a feeder thread that keeps it alive, and a reboot entry that
resets the SoC through the same watchdog. It builds one library,
`im_system_watchdog`, from two independently selectable parts:

- `CONFIG_SYSTEM_WATCHDOG_REBOOT` builds `im_system_reboot()`, the
  one-shot reset entry. It needs neither the feeder thread nor a started
  service.
- `CONFIG_SYSTEM_WATCHDOG` builds the supervision service (feeder thread plus
  `init()`/`deinit()`) and selects the reset entry as well.

Both options select `CONFIG_MIDDLEWARE_WDT` (and through it the WDT driver, CPM
and IRQ drivers). The parts share only the `initialized` flag, not a thread.

## Lifecycle

The SDK does not start the service by itself. The application calls
`im_system_watchdog_init()` from its own init, for example
`app_board_init()` in `app/board/app_board.c`, so the supervision covers the
rest of the application startup. `im_system_watchdog_init()`:

- configures `HP_WDT` for a direct reset and arms it;
- creates the feeder thread (`im_sys_wdt`, 2048-byte stack, normal priority),
  which calls `im_wdt_feed()` once per period;
- is idempotent: calling it while the service runs returns `IM_OK` and leaves
  the running configuration untouched.

If the feeder thread stops being scheduled for longer than the timeout -- a
deadlock, an interrupt storm, a hang inside the feeder itself -- the watchdog
resets the SoC. Nothing else in the image needs to feed it.

`im_system_watchdog_deinit()` sets the running flag to false, joins the feeder
thread and disables the watchdog. After it returns nothing supervises the chip
any more.

## Configuration

```c
im_system_watchdog_config_t config = {
    .timeout_ms = 4000,      /* 0 = SDK default (1000 ms) */
    .feed_period_ms = 1000,  /* 0 = timeout_ms / 4 */
};
error_code_t ret = im_system_watchdog_init(&config);
```

Pass `NULL` to start with the SDK defaults. A feed period that is greater than
or equal to the timeout is replaced by `timeout_ms / 4`; the period never goes
below 10 ms. The timeout is handed to `im_wdt_init()`, so hardware limits are
checked there and reported through the return code.

## Reset on request

`im_system_reboot()` is the single reset entry for applications
(settings page power action, face application, ...): it asks the WDT middleware
for the shortest legal direct reset, then returns. The counter keeps running,
so the chip resets a moment later; callers must not rely on any code after the
call running. A running feeder stops on its next feed, which the middleware
rejects while the reset is pending.

The reset entry does not depend on the feeder thread: it only reads the
`initialized` flag through the state module (`get`/`set` accessors in
`src/im_system_watchdog_internal.h`). The flag belongs to the supervision
lifecycle: `init()` sets it once the WDT is armed, `deinit()` clears it. When
it is clear the function configures the same default watchdog itself for the
one-shot request, so every reboot path stays identical, whether or not
supervision is running.

Products that only offer a restart (power menu, settings page) can build just
this entry with `CONFIG_SYSTEM_WATCHDOG_REBOOT=y`; the feeder thread and the
supervision service are then left out of the image.

## API

The contracts are in `include/im_system_watchdog.h`:

- `im_system_watchdog_init(const im_system_watchdog_config_t *config)`;
- `im_system_watchdog_deinit(void)`;
- `im_system_reboot(void)`.

All three return `error_code_t`; `IM_OK` on success.

## Examples

The example starts the service with a 4 s timeout and a 1 s feed period, then
idles. It contains no application logic: the point is to show that the feeder
thread alone keeps the SoC alive.

```text
source tools/imde/env.sh
imde use-defconfig \
    components/system/watchdog/examples/defconfigs/watchdog_example_defconfig
imde configure --fresh
imde build
```

`--fresh` is required when switching defconfigs: the build directory caches the
`CONFIG_*` symbols and the selected component example, including an explicit
`SDK_APP_DIR`. Clear that one with
`imde -D SDK_APP_DIR= configure --fresh` when it was set before.

The example defconfig selects `G32S107_EVB` and the matching `s107ezqc` SPL
binary; change the board and `CONFIG_SPL_BIN_FILE` there for a different target.
The output is the usual `build/artifacts/` set, with `spl_with_zero.bin` as the
flash image.

What it logs: the service's own `system watchdog: armed, timeout ... ms, feed
period ... ms` line, then `watchdog example: alive` every 5 s. The absence of the
periodic line while the firmware stays up means the application thread stopped,
not the watchdog -- the feeder is a separate thread. To see a reset, hang the
feeder thread (or stop the scheduler) for longer than the timeout; the SoC
restarts and the log starts over.

## Using it in an application

Enable it from the defconfig:

```text
CONFIG_SYSTEM_WATCHDOG=y          # supervision thread + reset entry
# or, for a restart-only product:
CONFIG_SYSTEM_WATCHDOG_REBOOT=y   # reset entry without the feeder thread
```

and start it from the application init; call `im_system_reboot()` for
every user-visible restart, guarded by `CONFIG_SYSTEM_WATCHDOG_REBOOT` when the
reset entry is optional for the product.
