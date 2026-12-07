#include "../../im_shell_internal.h"

#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <dfs_posix.h>

#include "hal_hash.h"
#include "im_hash.h"
#include "im_irq.h"

#define IM_SHELL_HASH_FILE_BUFFER_SIZE  1024U
#define IM_SHELL_HASH_DIGEST_SIZE       HAL_HASH_SHA512_DIGEST_SIZE

typedef struct {
    const char *name;
    hal_hash_alg_t alg;
    uint32_t digest_size;
} im_shell_hash_algorithm_t;

static const im_shell_hash_algorithm_t s_hash_algorithms[] = {
    { "md5", HAL_HASH_ALG_MD5, HAL_HASH_MD5_DIGEST_SIZE },
    { "sha1", HAL_HASH_ALG_SHA1, HAL_HASH_SHA1_DIGEST_SIZE },
    { "sha224", HAL_HASH_ALG_SHA224, HAL_HASH_SHA224_DIGEST_SIZE },
    { "sha256", HAL_HASH_ALG_SHA256, HAL_HASH_SHA256_DIGEST_SIZE },
    { "sha384", HAL_HASH_ALG_SHA384, HAL_HASH_SHA384_DIGEST_SIZE },
    { "sha512", HAL_HASH_ALG_SHA512, HAL_HASH_SHA512_DIGEST_SIZE },
};

static im_hash_t s_hash_device;
static uint8_t s_hash_dma_buffer[IM_HASH_MAX_BLOCK_BYTES * 2U]
    __attribute__((aligned(IM_HASH_DMA_BUFFER_ALIGN_BYTES)));
static uint8_t s_hash_file_buffer[IM_SHELL_HASH_FILE_BUFFER_SIZE];
static uint8_t s_hash_digest[IM_SHELL_HASH_DIGEST_SIZE];

static void im_shell_hash_usage(void)
{
    im_shell_printf("usage: hash <md5|sha1|sha224|sha256|sha384|sha512> <file>\r\n");
}

static bool im_shell_hash_algorithm_get(const char *name,
                                        hal_hash_alg_t *alg,
                                        uint32_t *digest_size)
{
    size_t index;

    if ((name == NULL) || (alg == NULL) || (digest_size == NULL)) {
        return false;
    }

    for (index = 0U; index < (sizeof(s_hash_algorithms) /
                              sizeof(s_hash_algorithms[0])); index++) {
        if (strcmp(name, s_hash_algorithms[index].name) == 0) {
            *alg = s_hash_algorithms[index].alg;
            *digest_size = s_hash_algorithms[index].digest_size;
            return true;
        }
    }

    return false;
}

static void im_shell_hash_print_digest(const uint8_t *digest, uint32_t size)
{
    uint32_t index;

    for (index = 0U; index < size; index++) {
        im_shell_printf("%02x", (unsigned int)digest[index]);
    }
    im_shell_printf("\r\n");
}

static int im_shell_hash_handler(int argc, char *argv[], void *user_ctx)
{
    im_hash_config_t config;
    hal_hash_alg_t alg;
    uint32_t digest_size;
    int file_fd;
    int read_size;
    int ret;
    error_code_t status;
    bool hash_initialized;

    (void)user_ctx;
    hash_initialized = false;
    file_fd = -1;

    if ((argc == 2) && ((strcmp(argv[1], "--help") == 0) ||
                        (strcmp(argv[1], "-h") == 0))) {
        im_shell_hash_usage();
        return 0;
    }

    if ((argc != 3) ||
        !im_shell_hash_algorithm_get(argv[1], &alg, &digest_size)) {
        im_shell_hash_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    file_fd = open(argv[2], O_RDONLY);
    if (file_fd < 0) {
        im_shell_printf("hash: open %s failed\r\n", argv[2]);
        return -(int)IM_ERR_IO;
    }

    im_hash_config_struct_init(&config);
    config.hal_config.instance = HASH;
    config.hal_config.alg = alg;
    config.hal_config.mode = HAL_HASH_MODE_DMA;
    /* im_hash_update() splits larger file chunks into DMA-sized segments. */
    config.dma_buffer = s_hash_dma_buffer;
    config.dma_buffer_size = sizeof(s_hash_dma_buffer);
    config.irq_id = (uint32_t)IRQ_HASH;

    status = im_hash_init(&s_hash_device, &config);
    if (status != IM_OK) {
        im_shell_printf("hash: init failed status=%d\r\n", (int)status);
        ret = -(int)status;
        goto cleanup;
    }
    hash_initialized = true;

    status = im_hash_begin(&s_hash_device);
    if (status != IM_OK) {
        im_shell_printf("hash: begin failed status=%d\r\n", (int)status);
        ret = -(int)status;
        goto cleanup;
    }
    for (;;) {
        read_size = read(file_fd, s_hash_file_buffer,
                          sizeof(s_hash_file_buffer));
        if (read_size < 0) {
            im_shell_printf("hash: read %s failed\r\n", argv[2]);
            ret = -(int)IM_ERR_IO;
            goto cleanup;
        }
        if (read_size == 0) {
            break;
        }

        status = im_hash_update(&s_hash_device, s_hash_file_buffer,
                                (size_t)read_size);
        if (status != IM_OK) {
            im_shell_printf("hash: update failed status=%d\r\n", (int)status);
            ret = -(int)status;
            goto cleanup;
        }
    }

    status = im_hash_final(&s_hash_device, s_hash_digest, digest_size);
    if (status != IM_OK) {
        im_shell_printf("hash: final failed status=%d\r\n", (int)status);
        ret = -(int)status;
        goto cleanup;
    }

    im_shell_hash_print_digest(s_hash_digest, digest_size);
    ret = 0;

cleanup:
    if (hash_initialized) {
        error_code_t deinit_status = im_hash_deinit(&s_hash_device);

        if ((ret == 0) && (deinit_status != IM_OK)) {
            im_shell_printf("hash: deinit failed status=%d\r\n",
                            (int)deinit_status);
            ret = -(int)deinit_status;
        }
    }
    if (file_fd >= 0) {
        if (close(file_fd) < 0) {
            im_shell_printf("hash: close %s failed\r\n", argv[2]);
            if (ret == 0) {
                ret = -(int)IM_ERR_IO;
            }
        }
    }
    return ret;
}

static const im_shell_command_t s_hash_command = {
    .name = "hash",
    .usage = "hash <algorithm> <file>",
    .help = "calculate a file HASH digest",
    .handler = im_shell_hash_handler,
    .user_ctx = NULL,
};

/**
 * @brief Register the hash shell command.
 * @return IM_OK on success, otherwise an error code from the shell command
 *         registration layer.
 */
error_code_t im_shell_cmd_hash_register(void)
{
    return im_shell_register_command(&s_hash_command);
}
