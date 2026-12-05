/**
 * @file im_shell_cmd_efuse.c
 * @brief `efuse_tool` shell command over the EFUSE middleware (im_efuse.h).
 *
 * This layer owns everything the middleware does not: argv parsing, the VDDQ
 * pin (PAxx token -> GPIO request/init/release, needed by write/scboot only;
 * dump and read run without any GPIO), the file-or-bytes input form under
 * CONFIG_DFS, and the secure subsystem helper's hex dump rendering.
 *
 *   efuse_tool dump
 *   efuse_tool <gpio> <e:3|65537> <key>...
 *   efuse_tool r <offset> <size>
 *   efuse_tool <gpio> w <offset> <byte>... | <file>
 *   efuse_tool <gpio> provision <write|key|enable|dec-enable>
 */
#include "../../im_shell_internal.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(CONFIG_DFS)
#include <fcntl.h>

#include "dfs_posix.h"
#endif

#include "hal_efuse.h"
#include "hal_gpio.h"
#include "im_efuse.h"
#include "im_time.h"

#if defined(CONFIG_SECURE_IMAGE) || defined(CONFIG_EFUSE_PROVISION)
#define IM_SHELL_EFUSE_PROVISION_ENABLED 1

#include "im_provision_data.h"

#include "im_sfc_device.h"
#include "im_sfc_nand.h"
#endif

#define IM_SHELL_EFUSE_GPIO_PORTS  4U

/* scboot parameters of the secure subsystem helper's mode 1: the accepted RSA
 * exponents and the PROT[0] enable bits. The flow itself is built here on top
 * of the middleware's plain writes. */
#define IM_SHELL_EFUSE_RSA_E3         3U
#define IM_SHELL_EFUSE_RSA_E65537     65537U
#define IM_SHELL_EFUSE_PROT_SC_EN       (1U << 0)
#define IM_SHELL_EFUSE_PROT_PROT_SCBOOT (1U << 1)
#define IM_SHELL_EFUSE_PROT_SC_RSA_E3   (1U << 2)
/* PROT bit3: the BootROM AES-decrypts the SPL body after verifying it. It does
 * not look at the SPL head AES fields, so the image on flash must already be
 * the encrypted build when this bit is set. */
#define IM_SHELL_EFUSE_PROT_SC_DEC_EN   (1U << 3)

static gpio_regs_t *const
    s_im_shell_efuse_ports[IM_SHELL_EFUSE_GPIO_PORTS] = {
        GPIOA,
        GPIOB,
        GPIOC,
        GPIOD,
    };

typedef struct {
    hal_efuse_gpio_t vddq;
    im_efuse_handle_t efuse;
    bool pin_held;
} im_shell_efuse_session_t;

/* The shell command layer reports middleware errors as a negative return,
 * which is what im_shell_cmd.c expects. */
static int im_shell_efuse_status(error_code_t ret)
{
    return (ret == IM_OK) ? 0 : -(int)ret;
}

static void im_shell_efuse_usage(void)
{
    im_shell_printf("usage: efuse_tool dump\r\n");
    im_shell_printf("       efuse_tool r <offset> <size>\r\n");
    im_shell_printf("       efuse_tool <gpio> <e:3|65537> <key>...\r\n");
    im_shell_printf("       efuse_tool <gpio> w <offset> <byte>... | <file>\r\n");
#if defined(IM_SHELL_EFUSE_PROVISION_ENABLED)
    im_shell_printf("       efuse_tool <gpio> provision "
                    "<write|key|enable|dec-enable>\r\n");
#endif
    im_shell_printf("  gpio: PA0..PA31, PB0..PB31, PC0..PC31, PD0..PD31\r\n");
    im_shell_printf("        (VDDQ pin, needed by write/scboot only)\r\n");
    im_shell_printf("  offset: absolute OTP byte offset, transfer stays in one segment\r\n");
    im_shell_printf("  data: byte values, or one file name when CONFIG_DFS is on\r\n");
    im_shell_printf("  programming is irreversible\r\n");
}

/* The helper's show(): 16 bytes per line between separators. */
static void im_shell_efuse_show(const char *label, const uint8_t *data,
                                uint32_t len)
{
    uint32_t index;

    if (label != NULL) {
        im_shell_printf("%s:\r\n", label);
    }
    for (index = 0U; index < len; index++) {
        if ((index != 0U) && ((index % 16U) == 0U)) {
            im_shell_printf("\r\n");
        }
        im_shell_printf("%02x", (unsigned int)data[index]);
    }
    im_shell_printf("\r\n");
}

static bool im_shell_efuse_parse_u32(const char *text, uint32_t *value_out)
{
    char *end;
    unsigned long long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0') ||
        (text[0] == '-')) {
        return false;
    }

    errno = 0;
    /* strtoull, not strtoul: on this 32-bit target ULONG_MAX == UINT32_MAX, so
     * comparing an unsigned long against UINT32_MAX would be dead code. */
    value = strtoull(text, &end, 0);
    if ((errno == ERANGE) || (end == text) || (*end != '\0') ||
        (value > UINT32_MAX)) {
        return false;
    }
    *value_out = (uint32_t)value;
    return true;
}

/* VDDQ pin token: PA0..PA31, PB0..PB31, PC0..PC31, PD0..PD31. */
static bool im_shell_efuse_pin_decode(const char *token,
                                      uint32_t *gpio_num_out)
{
    size_t length;
    size_t index;
    unsigned int digit_count = 0U;
    unsigned int port;
    unsigned int pin = 0U;

    if ((token == NULL) || (gpio_num_out == NULL)) {
        return false;
    }

    length = strlen(token);
    if ((length < 3U) || (length > 4U) ||
        ((token[0] != 'P') && (token[0] != 'p'))) {
        return false;
    }
    if ((token[1] >= 'A') && (token[1] <= 'D')) {
        port = (unsigned int)(token[1] - 'A');
    } else if ((token[1] >= 'a') && (token[1] <= 'd')) {
        port = (unsigned int)(token[1] - 'a');
    } else {
        return false;
    }

    for (index = 2U; index < length; index++) {
        if ((token[index] < '0') || (token[index] > '9')) {
            return false;
        }
        pin = (pin * 10U) + (unsigned int)(token[index] - '0');
        digit_count++;
    }
    if ((digit_count == 0U) || (pin > 31U) || (port >= IM_SHELL_EFUSE_GPIO_PORTS)) {
        return false;
    }

    *gpio_num_out = (port * 32U) + pin;
    return true;
}

/* The shell owns the VDDQ pin: request it and drive it low before the
 * middleware session starts, release it after the session ends. A pin the
 * board pinmux already claimed - PB18 is "EFUSE_EN" on g32s103_sk_slt - is
 * driven here too, but left claimed by its owner: releasing it would tear down
 * a reservation this command never made. session->pin_held records which of
 * the two happened and is what session_end releases on. */
