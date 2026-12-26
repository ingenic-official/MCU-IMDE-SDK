/** @file ai_assistant_backend_selection.c
 * @brief Select the backend operations for the AI assistant service.
 *
 * Each cloud provider supplies an adapter that implements the backend
 * operations. Add its condition and operations table here when a new provider
 * is enabled.
 */
#include <stddef.h>

#include "im_config.h"
#include "adapters/backend/ai_assistant_backend.h"

#ifdef CONFIG_COMPONENT_ALIYUN_SDK
#include "adapters/backend/aliyun_adapter.h"
#endif

/** @brief Return the operations table for the enabled cloud provider. */
const ai_assistant_backend_ops_t *ai_assistant_backend_default(void)
{
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
    return &ai_aliyun_backend;
#else
    /* No cloud provider is enabled; the service reports itself as unavailable. */
    return NULL;
#endif
}
