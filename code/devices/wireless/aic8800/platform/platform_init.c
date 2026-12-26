/*
 * Copyright (C) 2018-2024 AICSemi Ltd.
 *
 * All Rights Reserved
 */

#include "plat_port.h"

/**
 * @brief 平台初始化函数
 *
 * 在extern链接方式下，所有平台函数由链接器直接解析绑定，
 * 无需显式注册，这里完成平台资源初始化。
 *
 * @note 该函数在WiFi驱动演示测试入口 aic_wifi_demo_test() 中最先被调用
 */
void aic_platform_init(void)
{
    aicwf_platform_pwr_wifi_pin_init();
}