static bool im_shell_efuse_pin_acquire(im_shell_efuse_session_t *session,
                                       uint32_t gpio_num)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;

    session->pin_held = false;
    session->vddq.gpiox = s_im_shell_efuse_ports[gpio_num / 32U];
    session->vddq.pin_mask = (uint32_t)1U << (gpio_num % 32U);

    ret = hal_gpio_request_pin(session->vddq.gpiox, session->vddq.pin_mask,
                               "efuse-tool-vddq");
    if (ret == IM_OK) {
        session->pin_held = true;
    } else if (ret == IM_ERR_BUSY) {
        im_shell_printf("efuse_tool: VDDQ pin is held by another owner, "
                        "driving it without claiming\r\n");
    } else {
        im_shell_printf("efuse_tool: request VDDQ pin failed ret=%d\r\n",
                        (int)ret);
        return false;
    }

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = session->vddq.gpiox;
    gpio_init.pin_mask = session->vddq.pin_mask;
    gpio_init.mode = HAL_GPIO_FUNCTION_OUTPUT_LOW;
    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        im_shell_printf("efuse_tool: VDDQ pin init failed ret=%d\r\n",
                        (int)ret);
        if (session->pin_held) {
            (void)hal_gpio_release_pin(session->vddq.gpiox,
                                       session->vddq.pin_mask);
            session->pin_held = false;
        }
        return false;
    }
    return true;
}

static int im_shell_efuse_session_end(im_shell_efuse_session_t *session);

/* gpio_token == NULL opens a read-only session: no VDDQ pin, no GPIO touched. */
static bool im_shell_efuse_session_begin(im_shell_efuse_session_t *session,
                                         const char *gpio_token)
{
    const hal_efuse_gpio_t *vddq = NULL;
    uint32_t gpio_num = 0U;
    error_code_t ret;

    if (gpio_token != NULL) {
        if (!im_shell_efuse_pin_decode(gpio_token, &gpio_num)) {
            im_shell_printf("efuse_tool: gpio must be PA0..PA31/PB0..PB31/"
                            "PC0..PC31/PD0..PD31\r\n");
            im_shell_efuse_usage();
            return false;
        }
        im_shell_printf("gpio_num: P%c%lu\r\n",
                        (char)('A' + (int)(gpio_num / 32U)),
                        (unsigned long)(gpio_num % 32U));

        if (!im_shell_efuse_pin_acquire(session, gpio_num)) {
            return false;
        }
        vddq = &session->vddq;
    }

    ret = im_efuse_open(&session->efuse, vddq);
    if (ret != IM_OK) {
        im_shell_printf("efuse_tool: efuse open failed ret=%d\r\n", (int)ret);
        /* Undo the pin this begin already took; the middleware released its
         * own resources in its open failure path. */
        (void)im_shell_efuse_session_end(session);
        return false;
    }
    return true;
}

static int im_shell_efuse_session_end(im_shell_efuse_session_t *session)
{
    error_code_t ret;
    int result = 0;

    if (session->efuse.is_open) {
        ret = im_efuse_close(&session->efuse);
        if (ret != IM_OK) {
            result = -(int)ret;
        }
    }
    if (session->pin_held) {
        (void)hal_gpio_release_pin(session->vddq.gpiox, session->vddq.pin_mask);
        session->pin_held = false;
    }
    return result;
}

/* Data forms for write/scboot: <byte>... or a single file name. */
static bool im_shell_efuse_parse_bytes(char *argv[], int count, uint8_t *buf,
                                       uint32_t capacity, uint32_t *size_out)
{
    uint32_t index;

    if ((count <= 0) || ((uint32_t)count > capacity)) {
        return false;
    }

    for (index = 0U; index < (uint32_t)count; index++) {
        uint32_t value;

        if (!im_shell_efuse_parse_u32(argv[index], &value) || (value > 0xFFU)) {
            return false;
        }
        buf[index] = (uint8_t)value;
    }
    *size_out = (uint32_t)count;
    return true;
}

static bool im_shell_efuse_read_file(const char *path, uint8_t *buf,
                                     uint32_t capacity, uint32_t *size_out)
{
#if defined(CONFIG_DFS)
    int fd;
    int filled = 0;
    int got;

    fd = open(path, O_RDONLY, 0);
    if (fd < 0) {
        return false;
    }

    while (filled < (int)capacity) {
        got = read(fd, &buf[filled], capacity - (uint32_t)filled);
        if (got <= 0) {
            break;
        }
        filled += got;
    }
    if (filled == (int)capacity) {
        uint8_t extra = 0U;

        /* A longer file would silently truncate, so refuse it instead. */
        if (read(fd, &extra, 1U) > 0) {
            filled = 0;
        }
    }
    (void)close(fd);

    if (filled <= 0) {
        return false;
    }
    *size_out = (uint32_t)filled;
    return true;
#else
    (void)path;
    (void)buf;
    (void)capacity;
    (void)size_out;
    return false;
#endif
}

static bool im_shell_efuse_collect_data(char *argv[], int count, uint8_t *buf,
                                        uint32_t capacity, uint32_t *size_out,
                                        bool *from_file_out)
{
    *from_file_out = false;

    if ((count == 1) &&
        im_shell_efuse_read_file(argv[0], buf, capacity, size_out)) {
        *from_file_out = true;
        return true;
    }

    return im_shell_efuse_parse_bytes(argv, count, buf, capacity, size_out);
}

/* The helper prints the bare segment name; the tool appends the segment size
 * and its absolute OTP offset, so a dump identifies each block without
 * counting bytes: CHIP_ID(12@0) is the 12-byte CHIP_ID segment at offset 0. */
static void im_shell_efuse_dump_emit(void *ctx, const char *name,
                                     uint32_t offset, const uint8_t *data,
                                     uint32_t size_bytes)
{
    char label[48];

    (void)ctx;

    (void)snprintf(label, sizeof(label), "%s(%lu@%lu)",
                   (name != NULL) ? name : "UNKNOWN",
                   (unsigned long)size_bytes, (unsigned long)offset);
    im_shell_efuse_show(label, data, size_bytes);
}

