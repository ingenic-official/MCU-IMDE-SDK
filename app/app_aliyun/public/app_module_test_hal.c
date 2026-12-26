/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http://www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/**
 * @file app_module_test_hal.c
 * @brief Diagnostic checks for the SDK hardware abstraction layer.
 */

#include "c_utils.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define STORAGE_TEST_SIZE   (512)
#define STORAGE_TEST_OFFSET (256)

/**
 * @brief Run the SDK memory, clock, storage, random-number, and mutex checks.
 * @return UTIL_SUCCESS when the checks complete, or a utility error code on failure.
 * @note Some checks report failures only in the log. The storage check can rebuild
 *       its test data when the expected pattern is missing.
 */
int32_t qwen_sdk_test(void)
{
    UTIL_LOG_I("********************* Hal Test Start *********************");

    uint8_t *p;
    p = util_malloc(4);
    UTIL_NULL_CHECK(p, UTIL_ERR_NO_MEMORY);
    util_free(p);
    p = util_malloc(32);
    UTIL_NULL_CHECK(p, UTIL_ERR_NO_MEMORY);
    util_free(p);
    p = util_malloc(256);
    UTIL_NULL_CHECK(p, UTIL_ERR_NO_MEMORY);
    util_free(p);
    p = util_malloc(1024);
    UTIL_NULL_CHECK(p, UTIL_ERR_NO_MEMORY);
    util_free(p);
    UTIL_LOG_I("********************* memory test done *******************");

    int64_t time1;
    int64_t time2;
    time1 = util_now_ms();
    util_msleep(1);
    time2 = util_now_ms();
    if (time1 == 0 || time2 == 0 || time1 == time2) {
        UTIL_LOG_E("time test fail %" PRId64 "/%" PRId64, time1, time2);
    }
    if (util_timestamp_inited() == 0) {
        UTIL_LOG_E("time init fail");
        return UTIL_ERR_FAIL;
    }
    time1 = util_get_timestamp();
    /* Reject a clock value earlier than 2025-1-1 00:00:00 (UTC+08:00). */
    if (time1 < 1735660800000) {
        UTIL_LOG_E("time test fail, time is %" PRId64, time1);
        return UTIL_ERR_FAIL;
    }
    UTIL_LOG_I("time is %" PRId64, time1);
    UTIL_LOG_I("********************* time test done *********************");

    uint8_t *data;
    uint32_t i;
    data = util_malloc(STORAGE_TEST_SIZE);
    UTIL_NULL_CHECK(data, UTIL_ERR_NO_MEMORY);
    util_storage_load(data, STORAGE_TEST_SIZE);
    for (i = STORAGE_TEST_OFFSET; i < STORAGE_TEST_SIZE; i++) {
        if (data[i] != 0xA5) {
            UTIL_LOG_E("data[%d] is %02x", i, data[i]);
            util_storage_erase();
            memset(data + STORAGE_TEST_OFFSET, 0xA5, STORAGE_TEST_SIZE - STORAGE_TEST_OFFSET);
            util_storage_storage(data, STORAGE_TEST_SIZE);
            UTIL_LOG_E("storage read fail");
            UTIL_LOG_E("reboot device manually!!!");
            return UTIL_ERR_FAIL;
        }
    }
    util_free(data);
    UTIL_LOG_I("********************* storage test done ******************");

    if (util_random_init((uint32_t)util_now_ms())) {
        UTIL_LOG_E("random init fail");
    }
    uint32_t rand1 = 0;
    uint32_t rand2 = 0;
    rand1 = util_random();
    rand2 = util_random();
    if (rand1 == rand2) {
        UTIL_LOG_E("random test fail, the same seed get the same random number");
    }
    rand1 = 0;
    rand2 = 0;
    if (util_random_init(0x12345678)) {
        UTIL_LOG_E("rand1 seed random init fail");
    }
    rand1 = util_random();
    if (util_random_init(0x12345678)) {
        UTIL_LOG_E("rand2 seed random init fail");
    }
    rand2 = util_random();
    if (rand1 != rand2) {
        UTIL_LOG_E("random test fail, random function works wrong, expect the same number");
    }
    UTIL_LOG_I("********************* random test done *******************");

    util_mutex_t* mutex = NULL;
    mutex = util_mutex_create();
    if (mutex == NULL) {
        UTIL_LOG_E("mutex create fail");
    }
    util_mutex_lock(mutex, 100);
    int64_t ret = util_now_ms();
    if (!util_mutex_lock(mutex, 100)) {
        UTIL_LOG_E("mutex lock work wrong, expect error");
    }
    ret = util_now_ms() - ret;
    if (ret < 100) {
        UTIL_LOG_E("mutex lock work wrong, expect timeout, but timeout is less than 100ms, timeout=%" PRId64, ret);
    }
    util_mutex_unlock(mutex);
    util_mutex_delete(mutex);
    UTIL_LOG_I("********************* mutex test done ********************");


    UTIL_LOG_I("********************* Hal Test End ***********************");
    return UTIL_SUCCESS;
}