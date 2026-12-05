/**
 * @file im_can_protocol.h
 * @brief Internal CAN middleware protocol conversion and bit-timing helpers.
 *
 * @details
 * This private header contains protocol-oriented helpers shared by the CAN
 * middleware implementation. It converts payload lengths and DLC values,
 * validates and prepares application frames, validates HAL bit-timing fields,
 * and looks up predefined timing-table entries. It does not access CAN
 * registers or acquire hardware resources.
 */
#ifndef IM_CAN_PROTOCOL_H
#define IM_CAN_PROTOCOL_H

#include "im_can.h"

/**
 * @brief Get the receive status returned when no frame arrives before timeout.
 * @param timeout_ms Receive timeout supplied by the caller, in milliseconds.
 * @return IM_ERR_NOT_READY when @p timeout_ms is IM_TIMEOUT_NO_WAIT_MS;
 *         otherwise IM_ERR_TIMEOUT.
 */
error_code_t im_can_receive_timeout_status_get(uint32_t timeout_ms);

/**
 * @brief Validate the encoded nominal and data bit-timing fields.
 * @param timing HAL bit-timing fields to validate.
 * @return true when every field is within the supported CAN HAL range and
 *         each SJW does not exceed its corresponding TSEG2; otherwise false.
 */
bool im_can_protocol_timing_is_valid(const hal_can_timing_t *timing);

/**
 * @brief Convert a CAN payload length to its DLC encoding.
 * @param len Requested payload length in bytes.
 * @return DLC value from 0 through 15, or an internal invalid-DLC sentinel
 *         when @p len exceeds IM_CAN_MAX_DATA_LEN.
 * @note A non-canonical CAN FD length maps to the DLC for the next valid wire
 *       length.
 */
uint32_t im_can_protocol_len_to_dlc(uint32_t len);

/**
 * @brief Convert a DLC encoding to its payload length.
 * @param dlc DLC value to decode.
 * @param is_fd true to use CAN FD mapping; false to use Classic CAN mapping.
 * @return Payload length in bytes. A DLC greater than 15 returns an internal
 *         invalid-DLC sentinel. Classic CAN DLC values from 9 through 15
 *         return the maximum 8-byte payload length.
 */
uint32_t im_can_protocol_dlc_to_len(uint32_t dlc, bool is_fd);

/**
 * @brief Check whether a payload length is a valid canonical wire length.
 * @param len Payload length in bytes.
 * @param is_fd true for CAN FD; false for Classic CAN.
 * @return true when @p len is valid for the selected frame format; otherwise
 *         false.
 */
bool im_can_protocol_frame_len_is_valid(uint32_t len, bool is_fd);

/**
 * @brief Validate an application frame and prepare its wire representation.
 * @param frame Application frame to validate.
 * @param prepared_out Output frame prepared for middleware encoding.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM when a pointer,
 *         identifier, flag combination, remote-frame request, or payload
 *         length is invalid.
 * @note A non-canonical CAN FD data length from 0 through 64 bytes is rounded
 *       up to the next valid wire length, and the added payload bytes are
 *       initialized to zero.
 */
error_code_t im_can_protocol_frame_prepare(const im_can_frame_t *frame,
                                           im_can_frame_t *prepared_out);

/**
 * @brief Look up predefined HAL bit timing for a module-clock/bitrate pair.
 * @param module_clock_hz Effective CAN module clock in Hz.
 * @param nominal_bitrate Requested arbitration/nominal bitrate in bit/s.
 * @param data_bitrate Requested CAN FD data bitrate in bit/s; ignored when
 *        @p fd_enable is false.
 * @param fd_enable true to request CAN FD nominal/data timing; false to
 *        request Classic CAN timing.
 * @param timing_out Output HAL bit-timing fields.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when a required input is
 *         NULL or zero, or IM_ERR_UNSUPPORTED when the module-clock/bitrate
 *         combination is absent from the timing table.
 */
error_code_t im_can_protocol_timing_table_lookup(uint32_t module_clock_hz,
                                                 uint32_t nominal_bitrate,
                                                 uint32_t data_bitrate,
                                                 bool fd_enable,
                                                 hal_can_timing_t *timing_out);

#endif /* IM_CAN_PROTOCOL_H */