/* `efuse_tool r <offset> <size>`: reading needs no VDDQ pin. */
static int im_shell_efuse_read(const char *offset_text, const char *size_text)
{
    im_shell_efuse_session_t session = {0};
    uint8_t data[IM_EFUSE_MAX_BYTES] = {0};
    uint32_t offset;
    uint32_t size;
    int result;
    int end_ret;

    if (!im_shell_efuse_parse_u32(offset_text, &offset) ||
        !im_shell_efuse_parse_u32(size_text, &size) ||
        (size == 0U) || (size > IM_EFUSE_MAX_BYTES) ||
        (im_efuse_offset_capacity(offset) < size)) {
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
    im_shell_printf("offset is 0x%lx\r\n", (unsigned long)offset);

    if (!im_shell_efuse_session_begin(&session, NULL)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    result = im_shell_efuse_status(
        im_efuse_read(&session.efuse, offset, data, size));
    if (result != 0) {
        im_shell_printf("efuse_tool read: addr=0x%02lx failed ret=%d\r\n",
                        (unsigned long)offset, result);
    } else {
        im_shell_efuse_show(NULL, data, size);
    }

    end_ret = im_shell_efuse_session_end(&session);
    if ((result == 0) && (end_ret != 0)) {
        result = end_ret;
    }
    return result;
}

static int im_shell_efuse_write(const char *gpio_token,
                                const char *offset_text, int count,
                                char *argv[])
{
    im_shell_efuse_session_t session = {0};
    uint8_t data[IM_EFUSE_MAX_BYTES];
    uint32_t offset;
    uint32_t capacity;
    uint32_t size = 0U;
    bool from_file = false;
    const char *name;
    int result;
    int end_ret;

    if (!im_shell_efuse_parse_u32(offset_text, &offset)) {
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
    capacity = im_efuse_offset_capacity(offset);
    if (capacity == 0U) {
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
    if (!im_efuse_offset_is_writable(offset)) {
        im_shell_printf("efuse_tool write: segment %s is not programmable\r\n",
                        im_efuse_segment_name(offset));
        return -(int)IM_ERR_UNSUPPORTED;
    }
    if (!im_shell_efuse_collect_data(argv, count, data, capacity, &size,
                                     &from_file)) {
        im_shell_printf("efuse_tool write: offset 0x%lx takes 1..%lu bytes or "
                        "one file\r\n",
                        (unsigned long)offset, (unsigned long)capacity);
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    im_shell_printf("offset is 0x%lx size is %lu%s\r\n", (unsigned long)offset,
                    (unsigned long)size, from_file ? " (file)" : "");

    if (!im_shell_efuse_session_begin(&session, gpio_token)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    result = im_shell_efuse_status(
        im_efuse_write(&session.efuse, offset, data, size));
    if (result != 0) {
        im_shell_printf("efuse_tool write: addr=0x%02lx failed ret=%d\r\n",
                        (unsigned long)offset, result);
    } else {
        name = im_efuse_segment_name(offset);
        im_shell_efuse_show((name != NULL) ? name : "written", data, size);
    }

    end_ret = im_shell_efuse_session_end(&session);
    if ((result == 0) && (end_ret != 0)) {
        result = end_ret;
    }
    return result;
}

static int im_shell_efuse_scboot(const char *gpio_token, uint32_t rsa_e,
                                 int count, char *argv[])
{
    im_shell_efuse_session_t session = {0};
    const hal_efuse_segment_info_t *scboot =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_SCBOOT);
    const hal_efuse_segment_info_t *prot =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_PROT);
    uint8_t key[IM_EFUSE_MAX_BYTES];
    uint8_t protect;
    uint32_t size = 0U;
    bool from_file = false;
    int result;
    int end_ret;

    if ((scboot == NULL) || (prot == NULL) ||
        (scboot->size_bytes != IM_EFUSE_MAX_BYTES)) {
        im_shell_printf("efuse_tool: SCBOOT segment is not usable\r\n");
        return -(int)IM_ERR_UNSUPPORTED;
    }
    if (!im_shell_efuse_collect_data(argv, count, key, IM_EFUSE_MAX_BYTES,
                                     &size, &from_file) ||
        (size != IM_EFUSE_MAX_BYTES)) {
        im_shell_printf("efuse_tool: scboot needs %u bytes, or one file of "
                        "exactly %u bytes\r\n",
                        (unsigned int)IM_EFUSE_MAX_BYTES,
                        (unsigned int)IM_EFUSE_MAX_BYTES);
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    im_shell_printf("efuse_tool: writing SCBOOT and PROT is irreversible\r\n");
    im_shell_efuse_show(from_file ? "scboot key (file)" : "scboot key", key,
                        size);

    if (!im_shell_efuse_session_begin(&session, gpio_token)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    /* 32-byte RSA modulus into SCBOOT, then the PROT enable byte, both through
     * the middleware's ordinary absolute-offset write. */
    result = im_shell_efuse_status(
        im_efuse_write(&session.efuse, scboot->start_byte, key, size));
    if (result == 0) {
        protect = (uint8_t)(IM_SHELL_EFUSE_PROT_SC_EN |
                            IM_SHELL_EFUSE_PROT_PROT_SCBOOT);
        if (rsa_e == IM_SHELL_EFUSE_RSA_E3) {
            protect |= (uint8_t)IM_SHELL_EFUSE_PROT_SC_RSA_E3;
        }
        result = im_shell_efuse_status(
            im_efuse_write(&session.efuse, prot->start_byte, &protect, 1U));
    }
    if (result != 0) {
        im_shell_printf("efuse_tool scboot: failed ret=%d\r\n", result);
    } else {
        im_shell_printf("efuse_tool: scboot programmed (e=%lu)\r\n",
                        (unsigned long)rsa_e);
    }

    end_ret = im_shell_efuse_session_end(&session);
    if ((result == 0) && (end_ret != 0)) {
        result = end_ret;
    }
    return result;
}

#if defined(IM_SHELL_EFUSE_PROVISION_ENABLED)
/* -------------------------------------------------------------------------
 * `provision` subcommands: SPL secure-boot provisioning.
 *
 * Three groups of fuses are programmed: the SCBOOT fingerprint the BootROM
 * compares the SPL modulus against, the OS_KEY/USER_KEY halves of the AES key,
 * and the PROT SC_EN bit that turns the comparison on. Every value is generated
 * at build time from the secure image JSON (im_provision_data.h), so a customer
 * key set changes that JSON and nothing else.
 *
 * Guards between the operator and an irreversible mistake:
 * - SCBOOT and the AES key are written only while empty, or when they already
 *   hold exactly the built-in value; fuses only gain bits, a wrong value cannot
 *   be replaced.
 * - Both writes require the modulus read back from flash to equal the built-in
 *   one, or to be absent on the first provisioning pass, so a board carrying
 *   another image cannot take this key set.
 * - SC_EN is written only after SCBOOT matches. A fingerprint that does not
 *   match the image on flash stops the BootROM before the application, and
 *   therefore before this command can run again.
 * ------------------------------------------------------------------------- */

/* Column of the RSA modulus slot inside the SPL head; the packer puts the SPL
 * at flash offset 0, so this is block 0, page 0, column 0x400. */
#define IM_SHELL_EFUSE_SPL_MODULUS_COLUMN (0x400U)

/* OS_KEY and USER_KEY hold one half of the AES-256 key each. */
#define IM_SHELL_EFUSE_AES_HALF_SIZE (IM_PROVISION_AES_KEY_SIZE / 2U)

typedef enum {
    IM_SHELL_EFUSE_FUSE_EMPTY = 0,
    IM_SHELL_EFUSE_FUSE_MATCH,
    IM_SHELL_EFUSE_FUSE_MISMATCH,
} im_shell_efuse_fuse_state_t;

typedef enum {
    IM_SHELL_EFUSE_FLASH_MATCH = 0,
    /* The modulus slot is all zero: the image on flash is an ordinary build and
     * carries no key set to compare against. */
    IM_SHELL_EFUSE_FLASH_EMPTY,
    IM_SHELL_EFUSE_FLASH_MISMATCH,
    IM_SHELL_EFUSE_FLASH_UNAVAILABLE,
} im_shell_efuse_flash_state_t;

/** Fuse content and key state one provisioning step works on. */
typedef struct {
    uint8_t scboot[IM_PROVISION_FINGERPRINT_SIZE];
    uint8_t os_key[IM_SHELL_EFUSE_AES_HALF_SIZE];
    uint8_t user_key[IM_SHELL_EFUSE_AES_HALF_SIZE];
    uint8_t prot[2];
    uint8_t special[2];
    im_shell_efuse_fuse_state_t scboot_state;
    im_shell_efuse_fuse_state_t aes_state;
} im_shell_efuse_provision_state_t;

static bool im_shell_efuse_all_zero(const uint8_t *data, uint32_t size)
{
    uint32_t index;

    for (index = 0U; index < size; index++) {
        if (data[index] != 0U) {
            return false;
        }
    }
    return true;
}

static const char *im_shell_efuse_fuse_state_name(
    im_shell_efuse_fuse_state_t state)
{
    switch (state) {
    case IM_SHELL_EFUSE_FUSE_MATCH:
        return "match";
    case IM_SHELL_EFUSE_FUSE_MISMATCH:
        return "mismatch";
    case IM_SHELL_EFUSE_FUSE_EMPTY:
    default:
        return "empty";
    }
}

/**
 * @brief Classify fuse content against the built-in value.
 * @param fuse Bytes read from the fuses.
 * @param expected Built-in value of the same length.
 * @param size Length compared.
 * @return EMPTY when every fuse byte is zero, MATCH on equality, MISMATCH else.
 */
static im_shell_efuse_fuse_state_t im_shell_efuse_fuse_classify(
    const uint8_t *fuse, const uint8_t *expected, uint32_t size)
{
    if (im_shell_efuse_all_zero(fuse, size)) {
        return IM_SHELL_EFUSE_FUSE_EMPTY;
    }
    return (memcmp(fuse, expected, size) == 0) ? IM_SHELL_EFUSE_FUSE_MATCH
                                               : IM_SHELL_EFUSE_FUSE_MISMATCH;
}

/**
 * @brief Read SCBOOT, OS_KEY, USER_KEY, PROT and SPECIAL and classify them.
 * @param state Destination filled on success.
 * @return 0 on success, a negative shell status otherwise.
 */
static int im_shell_efuse_provision_read_state(
    im_shell_efuse_provision_state_t *state)
{
    im_shell_efuse_session_t session;
    const hal_efuse_segment_info_t *scboot =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_SCBOOT);
    const hal_efuse_segment_info_t *os_key =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_OS_KEY);
    const hal_efuse_segment_info_t *user_key =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_USER_KEY);
    const hal_efuse_segment_info_t *prot =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_PROT);
    const hal_efuse_segment_info_t *special =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_SPECIAL);
    im_shell_efuse_fuse_state_t os_state;
    im_shell_efuse_fuse_state_t user_state;
    error_code_t ret;
    int end_ret;

    if ((scboot == NULL) || (os_key == NULL) || (user_key == NULL) ||
        (prot == NULL) || (special == NULL) ||
        (scboot->size_bytes < IM_PROVISION_FINGERPRINT_SIZE) ||
        (os_key->size_bytes < IM_SHELL_EFUSE_AES_HALF_SIZE) ||
        (user_key->size_bytes < IM_SHELL_EFUSE_AES_HALF_SIZE) ||
        (prot->size_bytes < sizeof(state->prot)) ||
        (special->size_bytes < sizeof(state->special))) {
        im_shell_printf("efuse_tool provision: fuse layout is not usable\r\n");
        return -(int)IM_ERR_UNSUPPORTED;
    }
    memset(&session, 0, sizeof(session));
    if (!im_shell_efuse_session_begin(&session, NULL)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    ret = im_efuse_read(&session.efuse, scboot->start_byte, state->scboot,
                        IM_PROVISION_FINGERPRINT_SIZE);
    if (ret == IM_OK) {
        ret = im_efuse_read(&session.efuse, os_key->start_byte, state->os_key,
                            IM_SHELL_EFUSE_AES_HALF_SIZE);
    }
    if (ret == IM_OK) {
        ret = im_efuse_read(&session.efuse, user_key->start_byte,
                            state->user_key, IM_SHELL_EFUSE_AES_HALF_SIZE);
    }
    if (ret == IM_OK) {
        ret = im_efuse_read(&session.efuse, prot->start_byte, state->prot,
                            sizeof(state->prot));
    }
    if (ret == IM_OK) {
        ret = im_efuse_read(&session.efuse, special->start_byte,
                            state->special, sizeof(state->special));
    }

    end_ret = im_shell_efuse_session_end(&session);
    if (ret != IM_OK) {
        im_shell_printf("efuse_tool provision: reading the fuses failed "
                        "ret=%d\r\n", (int)ret);
        return -(int)ret;
    }
    if (end_ret != 0) {
        return end_ret;
    }

    state->scboot_state = im_shell_efuse_fuse_classify(
        state->scboot, im_provision_fingerprint, IM_PROVISION_FINGERPRINT_SIZE);

    /* Both halves must agree, so a half-written key reads as a mismatch and
     * not as "empty, therefore safe to write". */
    os_state = im_shell_efuse_fuse_classify(state->os_key, im_provision_aes_key,
                                            IM_SHELL_EFUSE_AES_HALF_SIZE);
    user_state = im_shell_efuse_fuse_classify(
        state->user_key, &im_provision_aes_key[IM_SHELL_EFUSE_AES_HALF_SIZE],
        IM_SHELL_EFUSE_AES_HALF_SIZE);
    if ((os_state == IM_SHELL_EFUSE_FUSE_EMPTY) &&
        (user_state == IM_SHELL_EFUSE_FUSE_EMPTY)) {
        state->aes_state = IM_SHELL_EFUSE_FUSE_EMPTY;
    } else if ((os_state == IM_SHELL_EFUSE_FUSE_MATCH) &&
               (user_state == IM_SHELL_EFUSE_FUSE_MATCH)) {
        state->aes_state = IM_SHELL_EFUSE_FUSE_MATCH;
    } else {
        state->aes_state = IM_SHELL_EFUSE_FUSE_MISMATCH;
    }
    return 0;
}

/**
 * @brief Compare the SPL head modulus on flash with the built-in one.
 *
 * The SCBOOT fingerprint is a hash of this exact slot, so an equal modulus is
 * the same decision the BootROM takes, made before the irreversible write.
 *
 * @return MATCH, EMPTY when the slot holds no modulus at all, MISMATCH, or
 *         UNAVAILABLE when the flash could not be read.
 */
static im_shell_efuse_flash_state_t im_shell_efuse_provision_flash_state(void)
{
#if defined(CONFIG_MIDDLEWARE_SFC) && defined(CONFIG_MIDDLEWARE_SFC_NAND)
    uint8_t modulus[IM_PROVISION_MODULUS_SIZE];
    im_sfc_nand_t *nand;
    error_code_t ret;

    /* Below IM_SFC_DMA_MIN_LENGTH the transfer runs on the CPU data path, so
     * the buffer needs no cache-line alignment. */
    _Static_assert(IM_PROVISION_MODULUS_SIZE < IM_SFC_DMA_MIN_LENGTH,
                   "the modulus read must stay on the CPU data path");

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);
    if ((ret != IM_OK) || (nand == NULL)) {
        im_shell_printf("efuse_tool provision: NAND device is not ready "
                        "ret=%d\r\n", (int)ret);
        return IM_SHELL_EFUSE_FLASH_UNAVAILABLE;
    }

    ret = im_sfc_nand_read(nand, 0U, 0U, IM_SHELL_EFUSE_SPL_MODULUS_COLUMN,
                           modulus, IM_PROVISION_MODULUS_SIZE, 0U);
    if (ret != IM_OK) {
        im_shell_printf("efuse_tool provision: reading the SPL head failed "
                        "ret=%d\r\n", (int)ret);
        return IM_SHELL_EFUSE_FLASH_UNAVAILABLE;
    }

    if (im_shell_efuse_all_zero(modulus, IM_PROVISION_MODULUS_SIZE)) {
        return IM_SHELL_EFUSE_FLASH_EMPTY;
    }
    return (memcmp(modulus, im_provision_modulus, IM_PROVISION_MODULUS_SIZE) == 0)
               ? IM_SHELL_EFUSE_FLASH_MATCH
               : IM_SHELL_EFUSE_FLASH_MISMATCH;
#else
    return IM_SHELL_EFUSE_FLASH_UNAVAILABLE;
#endif
}

/**
 * @brief Refuse unless the image on flash belongs to the built-in key set.
 *
 * MATCH is the ordinary case. EMPTY is the first provisioning pass from an
 * ordinary image, the only image a blank board can boot: flash carries no key
 * set yet, so there is nothing to compare and the SCBOOT readback after the
 * write is the proof instead. A slot holding another modulus still refuses.
 *
 * @param state Flash state read by the caller, so the caller can also react to
 *              EMPTY after the guards pass.
 * @return 0 when programming may proceed, a negative shell status otherwise.
 */
static int
im_shell_efuse_provision_flash_guard(im_shell_efuse_flash_state_t state)
{
    if (state == IM_SHELL_EFUSE_FLASH_MATCH) {
        return 0;
    }
    if (state == IM_SHELL_EFUSE_FLASH_EMPTY) {
        im_shell_printf("efuse_tool provision: the SPL on flash carries no "
                        "key set, programming the first one\r\n");
        return 0;
    }
    im_shell_printf("efuse_tool provision: the SPL on flash is not the image "
                    "this fingerprint belongs to, refusing to program\r\n");
    return -(int)IM_ERR_INVALID_STATE;
}

/* Read-back attempts after a program. A read inside the programming session was
 * seen to return 0xFF for three 32-bit words although the fuses held the
 * programmed value on the next boot, so verification runs outside that session
 * and is retried before it reports a mismatch. */
#define IM_SHELL_EFUSE_VERIFY_ATTEMPTS  (3U)
#define IM_SHELL_EFUSE_VERIFY_DELAY_MS  (10U)

/**
 * @brief Read a programmed range back until it matches, in read-only sessions.
 *
 * Each attempt opens its own read-only session, so the programming session's
 * VDDQ pin is released first and the read follows the same path as
 * `efuse_tool r`.
 *
 * @param offset First fuse byte to read.
 * @param expected Expected byte content.
 * @param mask Bytes to compare, 0xFF compares a byte, 0 ignores it.
 * @param size_bytes Length of all three buffers, 1..IM_EFUSE_MAX_BYTES.
 * @param readback Receives the last value read.
 * @return 0 on a matching read, a negative shell status otherwise.
 */
static int im_shell_efuse_provision_verify(uint32_t offset,
                                           const uint8_t *expected,
                                           const uint8_t *mask,
                                           uint32_t size_bytes,
                                           uint8_t *readback)
{
    im_shell_efuse_session_t session;
    uint32_t attempt;
    uint32_t index;
    bool matched;
    int result = -(int)IM_ERR_IO;

    for (attempt = 0U; attempt < IM_SHELL_EFUSE_VERIFY_ATTEMPTS; attempt++) {
        if (attempt != 0U) {
            sys_time_delay_ms(IM_SHELL_EFUSE_VERIFY_DELAY_MS);
        }
        memset(&session, 0, sizeof(session));
        if (!im_shell_efuse_session_begin(&session, NULL)) {
            return -(int)IM_ERR_INVALID_PARAM;
        }
        result = im_shell_efuse_status(
            im_efuse_read(&session.efuse, offset, readback, size_bytes));
        if ((im_shell_efuse_session_end(&session) != 0) && (result == 0)) {
            result = -(int)IM_ERR_IO;
        }
        if (result != 0) {
            continue;
        }
        matched = true;
        for (index = 0U; index < size_bytes; index++) {
            if ((readback[index] & mask[index]) !=
                (expected[index] & mask[index])) {
                matched = false;
                break;
            }
        }
        if (matched) {
            return 0;
        }
    }
    return (result != 0) ? result : -(int)IM_ERR_IO;
}

/* `efuse_tool <gpio> provision write`: program the SCBOOT fingerprint. */
static int im_shell_efuse_provision_write(const char *gpio_token)
{
    im_shell_efuse_session_t session = {0};
    im_shell_efuse_provision_state_t state = {0};
    const hal_efuse_segment_info_t *scboot =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_SCBOOT);
    uint8_t readback[IM_PROVISION_FINGERPRINT_SIZE] = {0};
    uint8_t expected[IM_PROVISION_FINGERPRINT_SIZE];
    bool programmed = false;
    int result;
    int end_ret;

    memset(expected, 0xFF, sizeof(expected));

    result = im_shell_efuse_provision_read_state(&state);
    if (result != 0) {
        return result;
    }

    if (!im_shell_efuse_session_begin(&session, gpio_token)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    if ((result == 0) &&
        (state.scboot_state == IM_SHELL_EFUSE_FUSE_MISMATCH)) {
        im_shell_efuse_show("SCBOOT", state.scboot,
                            IM_PROVISION_FINGERPRINT_SIZE);
        im_shell_printf("efuse_tool provision: SCBOOT already holds another "
                        "fingerprint; fuses only gain bits, so it cannot be "
                        "replaced\r\n");
        result = -(int)IM_ERR_INVALID_STATE;
    }
    if ((result == 0) &&
        (state.scboot_state == IM_SHELL_EFUSE_FUSE_MATCH)) {
        im_shell_printf("efuse_tool provision: SCBOOT already holds this "
                        "fingerprint, nothing to write\r\n");
    }
    if ((result == 0) &&
        (state.scboot_state == IM_SHELL_EFUSE_FUSE_EMPTY)) {
        if (!im_efuse_offset_is_writable(scboot->start_byte)) {
            im_shell_printf("efuse_tool provision: SCBOOT is not programmable\r\n");
            result = -(int)IM_ERR_UNSUPPORTED;
        } else {
            result = im_shell_efuse_provision_flash_guard(
                im_shell_efuse_provision_flash_state());
        }
    }
    if ((result == 0) &&
        (state.scboot_state == IM_SHELL_EFUSE_FUSE_EMPTY)) {
        im_shell_efuse_show("fingerprint to write", im_provision_fingerprint,
                            IM_PROVISION_FINGERPRINT_SIZE);
        result = im_shell_efuse_status(
            im_efuse_write(&session.efuse, scboot->start_byte,
                           im_provision_fingerprint, IM_PROVISION_FINGERPRINT_SIZE));
        programmed = (result == 0);
    }

    end_ret = im_shell_efuse_session_end(&session);
    if ((result == 0) && (end_ret != 0)) {
        result = end_ret;
    }
    if (!programmed) {
        return result;
    }

    result = im_shell_efuse_provision_verify(scboot->start_byte,
                                             im_provision_fingerprint, expected,
                                             IM_PROVISION_FINGERPRINT_SIZE,
                                             readback);
    im_shell_efuse_show("SCBOOT", readback, IM_PROVISION_FINGERPRINT_SIZE);
    if (result == 0) {
        im_shell_printf("efuse_tool provision: SCBOOT programmed\r\n");
    } else {
        im_shell_printf("efuse_tool provision: read-back does not match the "
                        "fingerprint; power cycle and check the SCBOOT "
                        "segment with `efuse_tool r 0x20 32` before "
                        "continuing\r\n");
    }
    return result;
}

/* `efuse_tool <gpio> provision key`: program the AES-256 key halves. */
static int im_shell_efuse_provision_key(const char *gpio_token)
{
    im_shell_efuse_session_t session = {0};
    im_shell_efuse_provision_state_t state = {0};
    const hal_efuse_segment_info_t *os_key =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_OS_KEY);
    const hal_efuse_segment_info_t *user_key =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_USER_KEY);
    uint8_t readback[IM_PROVISION_AES_KEY_SIZE] = {0};
    uint8_t expected[IM_SHELL_EFUSE_AES_HALF_SIZE];
    bool programmed = false;
    int result;
    int end_ret;

    memset(expected, 0xFF, sizeof(expected));

    result = im_shell_efuse_provision_read_state(&state);
    if (result != 0) {
        return result;
    }

    if (!im_shell_efuse_session_begin(&session, gpio_token)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    if ((result == 0) && (state.aes_state == IM_SHELL_EFUSE_FUSE_MISMATCH)) {
        im_shell_efuse_show("OS_KEY", state.os_key,
                            IM_SHELL_EFUSE_AES_HALF_SIZE);
        im_shell_efuse_show("USER_KEY", state.user_key,
                            IM_SHELL_EFUSE_AES_HALF_SIZE);
        im_shell_printf("efuse_tool provision: OS_KEY/USER_KEY already hold "
                        "another key; fuses only gain bits, so it cannot be "
                        "replaced\r\n");
        result = -(int)IM_ERR_INVALID_STATE;
    }
    if ((result == 0) && (state.aes_state == IM_SHELL_EFUSE_FUSE_MATCH)) {
        im_shell_printf("efuse_tool provision: OS_KEY/USER_KEY already hold "
                        "this key, nothing to write\r\n");
    }
    if ((result == 0) && (state.aes_state == IM_SHELL_EFUSE_FUSE_EMPTY)) {
        if (!im_efuse_offset_is_writable(os_key->start_byte) ||
            !im_efuse_offset_is_writable(user_key->start_byte)) {
            im_shell_printf("efuse_tool provision: OS_KEY/USER_KEY are not "
                            "programmable\r\n");
            result = -(int)IM_ERR_UNSUPPORTED;
        } else {
            result = im_shell_efuse_provision_flash_guard(
                im_shell_efuse_provision_flash_state());
        }
    }
    if ((result == 0) && (state.aes_state == IM_SHELL_EFUSE_FUSE_EMPTY)) {
        im_shell_efuse_show("AES key to write", im_provision_aes_key,
                            IM_PROVISION_AES_KEY_SIZE);
        result = im_shell_efuse_status(
            im_efuse_write(&session.efuse, os_key->start_byte,
                           im_provision_aes_key, IM_SHELL_EFUSE_AES_HALF_SIZE));
        if (result == 0) {
            result = im_shell_efuse_status(
                im_efuse_write(&session.efuse, user_key->start_byte,
                               &im_provision_aes_key[IM_SHELL_EFUSE_AES_HALF_SIZE],
                               IM_SHELL_EFUSE_AES_HALF_SIZE));
        }
        programmed = (result == 0);
    }

    end_ret = im_shell_efuse_session_end(&session);
    if ((result == 0) && (end_ret != 0)) {
        result = end_ret;
    }
    if (!programmed) {
        return result;
    }

    /* OS_KEY and USER_KEY are separate segments, so each half is read in its
     * own session. */
    result = im_shell_efuse_provision_verify(os_key->start_byte,
                                             im_provision_aes_key, expected,
                                             IM_SHELL_EFUSE_AES_HALF_SIZE,
                                             readback);
    if (result == 0) {
        result = im_shell_efuse_provision_verify(
            user_key->start_byte,
            &im_provision_aes_key[IM_SHELL_EFUSE_AES_HALF_SIZE], expected,
            IM_SHELL_EFUSE_AES_HALF_SIZE,
            &readback[IM_SHELL_EFUSE_AES_HALF_SIZE]);
    }
    im_shell_efuse_show("OS_KEY", readback, IM_SHELL_EFUSE_AES_HALF_SIZE);
    im_shell_efuse_show("USER_KEY", &readback[IM_SHELL_EFUSE_AES_HALF_SIZE],
                        IM_SHELL_EFUSE_AES_HALF_SIZE);
    if (result == 0) {
        im_shell_printf("efuse_tool provision: AES key programmed\r\n");
    } else {
        im_shell_printf("efuse_tool provision: read-back does not match the "
                        "AES key; power cycle and check OS_KEY/USER_KEY with "
                        "`efuse_tool r 0x40 16` and `efuse_tool r 0x50 16` "
                        "before continuing\r\n");
    }
    return result;
}

