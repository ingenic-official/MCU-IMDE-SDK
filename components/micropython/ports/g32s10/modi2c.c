#include <string.h>
#include <limits.h>

#ifndef NO_QSTR
#include "im_i2c_dev.h"
#endif

#include "py/obj.h"
#include "py/objlist.h"
#include "py/runtime.h"
#include "py/mperrno.h"
#include "py/misc.h"

enum i2c_addr_type {
    I2C_ADDR_BIT_7,
    I2C_ADDR_BIT_10,
};

/* The new SDK requires an explicit timeout for every transaction. */
#define MODI2C_TIMEOUT_MS 1000U

static enum i2c_addr_type modi2c_get_addr_type(mp_obj_t addr_bits_obj)
{
    int addr_bits = mp_obj_get_int(addr_bits_obj);

    if (addr_bits == 7) {
        return I2C_ADDR_BIT_7;
    }

    if (addr_bits == 10) {
        mp_raise_msg(&mp_type_NotImplementedError,
            MP_ERROR_TEXT("SDK I2C supports only 7-bit addresses"));
    }

    mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c address bits"));

    return I2C_ADDR_BIT_7;
}

struct modi2c_device_ref {
    im_i2c_device_t *i2c;
    int registered;
};

static void modi2c_validate_bus_addr(int bus, int addr, enum i2c_addr_type addr_type)
{
    if (bus < 0 || bus > UINT8_MAX) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c bus"));
    }

    if ((addr_type == I2C_ADDR_BIT_7 && (addr < 0 || addr > 0x7f)) ||
        (addr_type == I2C_ADDR_BIT_10 && (addr < 0 || addr > 0x3ff))) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c address"));
    }
}

static struct modi2c_device_ref modi2c_get_device(int bus, int addr, enum i2c_addr_type addr_type)
{
    struct modi2c_device_ref ref;

    modi2c_validate_bus_addr(bus, addr, addr_type);

    ref.i2c = NULL;
    ref.registered = 0;

    error_code_t ret = im_i2c_device_register(&ref.i2c, (uint8_t)bus, (uint8_t)addr, "mp-i2c");
    if (ret == IM_ERR_ALREADY_EXISTS) {
        mp_raise_OSError(MP_EBUSY);
    }
    ref.registered = ret == IM_OK;

    if (ref.i2c == NULL) {
        mp_raise_OSError(MP_ENODEV);
    }

    return ref;
}

static void modi2c_put_device(struct modi2c_device_ref *ref)
{
    if (ref->registered) {
        (void)im_i2c_device_unregister(ref->i2c);
        ref->registered = 0;
    }
}

static int modi2c_transfer(im_i2c_device_t *i2c, im_i2c_msg_t *msg, int count)
{
    return im_i2c_device_transfer(i2c, msg, count, MODI2C_TIMEOUT_MS) == IM_OK ? count : -1;
}

static void modi2c_check_transfer(int ret, int count)
{
    if (ret != count) {
        mp_raise_OSError(MP_EIO);
    }
}

static int modi2c_get_buffer_len(mp_buffer_info_t *bufinfo)
{
    if (bufinfo->len == 0 || bufinfo->len > INT_MAX) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c data length"));
    }

    return (int)bufinfo->len;
}

static void modi2c_encode_reg(mp_obj_t reg_obj, mp_obj_t reg_len_obj, unsigned char *reg_buf, int *reg_len)
{
    int reg = mp_obj_get_int(reg_obj);
    int len = mp_obj_get_int(reg_len_obj);

    if (len <= 0 || len > 4) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c register length"));
    }

    if (reg < 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c register"));
    }

    for (int i = 0; i < len; i++) {
        reg_buf[len - i - 1] = reg & 0xff;
        reg >>= 8;
    }

    if (reg != 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("i2c register too large"));
    }

    *reg_len = len;
}

static mp_obj_t modi2c_detect(size_t n_args, const mp_obj_t *args)
{
    int bus = mp_obj_get_int(args[0]);
    int addr = mp_obj_get_int(args[1]);
    enum i2c_addr_type addr_type = n_args >= 3 ? modi2c_get_addr_type(args[2]) : I2C_ADDR_BIT_7;
    struct modi2c_device_ref ref = modi2c_get_device(bus, addr, addr_type);
    int ret = im_i2c_device_probe(ref.i2c, MODI2C_TIMEOUT_MS);

    modi2c_put_device(&ref);

    return mp_obj_new_bool(ret == 0);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modi2c_detect_obj, 2, 3, modi2c_detect);

