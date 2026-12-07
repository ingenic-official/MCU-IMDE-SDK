# V0 RTT 日志测试

本例通过 SEGGER RTT 通道 0 输出中文、递增计数的十进制和十六进制表示，以及长文本。日志使用 CRLF，每组间隔约 1 秒。

在 V0 单核配置中启用以下选项。

```text
CONFIG_BUILD_CORE_V0=y
CONFIG_G32S10_V0_TIMER=y
CONFIG_THIRD_PARTY_SEGGER_RTT=y
```

在 SDK 根目录构建，使用 `SDK_APP_DIR` 选择本例作为 V0 应用入口。

```bash
tools/imde/bin/imde --no-preset -B build-rtt -D SDK_APP_DIR=code/examples/v0/v0_rtt_test configure
tools/imde/bin/imde --no-preset -B build-rtt build
```

通过 JTAG 加载并运行 `build-rtt/artifacts/g32s10_v0.elf`，在上位机选择 **RTT Log** 和通道 **0**，点击 **开始采集**。本机默认 Tcl 地址为 `127.0.0.1:6666`，RTT TCP 地址为 `127.0.0.1:9090`。以本次构建的 ELF 符号 `_SEGGER_RTT` 为准定位控制块。

采集开始后可看到类似输出，计数值取决于连接时机。

```text
测试计数 decimal=1 hex=0x00000001
测试长文本 ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz 0123456789
```
