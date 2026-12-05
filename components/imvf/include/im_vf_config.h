#ifndef IM_VF_CONFIG_H
#define IM_VF_CONFIG_H

#include <stdint.h>

/*
 * im_vf SDK static configuration.
 *
 * Feature switches are taken directly from CONFIG_IMVF_ENABLE_* in the
 * generated include/config.h. This header only keeps fixed SDK limits and
 * defaults that are not product feature toggles.
 */

#ifndef IM_VF_CFG_MAX_CAMERAS
#define IM_VF_CFG_MAX_CAMERAS 2
#endif

/* Logical processing streams and physical cameras are intentionally separate. */
#ifndef IM_VF_CFG_MAX_STREAMS
#define IM_VF_CFG_MAX_STREAMS IM_VF_CFG_MAX_CAMERAS
#endif

#ifndef IM_VF_CFG_MAX_DISPLAYS
#define IM_VF_CFG_MAX_DISPLAYS 2
#endif


#ifndef IM_VF_CFG_MAX_SUBSCRIBERS
#define IM_VF_CFG_MAX_SUBSCRIBERS 8
#endif

#ifndef IM_VF_CFG_MAX_FRAME_TYPES
#define IM_VF_CFG_MAX_FRAME_TYPES 4
#endif

#ifndef IM_VF_CFG_MAX_LAYERS
#define IM_VF_CFG_MAX_LAYERS 4
#endif

#ifndef IM_VF_CFG_MAX_NAME_LEN
#define IM_VF_CFG_MAX_NAME_LEN 24
#endif

#ifndef IM_VF_CFG_POOL_ALIGN
#define IM_VF_CFG_POOL_ALIGN 256
#endif

/* Must match the IPU DMA requirements of the linked platform driver. */
#ifndef IM_VF_IPU_DMA_ALIGN
#define IM_VF_IPU_DMA_ALIGN 64U
#endif

/* JPEG DMA alignment is supplied by the linked JPEG driver. */
#ifndef IM_VF_JPEGE_DMA_ALIGN
#define IM_VF_JPEGE_DMA_ALIGN 256U
#endif

#if (IM_VF_JPEGE_DMA_ALIGN == 0U) || \
    ((IM_VF_JPEGE_DMA_ALIGN & (IM_VF_JPEGE_DMA_ALIGN - 1U)) != 0U)
#error "IM_VF_JPEGE_DMA_ALIGN must be a power of two"
#endif

#if (IM_VF_IPU_DMA_ALIGN == 0U) || \
    ((IM_VF_IPU_DMA_ALIGN & (IM_VF_IPU_DMA_ALIGN - 1U)) != 0U)
#error "IM_VF_IPU_DMA_ALIGN must be a power of two"
#endif

#if IM_VF_IPU_DMA_ALIGN > IM_VF_CFG_POOL_ALIGN
#error "IM_VF_IPU_DMA_ALIGN exceeds IM_VF_CFG_POOL_ALIGN"
#endif

#define IM_VF_ALIGN_UP(value, align) \
    ((((uint32_t)(value) + (uint32_t)(align) - 1U) / \
      (uint32_t)(align)) * (uint32_t)(align))

#ifndef IM_VF_CFG_I2D_POOL_DEPTH
#define IM_VF_CFG_I2D_POOL_DEPTH 2
#endif

#ifndef IM_VF_CFG_I2D_POOL_WAIT_MS
#define IM_VF_CFG_I2D_POOL_WAIT_MS 400
#endif

#ifndef IM_VF_CFG_SCALER_POOL_DEPTH
#define IM_VF_CFG_SCALER_POOL_DEPTH 2
#endif

/* Zero lets the new SDK use its built-in scaler timeout. */
#ifndef IM_VF_CFG_SCALER_TIMEOUT_MS
#define IM_VF_CFG_SCALER_TIMEOUT_MS 0U
#endif

#ifndef IM_VF_CFG_DISPLAY_POOL_DEPTH
#define IM_VF_CFG_DISPLAY_POOL_DEPTH 2
#endif

/* Name used by both framebuffer adapters. */
#ifndef IM_VF_CFG_DISPLAY_FB_DEVICE_NAME
#define IM_VF_CFG_DISPLAY_FB_DEVICE_NAME "fb0"
#endif

/* Timeout used by the pro SDK IPU adapter. */
#ifndef IM_VF_CFG_IPU_TIMEOUT_MS
#define IM_VF_CFG_IPU_TIMEOUT_MS 1000U
#endif

#ifndef IM_VF_CFG_CAMERA_DESC_DEPTH
#define IM_VF_CFG_CAMERA_DESC_DEPTH 4
#endif

#ifndef IM_VF_CFG_OSD_MAX_UPDATE_BOXES
#define IM_VF_CFG_OSD_MAX_UPDATE_BOXES 32
#endif

#ifndef IM_VF_CFG_OSD_MAX_SOURCES
#define IM_VF_CFG_OSD_MAX_SOURCES 8U
#endif

#if IM_VF_CFG_OSD_MAX_SOURCES < 1U || IM_VF_CFG_OSD_MAX_SOURCES > 255U
#error "IM_VF_CFG_OSD_MAX_SOURCES must fit a nonzero source count in uint8_t"
#endif

#if IM_VF_CFG_OSD_MAX_UPDATE_BOXES < 1U || IM_VF_CFG_OSD_MAX_UPDATE_BOXES > 255U
#error "IM_VF_CFG_OSD_MAX_UPDATE_BOXES must fit a nonzero capacity in uint8_t"
#endif

#ifndef IM_VF_CFG_JPEGE_SCRATCH_INITIAL_SIZE
#define IM_VF_CFG_JPEGE_SCRATCH_INITIAL_SIZE 0U
#endif

#ifndef IM_VF_CFG_DEBUG_PATH
#define IM_VF_CFG_DEBUG_PATH "/mscblk1p0"
#endif

#endif /* IM_VF_CONFIG_H */
