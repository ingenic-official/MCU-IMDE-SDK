# Time services component

English | [中文](README.md)

`components/time` is the application-level time capability layer: an NTP client
over lwIP sockets, the sync policy around it, a fixed-offset timezone kept
inside the component, and the local-time facade. It builds one library,
`time_service`, selected with `CONFIG_TIME_SERVICE`.

## Lifecycle convention

`im_time_service_init()` prepares the layer (locks, configuration, timezone) and
is idempotent; `im_time_service_start()` creates the sync worker, which init()
deliberately does not start -- an application that only needs the clock setters
should not create a network task. Pass NULL to init() to use the persisted
configuration, or an `im_time_config_t` to import one for this boot (RAM only,
no file is read or written for it). The worker runs for the life of the program
and there is no stop: clear `auto_time_enable` to stop the automatic sync.

## Clock model

The SDK has no battery-backed RTC, so this component owns the wall clock
(`src/im_time.c`). It is an epoch anchored to the monotonic timebase,
`sys_time_get_us()` (CLINT mtime, 24 MHz, 1 µs); the call contracts are in
`include/im_time_service.h`. Three rules matter to callers:

- the clock is invalid until `im_time_settimeofday()` applies a result:
  `im_time_clock_is_valid()` is false and `im_time_gettimeofday()` returns
  `IM_ERR_NOT_READY`. 0 is a legal epoch, so there is no sentinel value;
- `im_time_get_local_tm()` shifts the UTC epoch by the configured offset and
  breaks it down with `gmtime_r()`; `im_time_set_local_tm()` is the inverse.
  Newlib's `TZ` is untouched, so `localtime_r()`/`mktime()` still see UTC;
- libc `time()`/`gettimeofday()` and POSIX `clock_gettime()`/`clock_settime()`
  are not overridden and stay boot-relative (`code/common/src/newlib_port.c`,
  `code/os/posix/clock.c`). Use the `im_time_*` calls for calendar time.

Once set, the clock advances with the monotonic timebase and is only as good as
it; nothing is persisted across power cycles.

**Epoch domain.** `im_time_ntp_query()` returns unsigned 32-bit Unix seconds,
so its range ends at **2106-02-07 06:28:15 UTC**. `time_t` is 64-bit here and
the clock keeps an `int64_t` microsecond epoch, so nothing overflows in 2038;
the 32-bit NTP timestamp rolls on 2036-02-07, but the unsigned subtraction in
`im_time_ntp.c` absorbs era 1. See the comment there before touching it.

## API

The contracts are in `include/im_time_service.h` and
`include/im_time_config.h`. In short:

- `init`/`start` manage the layer and the worker. `start()` syncs immediately,
  retries every 5 s with back-off after failures and once a day after a
  success.
- `im_time_ntp_query()` is one blocking query that does not set the clock;
  `im_time_service_sync_now()` runs one on the calling thread (blocking, so
  call it from a task), works after `init()` with or without `start()`, and
  leaves the worker's automatic schedule alone.
- `im_time_settimeofday()`/`im_time_set_local_tm()` write the clock;
  `im_time_gettimeofday()`/`im_time_get_local_tm()` read it.
- `im_time_ntp_set_server()`/`im_time_set_timezone()` update and persist the
  configuration; `im_time_get_config()`/`im_time_update_config()`/
  `im_time_save_config()` are the settings-page flow.

## Timezones

`im_time_set_timezone()` accepts `UTC+8`, `GMT-5`, `UTC+5:30` and POSIX
`Etc/GMT-8` (inverted sign, so `Etc/GMT-8` is UTC+8). The value is stored as a
signed offset east of UTC. The default is `IM_TIME_DEFAULT_TIME_ZONE`
(`Etc/GMT-8`); an invalid or `NULL` value falls back to it. There is no
zoneinfo database and no DST.

## Configuration

JSON at `/data/time_config.json` (cJSON + `json_utils`):

```json
{
  "auto_time_enable": 1,
  "server_ip": "ntp.aliyun.com",
  "time_zone": "Etc/GMT-8"
}
```

`auto_time_enable` gates the worker's automatic attempts only: with `0` the
periodic sync stops, while `im_time_service_sync_now()` still runs. It defaults
to `1` when absent and is re-read before every automatic attempt, and every
60 s while off.

`set`/`update` change RAM only and `save` writes the file, so a successful set
says nothing about what survives a reboot. On a read-only filesystem the value
stays in RAM for this boot and both service setters report the write result,
even though the timezone is applied. The path can be overridden with
`im_time_config_init()`.

`CONFIG_TIME_PERSIST` (default `y`) can be cleared on products without storage:
the module then never touches the filesystem, `init()` reads no file,
`save()` is a successful no-op and every value lives in RAM only. Because the
defaults have no server, such an application has to call
`im_time_ntp_set_server()` on each boot.

## Examples

The example has one purpose: join the configured Wi-Fi network, start the sync
worker and display the clock. It contains no settings-page flow; the join
retries belong to the Wi-Fi service and the NTP retry/back-off policy belongs
to the time service.

```text
source tools/imde/env.sh
imde use-defconfig components/time/examples/defconfigs/time_example_defconfig
imde configure --fresh
imde build
```

`--fresh` is required when switching defconfigs: the build directory caches the
`CONFIG_*` symbols and the selected component example, including an explicit
`SDK_APP_DIR`. Clear that one with
`imde -D SDK_APP_DIR= configure --fresh` when it was set before.

Prerequisites:

- a reachable Wi-Fi access point;
- an NTP server reachable from the board (default `ntp.aliyun.com`);
- for a hostname, a working DNS server in the adapter configuration (the
  defconfig sets `CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS1=223.5.5.5`);
- the timezone to display (default `Etc/GMT-8`).

The network, NTP server and timezone are compile-time macros in
`examples/im_time_example.c` (`IM_TIME_EXAMPLE_WIFI_SSID` /
`_WIFI_PASSWORD` / `_NTP_SERVER` / `_TIME_ZONE`); edit them there for a bench
run.

What it does:

1. brings the board radio up, saves the configured network as the active
   profile and asks the Wi-Fi service to join it;
2. waits up to 30 s for the join and logs the result; the Wi-Fi service keeps
   retrying on its own after a failure;
3. initialises the time service, which loads the saved settings;
4. applies and persists the timezone and the NTP server;
5. subscribes to the clock-updated notification before starting, so the first
   sync cannot be missed;
6. starts the worker with `im_time_service_start()`: it queries NTP
   immediately, retries every 5 s after a failure (backing off to 30 min after
   repeated failures) and syncs once a day after a success;
7. prints the time in UTC and in local time, formatted with `strftime()`, once
   a minute from then on until `im_time_example_stop()`.

What it logs: the Wi-Fi join result, the applied timezone and the result of
both setters, `clock updated by the time service` followed by the UTC/local
line on every successful sync, `the clock is not valid yet (waiting for NTP)`
before the first success, and the periodic UTC/local lines.

Join failures and NTP failures are retried by the services, one log line per
attempt. If the link is up but no sync arrives, check DNS, the server address
and whether UDP/123 is reachable.
