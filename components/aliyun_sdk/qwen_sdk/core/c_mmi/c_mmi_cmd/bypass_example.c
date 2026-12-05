/**
 * @file bypass_example.c
 * @brief Bypass 模式使用示例
 * 
 * 此文件展示了如何使用 c_mmi_cmd 的 bypass 功能
 * Bypass 模式会在指令未命中时触发兜底处理逻辑
 */

#include "c_mmi_cmd.h"
#include <stdio.h>

/**
 * @brief 自定义 bypass 处理函数
 * 
 * @param cmd 指令名称
 *              - 多模态链路："domain/cmd_name" 格式，如 "music/play_music"
 *              - 语音应用链路：纯 cmd 名，如 "PLAY_music"
 * @param param 原始参数字符串（JSON 格式）
 * @return int32_t 处理结果
 */
static int32_t my_bypass_handler(const char *cmd, const char *param)
{
    printf("=== Bypass Mode Triggered ===\n");
    printf("CMD: %s\n", cmd);
    printf("PARAM: %s\n", param);
    printf("==============================\n");
    
    // 示例 1: 处理自定义指令
    if (strcmp(cmd, "my_custom_action") == 0) {
        printf("Handling custom action...\n");
        // 执行自定义动作
        return UTIL_SUCCESS;
    }
    
    // 示例 2: 转发 IoT 指令
    if (strncmp(cmd, "iot/", 4) == 0) {
        printf("Forward to IoT platform: %s\n", cmd);
        // forward_to_iot_platform(cmd, param);
        return UTIL_SUCCESS;
    }
    
    // 示例 3: 记录日志
    printf("Unknown command logged for analysis\n");
    return UTIL_SUCCESS;
}

/**
 * @brief 初始化 bypass 模式
 */
void app_bypass_init(void)
{
    int32_t ret;
    
    // 注册标准指令处理器
    ret = c_mmi_cmd_music_register(music_callback);
    if (ret) {
        printf("Music module registered\n");
    }
    
    ret = c_mmi_cmd_volume_register(volume_callback);
    if (ret) {
        printf("Volume module registered\n");
    }
    
    // 注册 bypass 处理器（兜底机制）
    ret = c_mmi_cmd_bypass_register(my_bypass_handler);
    if (ret == UTIL_SUCCESS) {
        printf("Bypass handler registered successfully\n");
        printf("Unrecognized commands will be handled by bypass\n");
    } else {
        printf("Failed to register bypass handler\n");
    }
}

/**
 * @brief 动态切换 bypass 模式
 * @param enable true-启用 bypass, false-禁用 bypass
 */
void app_bypass_control(bool enable)
{
    if (enable) {
        printf("Bypass mode enabled\n");
        // bypass 已注册，无需重复注册
        // 如果需要临时禁用，可以注销后再重新注册
    } else {
        printf("Bypass mode disabled\n");
        c_mmi_cmd_bypass_unregister();
    }
}

/**
 * @brief 清理 bypass 资源
 */
void app_bypass_cleanup(void)
{
    c_mmi_cmd_bypass_unregister();
    printf("Bypass handler unregistered\n");
}

/**
 * @brief 运行时行为说明
 * 
 * 场景 1: 标准指令处理
 * - 用户说："播放音乐"
 * - 匹配到：music/play_music
 * - 执行：标准业务逻辑（music_callback）
 * - bypass 不会触发
 * 
 * 场景 2: 未识别指令 - 触发 bypass
 * - 用户说："打开空调"
 * - 未匹配任何标准指令
 * - 触发：bypass_handler("gen/open_air_conditioner", "{...}")
 * - 由自定义处理器处理
 * 
 * 场景 3: 自定义指令 - 触发 bypass
 * - 用户说："执行我的特殊动作"
 * - 未匹配任何标准指令
 * - 触发：bypass_handler("my_custom_action", "{...}")
 * - 在 my_bypass_handler 中判断并处理
 * 
 * 场景 4: IoT 指令 - 触发 bypass
 * - 用户说："关闭客厅的灯"
 * - 未匹配任何标准指令
 * - 触发：bypass_handler("iot/close_light", "{...}")
 * - 转发到 IoT 平台处理
 */
