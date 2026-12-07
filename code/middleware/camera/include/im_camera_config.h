/**
 * @file im_camera_config.h
 * @brief Internal VIC camera config validation and HAL config conversion APIs.
 */
#ifndef IM_CAMERA_CONFIG_H
#define IM_CAMERA_CONFIG_H

#include "im_camera_device.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether camera sensor attributes are usable.
 * @param sensor_attr Sensor attributes to inspect. May be NULL.
 * @return true when sensor_attr is valid for capture, otherwise false.
 */
bool camera_sensor_attr_is_valid(const camera_sensor_attr_t *sensor_attr);

/**
 * @brief Read static sensor attributes.
 * @param sensor_ops Sensor callbacks to query.
 * @param sensor_attr_out Output sensor attributes. Must not be NULL.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_prepare_sensor_attr(const camera_sensor_ops_t *sensor_ops,
                                        camera_sensor_attr_t *sensor_attr_out);

#if defined(CONFIG_DRIVER_CSI)
/**
 * @brief Build CSI and D-PHY RX configs for a MIPI receiver.
 * @param mipi MIPI input config.
 * @param csi_config_out Output CSI config. Must not be NULL.
 * @param dphy_rx_config_out Output D-PHY config. Must not be NULL.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_prepare_mipi_rx_config(const camera_mipi_input_config_t *mipi,
                                           hal_csi_config_t *csi_config_out,
                                           hal_dphy_rx_mipi_config_t *dphy_rx_config_out);
#endif

/**
 * @brief Configure RESP interrupt routing for one camera instance.
 * @param dev Camera device object.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_configure_resp(camera_device_t *dev);

/**
 * @brief Handle one camera IRQ.
 * @param irq_id IRQ number.
 * @param user_ctx Camera device pointer passed at IRQ registration time.
 */
void camera_irq_handler(uint32_t irq_id, void *user_ctx);

/**
 * @brief Build frame, sensor-path, and ISP pipeline configs.
 * @param sensor_attr Sensor attributes.
 * @param output_pixel_format Requested format written to the application buffer.
 * @param format_out Output format context. Must not be NULL.
 * @param sensor_path_out Output sensor-path config. Must not be NULL.
 * @param isp_pipeline_out Output ISP pipeline config. Must not be NULL.
 * @return IM_OK on success, or an error code.
 */
error_code_t camera_prepare_config(const camera_sensor_attr_t *sensor_attr,
                                   camera_pixel_format_t output_pixel_format,
                                   camera_format_context_t *format_out,
                                   camera_sensor_path_config_t *sensor_path_out,
                                   camera_isp_pipeline_config_t *isp_pipeline_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_CAMERA_CONFIG_H */