static mp_obj_t modi2c_scan(size_t n_args, const mp_obj_t *args)
{
    int bus = mp_obj_get_int(args[0]);
    int start = n_args >= 2 ? mp_obj_get_int(args[1]) : 0x03;
    int end = n_args >= 3 ? mp_obj_get_int(args[2]) : 0x77;
    enum i2c_addr_type addr_type = n_args >= 4 ? modi2c_get_addr_type(args[3]) : I2C_ADDR_BIT_7;
    mp_obj_t list = mp_obj_new_list(0, NULL);

    if (start < 0 || end < start ||
        (addr_type == I2C_ADDR_BIT_7 && end > 0x7f) ||
        (addr_type == I2C_ADDR_BIT_10 && end > 0x3ff)) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c scan range"));
    }

    for (int addr = start; addr <= end; addr++) {
        struct modi2c_device_ref ref = modi2c_get_device(bus, addr, addr_type);
        int ret = im_i2c_device_probe(ref.i2c, MODI2C_TIMEOUT_MS);

        modi2c_put_device(&ref);

        if (ret == 0) {
            mp_obj_list_append(list, MP_OBJ_NEW_SMALL_INT(addr));
        }
    }

    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modi2c_scan_obj, 1, 4, modi2c_scan);

static mp_obj_t modi2c_read(size_t n_args, const mp_obj_t *args)
{
    int bus = mp_obj_get_int(args[0]);
    int addr = mp_obj_get_int(args[1]);
    int len = mp_obj_get_int(args[2]);
    enum i2c_addr_type addr_type = n_args >= 4 ? modi2c_get_addr_type(args[3]) : I2C_ADDR_BIT_7;
    struct modi2c_device_ref ref;
    im_i2c_msg_t msg;
    vstr_t vstr;
    int ret;

    if (len <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c read length"));
    }

    vstr_init_len(&vstr, len);
    ref = modi2c_get_device(bus, addr, addr_type);

    memset(&msg, 0, sizeof(msg));
    msg.direction = IM_I2C_DIRECTION_READ;
    msg.data_len = len;
    msg.read_data = (uint8_t *)vstr.buf;

    ret = modi2c_transfer(ref.i2c, &msg, 1);
    modi2c_put_device(&ref);
    modi2c_check_transfer(ret, 1);

    return mp_obj_new_bytes_from_vstr(&vstr);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modi2c_read_obj, 3, 4, modi2c_read);

static mp_obj_t modi2c_write(size_t n_args, const mp_obj_t *args)
{
    int bus = mp_obj_get_int(args[0]);
    int addr = mp_obj_get_int(args[1]);
    enum i2c_addr_type addr_type = n_args >= 4 ? modi2c_get_addr_type(args[3]) : I2C_ADDR_BIT_7;
    struct modi2c_device_ref ref;
    mp_buffer_info_t bufinfo;
    im_i2c_msg_t msg;
    int data_len;
    int ret;

    mp_get_buffer_raise(args[2], &bufinfo, MP_BUFFER_READ);
    data_len = modi2c_get_buffer_len(&bufinfo);
    ref = modi2c_get_device(bus, addr, addr_type);

    memset(&msg, 0, sizeof(msg));
    msg.direction = IM_I2C_DIRECTION_WRITE;
    msg.data_len = data_len;
    msg.write_data = bufinfo.buf;

    ret = modi2c_transfer(ref.i2c, &msg, 1);
    modi2c_put_device(&ref);
    modi2c_check_transfer(ret, 1);

    return mp_obj_new_int(data_len);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modi2c_write_obj, 3, 4, modi2c_write);