/* `efuse_tool <gpio> provision enable`: set PROT SC_EN after both checks. */
static int im_shell_efuse_provision_enable(const char *gpio_token)
{
    im_shell_efuse_session_t session = {0};
    im_shell_efuse_provision_state_t state = {0};
    const hal_efuse_segment_info_t *prot =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_PROT);
    uint8_t readback[2] = {0};
    uint8_t expected[2] = {(uint8_t)IM_SHELL_EFUSE_PROT_SC_EN, 0U};
    uint8_t mask[2] = {(uint8_t)IM_SHELL_EFUSE_PROT_SC_EN, 0U};
    uint8_t enable = (uint8_t)IM_SHELL_EFUSE_PROT_SC_EN;
    im_shell_efuse_flash_state_t flash_state = IM_SHELL_EFUSE_FLASH_UNAVAILABLE;
    bool enabled = false;
    int result;
    int end_ret;

    result = im_shell_efuse_provision_read_state(&state);
    if (result != 0) {
        return result;
    }

    if (!im_shell_efuse_session_begin(&session, gpio_token)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_EN) != 0U)) {
        im_shell_printf("efuse_tool provision: SC_EN is already set, nothing "
                        "to write\r\n");
    }
    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_EN) == 0U) &&
        (state.scboot_state != IM_SHELL_EFUSE_FUSE_MATCH)) {
        im_shell_printf("efuse_tool provision: SCBOOT is %s, program the "
                        "fingerprint first\r\n",
                        im_shell_efuse_fuse_state_name(state.scboot_state));
        result = -(int)IM_ERR_INVALID_STATE;
    }
    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_EN) == 0U)) {
        flash_state = im_shell_efuse_provision_flash_state();
        result = im_shell_efuse_provision_flash_guard(flash_state);
    }
    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_EN) == 0U)) {
        /* This command runs from the ordinary image: a signed SPL cannot start
         * before SC_EN exists. The fuse takes effect on the next reset, so the
         * operator has to land the signed image before then. */
        if (flash_state == IM_SHELL_EFUSE_FLASH_EMPTY) {
            im_shell_printf("efuse_tool provision: SC_EN makes the BootROM "
                            "verify the SPL signature, and the image on flash "
                            "carries none; it boots nowhere from now on\r\n");
            im_shell_printf("efuse_tool provision: flash the signed SPL over "
                            "USB, then power cycle; NAND boot fails until that "
                            "image is in place\r\n");
        }
        /* Only bit0: PROT bit1 keeps SCBOOT writable until V7 locks it, and
         * bit2 must stay clear for the 65537 exponent. */
        result = im_shell_efuse_status(
            im_efuse_write(&session.efuse, prot->start_byte, &enable, 1U));
        enabled = (result == 0);
    }

    end_ret = im_shell_efuse_session_end(&session);
    if ((result == 0) && (end_ret != 0)) {
        result = end_ret;
    }
    if (!enabled) {
        return result;
    }

    result = im_shell_efuse_provision_verify(prot->start_byte, expected, mask,
                                             sizeof(readback), readback);
    im_shell_efuse_show("PROT", readback, sizeof(readback));
    if (result == 0) {
        im_shell_printf("efuse_tool provision: SC_EN set, the BootROM "
                        "now verifies the SPL\r\n");
    } else {
        im_shell_printf("efuse_tool provision: SC_EN did not stick; power "
                        "cycle and check PROT with `efuse_tool r 0x0c 2`\r\n");
    }
    return result;
}

