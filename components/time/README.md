# 时间服务组件

[English](README.en.md) | 中文

`components/time` 是应用级时间能力层：包含基于 lwIP socket 的 NTP 客户端、同步策略、组件内维护的固定偏移时区，以及本地时间门面。它构建一个库 `time_service`，由 `CONFIG_TIME_SERVICE` 选择。

## 生命周期约定

`im_time_service_init()` 准备该层（锁、配置、时区），并且是幂等的；`im_time_service_start()` 创建同步工作线程，`init()` 有意不自动启动它——只需要设置时钟的应用不应创建网络任务。向 `init()` 传入 NULL 以使用持久化配置，或传入 `im_time_config_t` 以在本次启动中导入配置（仅 RAM，不读写文件）。工作线程在程序整个生命周期内运行，没有停止接口：清除 `auto_time_enable` 可停止自动同步。

## 时钟模型

SDK 没有电池供电的 RTC，因此该组件维护墙上时钟（`src/im_time.c`）。它是以单调时基 `sys_time_get_us()`（CLINT mtime，24 MHz，1 µs）为锚点的 epoch；调用约定位于 `include/im_time_service.h`。调用方需要了解三条规则：

- 在 `im_time_settimeofday()` 应用结果之前，时钟无效：`im_time_clock_is_valid()` 返回 false，`im_time_gettimeofday()` 返回 `IM_ERR_NOT_READY`。0 是合法 epoch，因此没有哨兵值；
- `im_time_get_local_tm()` 按配置偏移移动 UTC epoch，并使用 `gmtime_r()` 分解；`im_time_set_local_tm()` 是逆操作。Newlib 的 `TZ` 保持不变，因此 `localtime_r()`/`mktime()` 仍看到 UTC；
- libc 的 `time()`/`gettimeofday()` 和 POSIX 的 `clock_gettime()`/`clock_settime()` 未被覆盖，仍保持相对于启动的时间（`code/common/src/newlib_port.c`、`code/os/posix/clock.c`）。日历时间请使用 `im_time_*` 调用。

设置后，时钟随单调时基前进，其精度完全取决于该时基；断电后不会持久化任何内容。

**Epoch 范围。** `im_time_ntp_query()` 返回无符号 32 位 Unix 秒，因此范围为 **2106-02-07 06:28:15 UTC**。这里的 `time_t` 为 64 位，时钟内部保存 `int64_t` 微秒 epoch，因此 2038 年不会溢出；32 位 NTP 时间戳会在 2036-02-07 回绕，但 `im_time_ntp.c` 中的无符号减法可吸收第 1 个纪元。修改前请阅读该处注释。

## API

接口约定位于 `include/im_time_service.h` 和 `include/im_time_config.h`。概要如下：

- `init`/`start` 管理该层和工作线程。`start()` 立即同步，失败后每 5 秒退避重试，成功后每天同步一次。
- `im_time_ntp_query()` 执行一次阻塞查询，不设置时钟；`im_time_service_sync_now()` 在调用线程上执行查询（阻塞，因此请在任务中调用），在 `init()` 之后无论是否 `start()` 都可工作，并且不影响工作线程的自动调度。
- `im_time_settimeofday()`/`im_time_set_local_tm()` 写入时钟；`im_time_gettimeofday()`/`im_time_get_local_tm()` 读取时钟。
- `im_time_ntp_set_server()`/`im_time_set_timezone()` 更新并持久化配置；`im_time_get_config()`/`im_time_update_config()`/`im_time_save_config()` 用于设置页流程。

## 时区

`im_time_set_timezone()` 接受 `UTC+8`、`GMT-5`、`UTC+5:30` 和 POSIX `Etc/GMT-8`（符号相反，因此 `Etc/GMT-8` 表示 UTC+8）。该值按 UTC 以东的有符号偏移保存。默认值为 `IM_TIME_DEFAULT_TIME_ZONE`（`Etc/GMT-8`）；无效值或 `NULL` 会回退到默认值。不支持 zoneinfo 数据库和夏令时。

## 配置

JSON 文件位于 `/data/time_config.json`（cJSON + `json_utils`）：

```json
{
  "auto_time_enable": 1,
  "server_ip": "ntp.aliyun.com",
  "time_zone": "Etc/GMT-8"
}
```

`auto_time_enable` 只控制工作线程的自动尝试：设为 `0` 时停止周期同步，但 `im_time_service_sync_now()` 仍可运行。该字段缺省时默认为 `1`，每次自动尝试前都会重新读取，关闭期间每 60 秒重新读取一次。

`set`/`update` 只修改 RAM，`save` 才写入文件，因此设置成功并不表示重启后仍然有效。在只读文件系统上，该值在本次启动期间保留在 RAM 中，两个服务设置函数仍会报告写入结果，即使时区已经应用。路径可通过 `im_time_config_init()` 覆盖。

对于没有存储的产品，可以清除 `CONFIG_TIME_PERSIST`（默认 `y`）：此时模块从不访问文件系统，`init()` 不读取文件，`save()` 是成功的空操作，所有值只存在于 RAM。由于默认值没有服务器，这类应用必须在每次启动时调用 `im_time_ntp_set_server()`。

## 示例

示例只有一个目的：连接已配置的 Wi-Fi 网络、启动同步工作线程并显示时钟。它不包含设置页流程；连接重试属于 Wi-Fi 服务，NTP 重试/退避策略属于时间服务。

```text
source tools/imde/env.sh
imde use-defconfig components/time/examples/defconfigs/time_example_defconfig
imde configure --fresh
imde build
```

切换 defconfig 时必须使用 `--fresh`：构建目录会缓存 `CONFIG_*` 符号和所选组件示例，包括显式设置的 `SDK_APP_DIR`。如果之前设置过，请用 `imde -D SDK_APP_DIR= configure --fresh` 清除。

前提条件：

- 可访问的 Wi-Fi 接入点；
- 板卡可访问的 NTP 服务器（默认 `ntp.aliyun.com`）；
- 使用主机名时，适配器配置中有可用的 DNS 服务器（defconfig 设置 `CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS1=223.5.5.5`）；
- 要显示的时区（默认 `Etc/GMT-8`）。

网络、NTP 服务器和时区是 `examples/im_time_example.c` 中的编译期宏（`IM_TIME_EXAMPLE_WIFI_SSID` / `_WIFI_PASSWORD` / `_NTP_SERVER` / `_TIME_ZONE`）；现场测试时请在此处修改。

示例执行流程：

1. 启动板级射频，将配置的网络保存为活动配置，并请求 Wi-Fi 服务连接；
2. 最多等待 30 秒获取连接结果并记录；失败后 Wi-Fi 服务会继续自行重试；
3. 初始化时间服务，加载已保存的设置；
4. 应用并持久化时区和 NTP 服务器；
5. 在启动前订阅时钟更新通知，以免错过首次同步；
6. 使用 `im_time_service_start()` 启动工作线程：立即查询 NTP，失败后每 5 秒重试（连续失败后最长退避到 30 分钟），成功后每天同步一次；
7. 此后每分钟使用 `strftime()` 打印一次 UTC 和本地时间，直到调用 `im_time_example_stop()`。

日志输出包括：Wi-Fi 连接结果、已应用的时区和两个设置函数的结果、每次成功同步后的 `clock updated by the time service` 以及 UTC/本地时间行、首次成功前的 `the clock is not valid yet (waiting for NTP)`，以及周期性的 UTC/本地时间行。

连接失败和 NTP 失败由服务重试，每次尝试打印一行日志。如果链路已建立但没有同步，请检查 DNS、服务器地址以及 UDP/123 是否可达。
