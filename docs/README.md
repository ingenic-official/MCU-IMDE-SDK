# G32S10X 开发文档

这里汇总 G32S10X SDK 的开发资料，包括开发板说明、环境搭建、编译烧录、SDK 使用、
外设接口和数据手册。

## 从哪里开始

1. 新项目先看[快速入门](getting-started/build/build.html)：准备代码、安装环境并编译固件。
2. 确认硬件从[开发板说明](boards/g32s107-evb/开发板使用从0到1.html)开始，按实际板型选择对应页面。
3. 熟悉 SDK 目录、配置和示例看[SDK 使用指南](sdk/guide/board-configuration.html)。
4. 开发外设时从[API 文档](sdk/api/gpio/api-overview.html)进入，再按需阅读 HAL、LL 和中间件接口。

## 文档栏目

| 栏目 | 主要用途 |
| --- | --- |
| [快速入门](getting-started/build/build.html) | 代码准备、环境搭建、固件编译 |
| [开发板](boards/g32s107-evb/开发板使用从0到1.html) | 板型说明、接口和上板流程 |
| [SDK 指南](sdk/guide/board-configuration.html) | 工程配置、代码结构、命令、示例、分区和镜像 |
| [API 文档](sdk/api/gpio/api-overview.html) | 各外设的 API 概览、HAL、LL 和中间件接口 |
| [官方组件](sdk/components/hmi/index.html) | 常用中间件和组件使用说明 |
| [用户指南](user-guide/overview/introduction.html) | 芯片功能、工作流程和寄存器说明 |
| [数据手册](datasheet/overview/introduction.html) | 特性、封装、引脚和电气参数 |
| [性能数据](performance/benchmark/coremark.html) | 核心、存储、接口和多媒体性能参考 |

## 查找内容

打开 `docs/index.html` 后，左侧目录按主题展开；顶部搜索框只搜索当前 G32S10X 文档。
正文右侧的“本页目录”可直接跳到当前页面的章节，适合查阅寄存器或接口参数。

API 正文中的 `code/...`、`tools/...` 路径可以直接打开对应的 SDK 源码。图片、样式和
字体都随文档一起提供，不连接外网也可以完整查看。
