#ifndef PHOTO_H
#define PHOTO_H

#include <stddef.h> // For size_t

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 打开摄像头并准备拍照。
 * @return 成功返回 0，失败返回负数。
 */
int open_camera(void);

/**
 * @brief 关闭摄像头并释放相关资源。
 * @return 总是返回 0。
 */
int close_camera(void);

/**
 * @brief 拍摄一张照片，并返回其 Base64 编码的字符串。
 *
 * @note 调用此函数前必须先成功调用 open_camera()。
 * @param buffer
 * @param buffer_size
 * @return 成功返回 0，如果无法生成符合大小的图像或发生其他错误则返回负数。
 */
// int take_photo(char **base64_output, size_t max_kb);
int take_photo(char *buffer, unsigned int *buffer_size);

#ifdef __cplusplus
}
#endif

#endif /* PHOTO_H */
