/**
 * @file gadget_mtp.h
 * @brief Public API for the USB MTP gadget.
 */
#ifndef IM_GADGET_MTP_H
#define IM_GADGET_MTP_H

#include <common.h>
#include "gadget_common.h"

#ifdef CONFIG_USB_GADGET_MTP

#define MTP_CONTAINER_COMMAND       1
#define MTP_CONTAINER_DATA          2
#define MTP_CONTAINER_RESPONSE      3
#define MTP_CONTAINER_EVENT         4

#define MTP_MAX_PARAMS              5
#define MTP_MAX_STRING              256
#define MTP_OBJECT_ROOT_HANDLE      0
#define MTP_OBJECT_INVALID_HANDLE   0xffffffffU

struct mtp_container {
    u32 length;
    u16 type;
    u16 code;
    u32 transaction_id;
    u32 params[MTP_MAX_PARAMS];
};

struct mtp_container_header {
    u32 length;
    u16 type;
    u16 code;
    u32 transaction_id;
};

struct mtp_string {
    u16 length;
    u16 data[MTP_MAX_STRING];
};

/* Standard MTP/PTP operation codes. */
#define MTP_OP_GET_DEVICE_INFO            0x1001
#define MTP_OP_OPEN_SESSION               0x1002
#define MTP_OP_CLOSE_SESSION              0x1003
#define MTP_OP_GET_STORAGE_IDS            0x1004
#define MTP_OP_GET_STORAGE_INFO           0x1005
#define MTP_OP_GET_NUM_OBJECTS            0x1006
#define MTP_OP_GET_OBJECT_HANDLES         0x1007
#define MTP_OP_GET_OBJECT_INFO            0x1008
#define MTP_OP_GET_OBJECT                 0x1009
#define MTP_OP_GET_THUMB                  0x100a
#define MTP_OP_DELETE_OBJECT              0x100b
#define MTP_OP_SEND_OBJECT_INFO           0x100c
#define MTP_OP_SEND_OBJECT                0x100d
#define MTP_OP_INITIATE_CAPTURE           0x100e
#define MTP_OP_FORMAT_STORE               0x100f
#define MTP_OP_RESET_DEVICE               0x1010
#define MTP_OP_MOVE_OBJECT                0x1019
#define MTP_OP_COPY_OBJECT                0x101a
#define MTP_OP_GET_PARTIAL_OBJECT         0x101b
#define MTP_OP_GET_OBJECT_PROPS_SUPPORTED 0x9801
#define MTP_OP_GET_OBJECT_PROP_DESC       0x9802
#define MTP_OP_GET_OBJECT_PROP_VALUE      0x9803
#define MTP_OP_SET_OBJECT_PROP_VALUE      0x9804
#define MTP_OP_GET_OBJECT_PROP_LIST       0x9805

#define MTP_PROP_STORAGE_ID               0xdc01
#define MTP_PROP_OBJECT_FORMAT            0xdc02
#define MTP_PROP_OBJECT_SIZE              0xdc04
#define MTP_PROP_OBJECT_FILE_NAME         0xdc07
#define MTP_PROP_OBJECT_PARENT            0xdc0b
#define MTP_PROP_OBJECT_CAN_READ          0xdc1a
#define MTP_PROP_PERSISTENT_UID           0xdc41

/* Standard MTP/PTP response codes. */
#define MTP_RESP_OK                       0x2001
#define MTP_RESP_GENERAL_ERROR            0x2002
#define MTP_RESP_SESSION_NOT_OPEN         0x2003
#define MTP_RESP_INVALID_TRANSACTION      0x2004
#define MTP_RESP_OPERATION_NOT_SUPPORTED  0x2005
#define MTP_RESP_INVALID_STORAGE_ID       0x2008
#define MTP_RESP_INVALID_OBJECT           0x2009
#define MTP_RESP_STORE_FULL               0x200c
#define MTP_RESP_OBJECT_WRITE_PROTECTED   0x200e
#define MTP_RESP_STORE_READ_ONLY          0x200f
#define MTP_RESP_DEVICE_BUSY              0x2019
#define MTP_RESP_OBJECT_NOT_READY         0x201a
#define MTP_RESP_INVALID_PARAMETER        0x201d
#define MTP_RESP_SESSION_ALREADY_OPEN     0x201e
#define MTP_RESP_INVALID_OBJECT_PROP_CODE 0xa801
#define MTP_RESP_INVALID_OBJECT_PROP_VALUE 0xa802

/* MTP event codes. */
#define MTP_EVENT_CANCEL_TRANSACTION      0x4001
#define MTP_EVENT_OBJECT_ADDED            0x4002
#define MTP_EVENT_OBJECT_REMOVED          0x4003
#define MTP_EVENT_STORE_ADDED             0x4004
#define MTP_EVENT_STORE_REMOVED           0x4005
#define MTP_EVENT_DEVICE_PROP_CHANGED     0x4006
#define MTP_EVENT_OBJECT_INFO_CHANGED     0x4007

/* Association and object format codes. */
#define MTP_ASSOCIATION_TYPE_GENERIC_FOLDER 0x0001
#define MTP_ASSOCIATION_TYPE_ALBUM           0x0002
#define MTP_ASSOCIATION_TYPE_TIME_SEQUENCE   0x0003
#define MTP_ASSOCIATION_TYPE_HPANORAMIC      0x0004
#define MTP_ASSOCIATION_TYPE_VPANORAMIC      0x0005
#define MTP_ASSOCIATION_TYPE_2D_PANORAMIC    0x0006
#define MTP_ASSOCIATION_TYPE_ANCILLARY_DATA  0x0007
#define MTP_ASSOCIATION_TYPE                 MTP_ASSOCIATION_TYPE_GENERIC_FOLDER

