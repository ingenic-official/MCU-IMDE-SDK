/* Copyright (C) 2026 SeekwaveTech */

/**
 * @title SDP Server
 *
 */

#ifndef SDP_H
#define SDP_H

#include <stdint.h>
#include "btstack_linked_list.h"

#include "btstack_config.h"

#if defined __cplusplus
extern "C" {
#endif
    
typedef struct {
    // linked list - assert: first field
    swtbt_stack_linked_item_t   item;

    uint32_t        service_record_handle;
    uint8_t *       service_record;
} service_record_item_t;

int sdp_handle_service_search_request(uint8_t * packet, uint16_t remote_mtu);
int sdp_handle_service_attribute_request(uint8_t * packet, uint16_t remote_mtu);
int sdp_handle_service_search_attribute_request(uint8_t * packet, uint16_t remote_mtu);

/* API_START */

/** 
 * @brief Set up SDP Server.
 */
void sdp_init(void);

/**
 * @brief Register Service Record with database using ServiceRecordHandle stored in record
 * @pre AttributeIDs are in ascending order
 * @pre ServiceRecordHandle is first attribute and valid
 * @param record is not copied!
 * @result status
 */
uint8_t sdp_register_service(const uint8_t * record);

/** 
 * @brief Unregister service record internally.
 */
void sdp_unregister_service(uint32_t service_record_handle);

/**
 * @brief gets service record handle from record
 * @resutl service record handle or 0
 */
uint32_t sdp_get_service_record_handle(const uint8_t * record);

/**
 * @brief Finds an unused valid service record handle
 * @result handle
 */
uint32_t sdp_create_service_record_handle(void);

/**
 * @brief gets record for handle
 * @result record
 */

uint8_t * sdp_get_record_for_handle(uint32_t handle);

/**
 * @brief De-Init SDP Server
 */
void sdp_deinit(void);

/* API_END */

#ifdef ENABLE_TESTING_SUPPORT
void sdp_server_set_single_record_response(bool enabled);
#endif


#if defined __cplusplus
}
#endif
#endif // SDP_H
