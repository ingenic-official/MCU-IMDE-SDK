#ifndef __HMI_SERVICE_H__
#define __HMI_SERVICE_H__

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "os/thread.h"

#define THREAD_MAX_DELAY 0xffffffffUL

/* Message types exchanged between UI and service */
typedef enum {
    IM_HMI_TYPE_WIFI,            /* WiFi service */
    IM_HMI_TYPE_TIME_SYNC,       /* Manual time sync */
    IM_HMI_TYPE_FACE,            /* Face service */
    IM_HMI_TYPE_UPGRADE,         /* Upgrade */
    IM_HMI_TYPE_AUDIO_RECORD,    /* Audio record */
    IM_HMI_TYPE_VOICE_ASSISTANT, /* Voice assistant service */
    IM_HMI_TYPE_MULTI_OBJ,       /* Multi-object detection */
    IM_HMI_TYPE_FACE_JPEGINFO,   /* Face capture */
    IM_HMI_TYPE_BLE,             /* BLE service */
    IM_HMI_TYPE_BT,              /* Bluetooth service */
    IM_HMI_TYPE_TTS            /* Text-to-speech */
} im_msg_type_t;

typedef struct {
    im_msg_type_t msg_type;
    uint32_t cmd;
    void *data;                  /* Payload data */
    uint32_t len;                /* Payload length */
    void (*free_cb)(void *data); /* Payload release callback, and the mode selector:
                                    - NULL: the send API copies the payload into an HMI pool block.
                                      The caller keeps ownership of the original and may reuse it
                                      as soon as the send call returns.
                                    - non-NULL: the pointer is passed through. HMI takes ownership
                                      and calls this function after the consumer is done, or
                                      before returning when the send fails. */
} im_hmi_msg_t;

/*
 * HMI payload pool: backing store for payloads copied into the pool (free_cb == NULL). The send API
 * copies the producer's bytes into a fixed-size block here; the block is returned to the
 * pool after the consumer is done. The block memory of the three tiers is requested from
 * the heap as one chunk by im_hmi_payload_pool_init() and then split into the tiers.
 */
#define IM_HMI_POOL_TIERS 3

/** Statistics of one pool tier */
typedef struct {
    uint16_t block_size; /* Bytes per block */
    uint16_t count;      /* Total block count */
    uint16_t used;       /* Blocks currently in use */
    uint16_t peak;       /* Peak blocks in use */
    uint32_t fail;       /* Cumulative allocation failures of this tier */
} im_hmi_pool_stat_t;

/**
 * @brief Allocate one block from the HMI payload pool (internal)
 *
 * Business code should not call this. Pass the payload to the send API with
 * free_cb == NULL and let the send API copy it into the pool.
 *
 * @param size Required bytes
 * @return Block address on success (cache-line aligned, contents zeroed); NULL on failure
 *         (pool not initialised, tier exhausted, or size above the biggest tier, 1120)
 */
void *im_hmi_payload_alloc(uint32_t size);

/**
 * @brief Initialise the HMI payload pool (called once by im_hmi_service_init())
 *
 * The memory of all three tiers is requested from the heap as one single chunk here and
 * then split into the three tiers.
 *
 * ⚠️ Must only be called while no payload is in flight (i.e. at im_hmi_service_init() time);
 *    calling it again at runtime drops the allocated chunk (leak) and marks blocks that
 *    are still in use as free.
 */
void im_hmi_payload_pool_init(void);

/**
 * @brief Read the per-tier statistics of the pool (for debugging)
 * @param out       Output array, at least max_tiers entries
 * @param max_tiers Maximum number of tiers to write
 * @return Number of tiers actually written
 */
int im_hmi_payload_pool_stat(im_hmi_pool_stat_t *out, int max_tiers);

// Message handler types
typedef void (*im_hmi_ui_msg_handler_t)(const im_hmi_msg_t *msg);
typedef void (*im_hmi_service_msg_handler_t)(const im_hmi_msg_t *msg);

// Message handler registry entry
typedef struct im_hmi_msg_handler_reg {
    uint32_t msg_type;                      // Message type
    im_hmi_ui_msg_handler_t ui_handler;     // Handler on the UI side
    im_hmi_service_msg_handler_t service_handler; // Handler on the service side
    char name[32];                          // Business name (for debugging)
} im_hmi_msg_handler_reg_t;

/**
 * @brief Register a UI-side message handler
 * @param msg_type Message type
 * @param handler Handler function
 * @param name Business name (for debugging)
 * @return 0 on success, -1 on failure
 */
int im_hmi_register_ui_handler(uint32_t msg_type, im_hmi_ui_msg_handler_t handler, const char *name);

/**
 * @brief Register a service-side message handler
 * @param msg_type Message type
 * @param handler Handler function
 * @param name Business name (for debugging)
 * @return 0 on success, -1 on failure
 */
int im_hmi_register_service_handler(uint32_t msg_type, im_hmi_service_msg_handler_t handler, const char *name);

/**
 * @brief Service → UI: send a message (dispatched to the handler registered on the UI side)
 * @param data Message envelope.
 *             - free_cb == NULL: the payload is copied into the HMI pool; the caller keeps
 *               ownership of the original. A payload larger than 1120 bytes or a full pool
 *               rejects the send.
 *             - free_cb != NULL: the pointer is passed through; HMI calls free_cb after
 *               the consumer is done or when the send fails.
 * @return true: queued; false: rejected or failed (queue full / timeout / not initialised).
 *         On a queue failure a payload with a release method has already been returned;
 *         when a payload cannot be copied into the pool the caller still owns the original.
 */
bool im_send_message_to_ui(im_hmi_msg_t data);

/* Try to queue a payload-free notification from task context, without waiting.
 * Returns false if the UI queue is full or not initialized. */
bool im_try_send_ui_notification(im_msg_type_t msg_type, uint32_t cmd);

/**
 * @brief UI → service: send a message (dispatched to the handler registered on the service side)
 * @param msg Message envelope; the free_cb rules are the same as im_send_message_to_ui().
 * @return true: queued; false: rejected or failed.
 */
bool im_send_msg_to_service(im_hmi_msg_t msg);

/**
 * @brief Initialise the HMI service
 */
void im_hmi_service_init(void);

#endif /*__HMI_SERVICE_H__*/
