#ifndef NAND_SPL_SCAN_READER_CDT_H
#define NAND_SPL_SCAN_READER_CDT_H
#include "scan_reader.h"
/* CDT source is byte-identical to the SPL experimental reader. It includes
 * scan_reader.c, so compile exactly one reader translation unit. */
#define SS_GLB_CDT_DMA (SS_GLB_DMA | (1U << 14U))
int ss_cdt_prepare(void);
int ss_read_cdt(const ss_geometry_t *g,uint32_t offset,uint32_t bytes,
                uint32_t *dst,enum ss_engine engine,ss_trace_t *trace);
#endif