/**
 * @brief Open the BootROM AES decrypt gate of the SPL body: PROT bit3.
 *
 * The bit is only the ROM-side switch; it is not derived from the image. The
 * image on flash must therefore already be the encrypted build, and the board
 * cannot boot from NAND between this write and that image landing. Both facts
 * are printed before the write so the operator cannot take the step by
 * accident, and SC_EN is required first so decrypt never runs without verify.
 *
 * @param gpio_token VDDQ pin token of the programming session.
 * @return 0 when the bit is (already) set and read back, a negative shell
 *         status when the guards refuse or the read-back fails.
 */
static int im_shell_efuse_provision_dec_enable(const char *gpio_token)
{
    im_shell_efuse_session_t session = {0};
    im_shell_efuse_provision_state_t state = {0};
    const hal_efuse_segment_info_t *prot =
        hal_efuse_get_segment_info(HAL_EFUSE_SEGMENT_PROT);
    uint8_t readback[2] = {0};
    uint8_t expected[2];
    uint8_t mask[2] = {(uint8_t)IM_SHELL_EFUSE_PROT_SC_DEC_EN, 0U};
    uint8_t enable;
    bool programmed = false;
    int result;
    int end_ret;

    result = im_shell_efuse_provision_read_state(&state);
    if (result != 0) {
        return result;
    }

    if (!im_shell_efuse_session_begin(&session, gpio_token)) {
        return -(int)IM_ERR_INVALID_PARAM;
    }

    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_DEC_EN) != 0U)) {
        im_shell_printf("efuse_tool provision: SC_DEC_EN is already set, "
                        "nothing to write\r\n");
    }
    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_DEC_EN) == 0U) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_EN) == 0U)) {
        im_shell_printf("efuse_tool provision: SC_EN is not set, the SPL must "
                        "be verified before it is decrypted\r\n");
        result = -(int)IM_ERR_INVALID_STATE;
    }
    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_DEC_EN) == 0U)) {
        result = im_shell_efuse_provision_flash_guard(
            im_shell_efuse_provision_flash_state());
    }
    if ((result == 0) &&
        ((state.prot[0] & IM_SHELL_EFUSE_PROT_SC_DEC_EN) == 0U)) {
        im_shell_printf("efuse_tool provision: SC_DEC_EN turns on AES "
                        "decryption of the SPL body; the ROM ignores the head "
                        "AES fields, so only the encrypted image can boot "
                        "afterwards\r\n");
        im_shell_printf("efuse_tool provision: program it, flash the encrypted "
                        "SPL over USB, then power cycle; NAND boot fails until "
                        "that image is in place\r\n");
        im_shell_printf("efuse_tool provision: AES key fuses: %s\r\n",
                        im_shell_efuse_fuse_state_name(state.aes_state));
        /* Write bit3 alone. SC_EN is already programmed at this point, and the
         * fuse spec forbids programming a bit that is already 1, so the byte
         * must not repeat the bits the guards just read back; bits written as
         * 0 are left untouched by the programming step. */
        enable = (uint8_t)IM_SHELL_EFUSE_PROT_SC_DEC_EN;
        result = im_shell_efuse_status(
            im_efuse_write(&session.efuse, prot->start_byte, &enable, 1U));
        programmed = (result == 0);
    }

    end_ret = im_shell_efuse_session_end(&session);
    if ((result == 0) && (end_ret != 0)) {
        result = end_ret;
    }
    if (!programmed) {
        return result;
    }

    expected[0] = (uint8_t)(state.prot[0] | IM_SHELL_EFUSE_PROT_SC_DEC_EN);
    expected[1] = state.prot[1];
    result = im_shell_efuse_provision_verify(prot->start_byte, expected, mask,
                                             sizeof(readback), readback);
    im_shell_efuse_show("PROT", readback, sizeof(readback));
    if (result == 0) {
        im_shell_printf("efuse_tool provision: SC_DEC_EN set, the BootROM now "
                        "decrypts the SPL after verifying it\r\n");
    } else {
        im_shell_printf("efuse_tool provision: SC_DEC_EN did not stick; power "
                        "cycle and check PROT with `efuse_tool r 0x0c 2`\r\n");
    }
    return result;
}
#endif /* IM_SHELL_EFUSE_PROVISION_ENABLED */

