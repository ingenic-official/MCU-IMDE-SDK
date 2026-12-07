#ifndef IM_DFS_ELM_H
#define IM_DFS_ELM_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the Elm FatFs backend with the DFS core.
 *
 * @return IM_OK on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call this during filesystem initialization before mounting Elm FatFs
 *       volumes. It is not intended for interrupt context and should not be
 *       called concurrently with DFS mount or unmount operations.
 */
int elm_init(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_DFS_ELM_H */