static mp_obj_t modi2c_read_reg(size_t n_args, const mp_obj_t *args)
{
    int bus = mp_obj_get_int(args[0]);
    int addr = mp_obj_get_int(args[1]);
    int len = mp_obj_get_int(args[3]);
    int reg_len;
    unsigned char reg_buf[4];
    enum i2c_addr_type addr_type = n_args >= 6 ? modi2c_get_addr_type(args[5]) : I2C_ADDR_BIT_7;
    struct modi2c_device_ref ref;
    im_i2c_msg_t msg[2];
    vstr_t vstr;
    int ret;

    if (len <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid i2c read length"));
    }

    modi2c_encode_reg(args[2], n_args >= 5 ? args[4] : MP_OBJ_NEW_SMALL_INT(1), reg_buf, &reg_len);
    vstr_init_len(&vstr, len);
    ref = modi2c_get_device(bus, addr, addr_type);

    memset(msg, 0, sizeof(msg));
    msg[0].direction = IM_I2C_DIRECTION_WRITE;
    msg[0].data_len = reg_len;
    msg[0].write_data = reg_buf;

    msg[1].direction = IM_I2C_DIRECTION_READ;
    msg[1].data_len = len;
    msg[1].read_data = (uint8_t *)vstr.buf;

    ret = modi2c_transfer(ref.i2c, msg, 2);
    modi2c_put_device(&ref);
    modi2c_check_transfer(ret, 2);

    return mp_obj_new_bytes_from_vstr(&vstr);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modi2c_read_reg_obj, 4, 6, modi2c_read_reg);

static mp_obj_t modi2c_write_reg(size_t n_args, const mp_obj_t *args)
{
    int bus = mp_obj_get_int(args[0]);
    int addr = mp_obj_get_int(args[1]);
    int reg_len;
    unsigned char reg_buf[4];
    enum i2c_addr_type addr_type = n_args >= 6 ? modi2c_get_addr_type(args[5]) : I2C_ADDR_BIT_7;
    struct modi2c_device_ref ref;
    mp_buffer_info_t bufinfo;
    im_i2c_msg_t msg;
    unsigned char *write_buf;
    int data_len;
    int ret;

    modi2c_encode_reg(args[2], n_args >= 5 ? args[4] : MP_OBJ_NEW_SMALL_INT(1), reg_buf, &reg_len);
    mp_get_buffer_raise(args[3], &bufinfo, MP_BUFFER_READ);
    data_len = modi2c_get_buffer_len(&bufinfo);
    modi2c_validate_bus_addr(bus, addr, addr_type);

    write_buf = m_new(unsigned char, reg_len + data_len);
    memcpy(write_buf, reg_buf, reg_len);
    memcpy(write_buf + reg_len, bufinfo.buf, data_len);
    ref = modi2c_get_device(bus, addr, addr_type);

    memset(&msg, 0, sizeof(msg));
    msg.direction = IM_I2C_DIRECTION_WRITE;
    msg.data_len = reg_len + data_len;
    msg.write_data = write_buf;

    ret = modi2c_transfer(ref.i2c, &msg, 1);
    modi2c_put_device(&ref);

    m_del(unsigned char, write_buf, reg_len + data_len);
    modi2c_check_transfer(ret, 1);

    return mp_obj_new_int(data_len);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modi2c_write_reg_obj, 4, 6, modi2c_write_reg);

static const mp_rom_map_elem_t modi2c_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_i2c) },
    { MP_ROM_QSTR(MP_QSTR_scan), MP_ROM_PTR(&modi2c_scan_obj) },
    { MP_ROM_QSTR(MP_QSTR_detect), MP_ROM_PTR(&modi2c_detect_obj) },
    { MP_ROM_QSTR(MP_QSTR_read), MP_ROM_PTR(&modi2c_read_obj) },
    { MP_ROM_QSTR(MP_QSTR_write), MP_ROM_PTR(&modi2c_write_obj) },
    { MP_ROM_QSTR(MP_QSTR_read_reg), MP_ROM_PTR(&modi2c_read_reg_obj) },
    { MP_ROM_QSTR(MP_QSTR_write_reg), MP_ROM_PTR(&modi2c_write_reg_obj) },
    { MP_ROM_QSTR(MP_QSTR_ADDR_7BIT), MP_ROM_INT(7) },
    { MP_ROM_QSTR(MP_QSTR_ADDR_10BIT), MP_ROM_INT(10) },
};
static MP_DEFINE_CONST_DICT(modi2c_globals, modi2c_globals_table);

const mp_obj_module_t mp_module_i2c = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&modi2c_globals,
};

MP_REGISTER_MODULE(MP_QSTR_i2c, mp_module_i2c);
