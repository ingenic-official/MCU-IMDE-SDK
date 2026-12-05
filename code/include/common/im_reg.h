/**
 * @file im_reg.h
 * @brief Common register access qualifiers for memory-mapped peripheral layouts.
 */
#ifndef IM_REG_H
#define IM_REG_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef __I
/** @brief Read-only volatile register qualifier. */
#define __I  volatile const
#endif

#ifndef __O
/** @brief Write-only volatile register qualifier. */
#define __O  volatile
#endif

#ifndef __IO
/** @brief Read-write volatile register qualifier. */
#define __IO volatile
#endif

#ifdef __cplusplus
}
#endif

#endif /* IM_REG_H */