static int im_shell_efuse_tool_handler(int argc, char *argv[], void *user_ctx)
{
    uint32_t rsa_e = 0U;
    int result;

    (void)user_ctx;

    if (argc < 2) {
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
    if ((strcmp(argv[1], "help") == 0) || (strcmp(argv[1], "--help") == 0) ||
        (strcmp(argv[1], "-h") == 0)) {
        im_shell_efuse_usage();
        return 0;
    }

    /* dump takes no pin: the middleware opens a read-only session. */
    if (strcmp(argv[1], "dump") == 0) {
        if (argc != 2) {
            im_shell_efuse_usage();
            return -(int)IM_ERR_INVALID_PARAM;
        }

        result = im_shell_efuse_status(
            im_efuse_dump(im_shell_efuse_dump_emit, NULL));
        if (result != 0) {
            im_shell_printf("efuse_tool dump: failed ret=%d\r\n", result);
        }
        return result;
    }

    /* Reading needs no VDDQ pin, so `r` takes the offset and size directly. */
    if (strcmp(argv[1], "r") == 0) {
        if (argc != 4) {
            im_shell_efuse_usage();
            return -(int)IM_ERR_INVALID_PARAM;
        }
        return im_shell_efuse_read(argv[2], argv[3]);
    }

    /* Every remaining form starts with the VDDQ pin. */
    if (strcmp(argv[1], "w") == 0) {
        /* A write needs the VDDQ pin; it was left out. */
        im_shell_printf("efuse_tool: write needs the VDDQ pin, use "
                        "`efuse_tool <gpio> w <offset> <byte>... | <file>`\r\n");
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
#if defined(IM_SHELL_EFUSE_PROVISION_ENABLED)
    /* Every provision subcommand programs fuses, so all of them need the VDDQ
     * pin and are reached through the <gpio> form below. */
    if (strcmp(argv[1], "provision") == 0) {
        /* Only an existing subcommand earns the "give it the pin" hint; an
         * unknown one would otherwise be echoed back as a command to run. */
        if ((argc >= 3) &&
            ((strcmp(argv[2], "write") == 0) ||
             (strcmp(argv[2], "key") == 0) ||
             (strcmp(argv[2], "enable") == 0) ||
             (strcmp(argv[2], "dec-enable") == 0))) {
            im_shell_printf("efuse_tool: provision %s needs the VDDQ pin, use "
                            "`efuse_tool <gpio> provision %s`\r\n",
                            argv[2], argv[2]);
        }
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
#endif

    if (argc < 3) {
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
#if defined(IM_SHELL_EFUSE_PROVISION_ENABLED)
    if (strcmp(argv[2], "provision") == 0) {
        if ((argc != 4) ||
            ((strcmp(argv[3], "write") != 0) &&
             (strcmp(argv[3], "key") != 0) &&
             (strcmp(argv[3], "enable") != 0) &&
             (strcmp(argv[3], "dec-enable") != 0))) {
            im_shell_efuse_usage();
            return -(int)IM_ERR_INVALID_PARAM;
        }
        if (strcmp(argv[3], "write") == 0) {
            return im_shell_efuse_provision_write(argv[1]);
        }
        if (strcmp(argv[3], "key") == 0) {
            return im_shell_efuse_provision_key(argv[1]);
        }
        if (strcmp(argv[3], "dec-enable") == 0) {
            return im_shell_efuse_provision_dec_enable(argv[1]);
        }
        return im_shell_efuse_provision_enable(argv[1]);
    }
#endif
    if (strcmp(argv[2], "r") == 0) {
        /* Read took a pin before the read-only session existed. */
        im_shell_printf("efuse_tool: read needs no gpio, use "
                        "`efuse_tool r <offset> <size>`\r\n");
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }
    if (strcmp(argv[2], "w") == 0) {
        if (argc < 5) {
            im_shell_efuse_usage();
            return -(int)IM_ERR_INVALID_PARAM;
        }
        return im_shell_efuse_write(argv[1], argv[3], argc - 4, &argv[4]);
    }
    if (!im_shell_efuse_parse_u32(argv[2], &rsa_e) ||
        ((rsa_e != IM_SHELL_EFUSE_RSA_E3) &&
         (rsa_e != IM_SHELL_EFUSE_RSA_E65537)) ||
        (argc < 4)) {
        im_shell_efuse_usage();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    return im_shell_efuse_scboot(argv[1], rsa_e, argc - 3, &argv[3]);
}

static const im_shell_command_t s_efuse_commands[] = {
    {
        .name = "efuse_tool",
        .usage = "efuse_tool <dump | r <offset> <size> | <gpio> <e>|w ...>",
        .help = "dump, read or program EFUSE bytes",
        .handler = im_shell_efuse_tool_handler,
        .user_ctx = NULL,
    },
};

error_code_t im_shell_cmd_efuse_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_efuse_commands) /
                         sizeof(s_efuse_commands[0]); index++) {
        ret = im_shell_register_command(&s_efuse_commands[index]);
        if (ret != IM_OK) {
            while (index > 0U) {
                index--;
                (void)im_shell_unregister_command(s_efuse_commands[index].name);
            }
            return ret;
        }
    }
    return IM_OK;
}