#define MTP_FORMAT_UNDEFINED         0x3000
#define MTP_FORMAT_ASSOCIATION       0x3001
#define MTP_FORMAT_SCRIPT            0x3002
#define MTP_FORMAT_EXECUTABLE        0x3003
#define MTP_FORMAT_TEXT              0x3004
#define MTP_FORMAT_HTML              0x3005
#define MTP_FORMAT_DPOF              0x3006
#define MTP_FORMAT_AIFF              0x3007
#define MTP_FORMAT_WAV               0x3008
#define MTP_FORMAT_MP3               0x3009
#define MTP_FORMAT_AVI               0x300a
#define MTP_FORMAT_MPEG              0x300b
#define MTP_FORMAT_ASF               0x300c
#define MTP_FORMAT_QT                0x300d
#define MTP_FORMAT_XML               0x300e
#define MTP_FORMAT_AAC               0x300f
#define MTP_FORMAT_FLAC              0x3010
#define MTP_FORMAT_MPEG4             0x3011
#define MTP_FORMAT_MP2               0x3012
#define MTP_FORMAT_3GP               0x3013
#define MTP_FORMAT_WMV               0xb981
#define MTP_FORMAT_EXIF_JPEG         0x3801
#define MTP_FORMAT_TIFF_EP           0x3802
#define MTP_FORMAT_FLASHPIX          0x3803
#define MTP_FORMAT_BMP               0x3804
#define MTP_FORMAT_CIFF              0x3805
#define MTP_FORMAT_TIFF              0x3806
#define MTP_FORMAT_GIF               0x3807
#define MTP_FORMAT_JFIF              0x3808
#define MTP_FORMAT_PCD               0x3809
#define MTP_FORMAT_PICT              0x380a
#define MTP_FORMAT_PNG               0x380b
#define MTP_FORMAT_JP2               0x380f
#define MTP_FORMAT_JPX               0x3810
#define MTP_FORMAT_JPEG              MTP_FORMAT_EXIF_JPEG

#define MTP_STORAGE_ID_DEFAULT          0x00010001
#define MTP_STORAGE_TYPE_REMOVABLE      0x0002
#define MTP_STORAGE_TYPE_FIXED          0x0003
#define MTP_STORAGE_FILESYSTEM_GENERIC  0x0000
#define MTP_STORAGE_FILESYSTEM_DCF      0x0001

#define MTP_USB_CLASS_STILL_IMAGE    0x06
#define MTP_USB_SUBCLASS             0x01
#define MTP_USB_PROTOCOL             0x01

#define USB_PTPREQUEST_CANCELIO      0x64
#define USB_PTPREQUEST_GETEVENT      0x65
#define USB_PTPREQUEST_RESET         0x66
#define USB_PTPREQUEST_GETSTATUS     0x67
#define USB_PTPREQUEST_CANCELIO_SIZE 6
#define USB_PTPREQUEST_GETSTATUS_SIZE 4

struct mtp_object_info {
    u32 storage_id;
    u16 format;
    u16 protection_status;
    u32 compressed_size;
    u16 thumb_format;
    u32 thumb_size;
    u32 thumb_width;
    u32 thumb_height;
    u32 image_width;
    u32 image_height;
    u32 image_depth;
    u32 parent;
    u16 association_type;
    u32 association_desc;
    u32 sequence_number;
    char filename[MTP_MAX_STRING];
    char date_created[MTP_MAX_STRING];
    char date_modified[MTP_MAX_STRING];
};

struct mtp_object_ops {
    int (*get_info)(void *ctx, u32 handle, struct mtp_object_info *info_out);
    int (*get_num)(void *ctx, u32 parent, u32 format, u32 *count_out);
    int (*get_handles)(void *ctx, u32 parent, u32 format, u32 *handles_out,
                       u32 max_handles, u32 *count_out);
    int (*read)(void *ctx, u32 handle, u64 offset, void *buf_out, u32 len);
    /**
     * @brief Write exactly @p len bytes at @p offset.
     * @return @p len on success, or a negative errno value on failure.
     *         Partial writes are reported as errors.
     */
    int (*write)(void *ctx, u32 handle, u64 offset, const void *buf, u32 len);
    int (*sync)(void *ctx, u32 handle);
    void (*abort)(void *ctx);
    int (*create)(void *ctx, u32 parent, const struct mtp_object_info *info,
                  u32 *handle_out);
    int (*delete)(void *ctx, u32 handle);
    int (*rename)(void *ctx, u32 handle, const char *name);
};

struct mtp_storage_info {
    u32 storage_id;
    u16 storage_type;
    u16 filesystem_type;
    u64 capacity;
    u64 free_space;
    u32 free_objects;
    char description[MTP_MAX_STRING];
    char volume_label[MTP_MAX_STRING];
};

struct mtp_storage_ops {
    int (*get_info)(void *ctx, struct mtp_storage_info *info_out);
    const struct mtp_object_ops *objects;
    void *ctx;
};

struct mtp_event {
    u16 code;
    u32 transaction_id;
    u32 params[MTP_MAX_PARAMS];
    u8 num_params;
};

typedef int (*mtp_event_send_t)(void *ctx, const struct mtp_event *event);

struct mtp_config {
    const char *serialnumber;
    const char *manufacturer;
    const char *product;
    const char *version;
    struct mtp_storage_ops *storage;
    /** Number of storage backends. The current implementation requires 1. */
    unsigned int storage_count;
    mtp_event_send_t event_send;
    void *event_ctx;
    connect_callback_t connect_cb;
};

int gadget_mtp_init(const struct gadget_id *id, struct mtp_config *config);
void gadget_mtp_cleanup(void);

#endif /* CONFIG_USB_GADGET_MTP */

#endif /* IM_GADGET_MTP_H */
