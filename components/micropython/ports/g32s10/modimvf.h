#ifndef MICROPYTHON_MODIMVF_H
#define MICROPYTHON_MODIMVF_H

#include "im_vf.h"

/* Register a C-owned preparation callback before the VM runs and while the
 * module owns no graph. It receives a zeroed config and returns an IM_VF result.
 * NULL disables automatic graph preparation. The callback stays registered
 * across VM runs; it must not reference objects on the Python GC heap. */
typedef int (*micropython_imvf_prepare_t)(im_vf_graph_cfg_t *cfg);
int micropython_imvf_set_prepare(micropython_imvf_prepare_t prepare);

#ifdef CONFIG_IMVF_ENABLE_CAMERA
/* External callers bind with capture callbacks finished and the VM not running.
 * Bind after graph_init, unbind before graph_deinit. fps is the actual sensor
 * rate (0 if unknown); the current IMVF query API does not expose it. */
int micropython_camera_bind(im_vf_graph_t *graph, unsigned int camera_id,
    unsigned int stream_id, unsigned int fps);
int micropython_camera_unbind(unsigned int camera_id);
#endif

/* Called by micropython_port_run after mp_deinit to release C-owned copies. */
void micropython_imvf_cleanup(void);

#endif
