/**
 * @file sensor_gc0328.h
 * @brief GC0328 DVP sensor public interface.
 */
#ifndef SENSOR_GC0328_H
#define SENSOR_GC0328_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 获取 GC0328 DVP sensor 的 ops 表。
 *
 * 把驱动内部的 ops 表复制到 @p ops_out，并填入 user_ctx。函数只做结构体
 * 拷贝，不访问硬件、不加锁，可在任意上下文调用，但必须在 camera 设备
 * 注册/初始化之前调用。
 *
 * @param[out] ops_out 输出参数，接收 ops 表副本。不可为 NULL——为 NULL 时
 *                     直接返回，不写入任何内容。
 *
 * @note user_ctx 由驱动内部填好，指向驱动自己的静态单例，调用方不要覆盖。
 *       该实例是单例，因此同一固件内只支持一路 GC0328。
 */
void gc0328_dvp_get_sensor_ops(camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_GC0328_H */
