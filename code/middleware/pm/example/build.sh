#!/usr/bin/env bash
#
# AON 低功耗循环测试：两段式构建。
#
#   第 1 段：只编 V0（裸机，整份镜像跑在片内 SRAM），产出
#           firmware/g32s10_v0_aon_cycle.bin；
#   第 2 段：只编 V1，把第 1 段那份 bin 嵌进 V1 固件，产物
#           build/artifacts/spl_with_zero.bin。
#
# 一份 .config 没法同时表达"V0 只编裸机"和"V1 只编自身"，所以必须分两次
# configure/build；中间用 firmware/ 传递（第 2 段的 fullclean 会清掉第 1 段
# 的 build/artifacts，所以 V0 镜像必须先复制出去）。
#
# 用法：./code/middleware/pm/example/build.sh
#
# 测试行为统一由 aon_cycle_config.h 配置，不提供命令行覆盖。
#
# 目标：G32S107 SK full；不启用 BSP，调试口由 PM example 的最小配置提供。
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
sdk_root="$(cd "$script_dir/../../../.." && pwd)"
app_dir="code/middleware/pm/example"
imde="$sdk_root/tools/imde/bin/imde"
firmware_dir="$script_dir/firmware"

v0_defconfig="$app_dir/v0/g32s10_v0_aon_cycle_defconfig"
v1_defconfig="$app_dir/v1/g32s10_v1_aon_cycle_defconfig"
v0_bin="$firmware_dir/g32s10_v0_aon_cycle.bin"
final_artifact="spl_with_zero.bin"
# 不启用 BSP 时，BSP Kconfig 中的 SPL 打包选项不会生效；由本脚本显式打包。
spl_bin="code/soc/g32s10/spl/g32s10-spl-sfcnand-efuse-792-uart0.bin"
# spl_bin="test/spl/g32s10x/normal/g32s107ezqc-spl-sfcnand-800-250-uart0.bin"
# 留空时不向外部目录复制；需要发布产物时在这里填写目标目录。e.g., /mnt/e/output/share/artifacts/
output_dir=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        -h|--help)
            sed -n '3,16p' "${BASH_SOURCE[0]}"
            exit 0 ;;
        *)
            echo "用法: $(basename "$0")" >&2
            exit 2 ;;
    esac
done

cd "$sdk_root"

if [ ! -s "$spl_bin" ]; then
    echo "SPL 文件不存在或为空: $spl_bin" >&2
    exit 1
fi

echo "1/2] 裸机 V0（BUILD_CORE_V0 only, 整份 SRAM）"
echo "     $v0_defconfig"
"$imde" use-defconfig "$v0_defconfig"
"$imde" fullclean -y
"$imde" -D SDK_APP_DIR="$app_dir" configure --fresh
"$imde" build

mkdir -p "$firmware_dir"
cp build/artifacts/g32s10_v0.bin "$v0_bin"
echo "     V0 -> $v0_bin ($(stat -c %s "$v0_bin") 字节)"

publish_artifacts() {
    if [ -n "$output_dir" ]; then
        mkdir -p "$output_dir"
        cp build/artifacts/* "$output_dir"/
    fi
}

publish_artifacts

echo "2/2] V1（内嵌上面的 V0，不再编译 V0）"
echo "     $v1_defconfig"
"$imde" use-defconfig "$v1_defconfig"
"$imde" fullclean -y
"$imde" -D SDK_APP_DIR="$app_dir" configure --fresh
"$imde" build

firmware="$sdk_root/build/artifacts/$final_artifact"
python3 "$sdk_root/tools/imde/pack/pack_firmware.py" \
    --sdk-root "$sdk_root" \
    --spl "$spl_bin" \
    --payload "$sdk_root/build/artifacts/g32s10_v1.bin" \
    --output "$firmware"
echo "最后一版固件: $firmware"
echo "              $(stat -c %s "$firmware") 字节, $(stat -c %y "$firmware" | cut -c1-19)   <= 烧这一份"

publish_artifacts
