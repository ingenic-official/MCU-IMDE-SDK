/*
 * Copyright C 2024 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http: *www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "c_mmi.h"
#include "hal_recorder.h"

#include <stdlib.h>
#include <dfs.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include <dfs_posix.h>
#include <math.h>
#include <stdbool.h>
#include "im_log.h"
#include "hal_util_task.h"

#define PCM_STORAGE_ENABLE 0

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define RECORDER_TASK_PRIORITY      (C_UTIL_TASK_PRIO_BASE + 2)
#define RECORDER_STACK_SIZE         (4 * 1024)


typedef struct _hal_recorder_info_t {
    uint8_t *frame;

    uint8_t task_running;
    util_task_t *task;

    uint8_t work;
} recorder_info_t;

static recorder_info_t _hal_recorder_info = { 0 };

static int32_t _recorder_deinit(void)
{
    _hal_recorder_info.work = 0;
    _hal_recorder_info.task_running = 0;

    return UTIL_SUCCESS;
}

int32_t hal_recorder_deinit(void)
{
    _hal_recorder_info.task_running = 0;

    return UTIL_SUCCESS;
}

#define PCM_FILE_PATH "/data/audio_valid_120s_20250101000116.pcm"  // PCM文件路径

static void _recorder_task_entry(void * _recorder_task_entry)
{
    //sleep(10);
    FILE *pcm_file = NULL;
    char *audio_buf = NULL;
    size_t read_len = 0;  // 实际读取的字节数
    int play_ret = 0;     // 播放接口的返回值
    int count = 0;

    UTIL_LOG_E("_recorder_task_entry \n");

    // 分配缓冲区内存
    unsigned int pack_size = 640;
    audio_buf = (char *)malloc(pack_size);
    if (audio_buf == NULL) {
        UTIL_LOG_E("Malloc failed(buff size: %d byte)\n", pack_size);
        return;
    }

    // 以“只读+二进制模式”打开PCM文件（PCM是原始二进制数据，必须用"rb"模式）
    pcm_file = fopen(PCM_FILE_PATH, "rb");
    if (pcm_file == NULL) {
        UTIL_LOG_E("Cannot open PCM file(path:%s)\n", PCM_FILE_PATH);
        free(audio_buf);
        return;
    }
    UTIL_LOG_I("Open PCM file succes: %s\n", PCM_FILE_PATH);
    UTIL_LOG_I("Start play(buff size: %d byte)...\n", pack_size);
    
    //c_mmi_speech_start();

    while (_hal_recorder_info.task_running) {
        if (_hal_recorder_info.work) {
            int err;
            size_t size;

            memset(audio_buf, 0, pack_size);
            read_len = fread(audio_buf, 1, pack_size, pcm_file);
            if (read_len == 0) {
                // 检查是否读取到文件末尾
                if (feof(pcm_file)) {
                    UTIL_LOG_I("Read PCM file over (play over)\n");
                    if (fseek(pcm_file, 0L, SEEK_SET) != 0) {
                        UTIL_LOG_E("fseek failed");
                        fclose(pcm_file);
                        return;
                    }
                } else {
                    UTIL_LOG_E("Read PCM file failed\n");
                }
                //break;
            }
            else
            {
                c_mmi_put_recorder_data(audio_buf, read_len);
            }
            os_msleep(20);
        }
        count++;

        if(count % 400 == 0)
            UTIL_LOG_I("_recorder_task_entry work:%d", _hal_recorder_info.work);

        util_msleep(5);
    }

    _recorder_deinit();

    util_task_t *del_task = _hal_recorder_info.task;
    _hal_recorder_info.task = NULL;
    if(audio_buf) {
        free(audio_buf);
        audio_buf = NULL;
    }
    UTIL_LOG_I("_recorder_task_entry out");
    util_task_delete(del_task);
}

uint32_t hal_put_recorder_data(uint8_t *data, uint32_t size)
{
    if (_hal_recorder_info.work) {
        c_mmi_put_recorder_data(data, size);
    }
    else
    {
        //printf("hal_put_recorder_data work:%d \n", _hal_recorder_info.work);
    }
}


int32_t hal_recorder_init(void)
{
    UTIL_LOG_I("hal_recorder_init \n");
    _hal_recorder_info.work = 0;
    _hal_recorder_info.task_running = 1;
    #if 0
    if (_hal_recorder_info.task == NULL) {
        
        UTIL_LOG_I("hal_recorder_init 111 \n");
        _hal_recorder_info.task = util_task_create("hal_recorder", RECORDER_TASK_PRIORITY, RECORDER_STACK_SIZE, _recorder_task_entry, NULL);
        if (_hal_recorder_info.task == NULL) {
            UTIL_LOG_E("create recorder task err");
            _recorder_deinit();
            return UTIL_ERR_INIT_FAIL;
        }
    }
    UTIL_LOG_D("task %p", _hal_recorder_info.task);
    #endif

    return UTIL_SUCCESS;
}

int32_t hal_recorder_start(void)
{
    _hal_recorder_info.work = 1;
    UTIL_LOG_I("hal_recorder_start \n");

    return UTIL_SUCCESS;
}

int32_t hal_recorder_stop(void)
{
    _hal_recorder_info.work = 0;

    return UTIL_SUCCESS;
}

#if 0
extern int hal_get_player_status();

bool hal_get_recorder_status()
{
    if(hal_get_player_status())
    {
        return true;
    }

    return false;
}
#endif

