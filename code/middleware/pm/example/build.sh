#!/usr/bin/env bash
#
# G32S10 PM middleware example 构建脚本。
#
# 两种路线：
#   两段式（默认）：V0 裸机单独编，V1 内嵌第 1 段的 V0 镜像；
#   单配置（--single）：使用 pm_example_defconfig 一次编 V0+V1。
#
# 两段式流程：
#   第 1 段：只编 V0，关闭 OS 调度器（Baremetal），整份镜像跑在片内 64KB
#           LP SRAM（G32S10_V0_RUN_IN_SRAM_ONLY），把 g32s10_v0.bin 存到
#           firmware/ 下（该目录是生成物，已由 .gitignore 忽略）；
#   第 2 段：只编 V1，把第 1 段那份 bin 嵌进 V1 固件。
#
# 一份 .config 没法同时表达“V0 只编裸机”和“V1 只编自身”，所以两段式
# 必须分两次 configure/build；中间用 firmware/ 传递（第 2 段的 fullclean
# 会把第 1 段的 build/artifacts 清掉，所以 V0 镜像必须先复制出去）。
#
# 用法：./code/middleware/pm/example/build.sh [--mode <模式>]
#       [--single|--two-stage] [--output-dir <目录>]
#
#   --mode  PM_EXAMPLE_MODE，默认 light_pd_v1；可选
#           idle / light_nor_v1 / light_nor_v0 / light_pd_v1 / light_pd_v0 /
#           retention / deep_sleep / hibernate。
#   --single     使用 pm_example_defconfig 一次编 V0+V1（V0/V1 均走 baremetal）；
#   --two-stage  使用 pm_example_slt_v0_defconfig / pm_example_slt_v1_defconfig
#                分两次编译（默认）。
#   --output-dir 可选；构建完成后把 artifacts 复制到指定目录。默认不复制。
#   板子：INGENIC G32S107_SK_FULL_V1.0（20260907），调试口 UART0 115200，
#         BOOT_SEL1=0 从 SPI-NOR 启动，产物 build/artifacts/spl_with_zero.bin。
#
# V0 侧通过 im_log / console 打印（main/v0_main.c），端口由
# CONFIG_DRIVER_CONSOLE_UART0/1 选择，所以 [V0] 的计数/enter/exit 和 V1 的
# 日志从同一个串口出来：
#     idle        -> V0 只打计数（每秒一行），完全不碰 PM；
#     light_pd_v1 -> V1 发起 LIGHT-PD，V0 做唤醒伴随并打印；
#     light_*_v0  -> V0 自己发起，打印 enter/exit 与计数。
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# 本脚本在 code/middleware/pm/example/ 下：example -> pm -> middleware -> code -> SDK 根
sdk_root="$(cd "$script_dir/../../../.." && pwd)"
app_dir="code/middleware/pm/example"
imde="$sdk_root/tools/imde/bin/imde"
firmware_dir="$script_dir/firmware"

V0_DEFCONFIG="$app_dir/pm_example_slt_v0_defconfig"
V1_DEFCONFIG="$app_dir/pm_example_slt_v1_defconfig"
SINGLE_DEFCONFIG="$app_dir/pm_example_defconfig"
v0_bin="$firmware_dir/g32s10_v0_pm_slt.bin"
final_artifact="spl_with_zero.bin"

mode=light_pd_v1
single_config=0
output_dir=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --mode)
            if [ "$#" -lt 2 ] || [ -z "$2" ]; then
                echo "--mode 需要一个模式参数" >&2
                exit 2
            fi
            mode="$2"
            shift 2
            continue ;;
        --output-dir)
            if [ "$#" -lt 2 ] || [ -z "$2" ]; then
                echo "--output-dir 需要一个目录参数" >&2
                exit 2
            fi
            output_dir="$2"
            shift 2
            continue ;;
        --single)
            single_config=1
            shift
            continue ;;
        --two-stage)
            single_config=0
            shift
            continue ;;
        -h|--help)
            sed -n '3,37p' "${BASH_SOURCE[0]}"
            exit 0 ;;
        *)
            echo "用法: $(basename "$0") [--mode <模式>] [--single|--two-stage] [--output-dir <目录>]" >&2
            exit 2 ;;
    esac
done

case "$mode" in
    idle|light_nor_v1|light_nor_v0|light_pd_v1|light_pd_v0|retention|deep_sleep|hibernate) ;;
    *)
        echo "未知模式: $mode" >&2
        echo "选用 idle|light_nor_v1|light_nor_v0|light_pd_v1|light_pd_v0|retention|deep_sleep|hibernate" >&2
        exit 2 ;;
esac

if [ "$single_config" -eq 1 ]; then
    V0_DEFCONFIG=""
    V1_DEFCONFIG="$SINGLE_DEFCONFIG"
fi

cd "$sdk_root"

build_defconfig() {
    local defconfig="$1"

    "$imde" use-defconfig "$defconfig"
    "$imde" fullclean -y
    "$imde" -D SDK_APP_DIR="$app_dir" -D PM_EXAMPLE_MODE="$mode" configure --fresh
    "$imde" build
}

publish_artifacts() {
    if [ -n "$output_dir" ]; then
        mkdir -p "$output_dir"
        cp build/artifacts/* "$output_dir"/
    fi
}

if [ -n "$V0_DEFCONFIG" ]; then
    echo "1/2] 裸机 V0（BUILD_CORE_V0 only, OS scheduler off -> Baremetal, 整份 SRAM, mode=$mode）"
    echo "     $V0_DEFCONFIG"
    build_defconfig "$V0_DEFCONFIG"

    mkdir -p "$firmware_dir"
    cp build/artifacts/g32s10_v0.bin "$v0_bin"
    echo "     V0 -> $v0_bin ($(stat -c %s "$v0_bin") 字节)"
    publish_artifacts

    echo "2/2] V1（内嵌上面的 V0，不再编译 V0）"
    echo "     $V1_DEFCONFIG"
    build_defconfig "$V1_DEFCONFIG"
else
    echo "1/1] 单配置 V0+V1（core_v1_v0, mode=$mode）"
    echo "     $V1_DEFCONFIG"
    build_defconfig "$V1_DEFCONFIG"
fi

firmware="$sdk_root/build/artifacts/$final_artifact"
echo "最后一版固件: $firmware"
echo "              $(stat -c %s "$firmware") 字节, $(stat -c %y "$firmware" | cut -c1-19)   <= 烧这一份"

publish_artifacts
