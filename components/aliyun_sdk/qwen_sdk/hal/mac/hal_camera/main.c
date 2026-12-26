#include "photo.h"
#include <stdio.h>
#include <stdlib.h> // 用于 free()
#include <string.h> // 用于 strlen()
#include <unistd.h> // 用于 sleep()

int main(void)
{
    printf("正在打开摄像头...\n");
    int rc = open_camera();
    if (rc != 0) {
        fprintf(stderr, "open_camera 失败, 错误码 %d\n", rc);
        return rc;
    }
    printf("摄像头已打开。将在 3 秒后拍照...\n");

    // 模拟等待
    sleep(3);

    char *base64_image = NULL;
    size_t max_size_kb = 180; // 设置最大图像大小为 180 KB

    printf("正在拍照并获取 Base64 字符串 (最大 " PRI_SIZET " KB)...\n", max_size_kb);
    rc = take_photo(&base64_image, max_size_kb);

    if (rc != 0) {
        fprintf(stderr, "take_photo 失败, 错误码 %d\n", rc);
    } else {
        if (base64_image != NULL) {
            printf("照片已成功获取！\n");
            printf("Base64 字符串长度: " PRI_SIZET "\n", strlen(base64_image));
            
            // --- 新增代码：将字符串保存到文件 ---
            const char* output_filename = "photo_base64.txt";
            FILE *output_file = fopen(output_filename, "w"); // 使用 fopen 打开文件用于写入 <sub index="1" url="https://docs.pingcode.com/baike/1301699" title="c语言如何设置摄像头| PingCode智库" snippet="获取设备列表后，需要打开指定的摄像头设备。可以通过open函数打开设备，并通过文件描述符对设备进行操作。int open_camera(const char *device) {int fd = open(device, O_RDWR);if (fd == -1) {    perror(&quot;Opening video device&quot;);    return -1;}return fd;}"></sub>。
            if (output_file == NULL) {
                perror("无法打开文件进行写入");
            } else {
                fprintf(output_file, "%s", base64_image); // 将字符串写入文件。
                fclose(output_file); // 关闭文件。
                printf("Base64 字符串已成功保存到 %s\n", output_filename);
            }
            // ------------------------------------

            // 调用者必须负责释放 take_photo 分配的内存
            free(base64_image);
        } else {
            fprintf(stderr, "take_photo 返回成功，但未能获取图像数据。\n");
            rc = -1; // 标记为失败
        }
    }

    printf("正在关闭摄像头...\n");
    close_camera();
    printf("摄像头已关闭。\n");

    return rc;
}
