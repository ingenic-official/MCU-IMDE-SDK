#ifndef NAND_BOOT_SCAN_H
#define NAND_BOOT_SCAN_H

#include <stdint.h>

/* Unified scanner clock model. SFC SCLK is APLL / 2 / divider. */
#define NAND_BOOT_PARENT_HZ 792000000U
#define NAND_BOOT_SCAN_MAX_FREQUENCIES 16U

#ifndef NAND_BOOT_SCAN_DIVIDERS
#define NAND_BOOT_SCAN_DIVIDERS 20,8,5,4,3
#endif

#ifndef ROM_SCAN_PASSES
#define ROM_SCAN_PASSES 2U
#endif
#ifndef ROM_SCAN_ROUNDS
#define ROM_SCAN_ROUNDS 3U
#endif
#ifndef SPL_SCAN_PASSES
#define SPL_SCAN_PASSES ROM_SCAN_PASSES
#endif
#ifndef SPL_SCAN_ROUNDS
#define SPL_SCAN_ROUNDS ROM_SCAN_ROUNDS
#endif

/* ROM qualification is shared with the SPL stage: only an all-pass P may
 * trigger the corresponding four-line DMA scan. F includes ROM fallback. */
extern const uint32_t g_nand_boot_dividers[];
extern const uint32_t g_nand_boot_frequency_count;
extern char g_nand_rom_qualified_map[][33];
extern uint32_t g_nand_rom_results;
extern uint32_t g_nand_rom_failed;
extern uint32_t g_nand_rom_fallbacks;
extern uint32_t g_nand_rom_recoveries;
extern uint32_t g_nand_rom_controls;
extern uint32_t g_nand_spl_results;
extern uint32_t g_nand_spl_failed;
extern uint32_t g_nand_spl_controls;

/* Timings from fully passing ROM points only. The final SPL summary reports
 * both stages for every joint-qualified SMP, without recommending a setting. */
typedef struct {
    uint32_t samples;
    uint32_t read_sum_us;
} nand_rom_timing_t;
extern nand_rom_timing_t g_nand_rom_timing[][32];
extern uint32_t g_nand_rom_bytes_per_round;

/* The two-stage qualification contract uses only P/F. Any ROM value other
 * than a fully qualified P is excluded from the expensive SPL DMA sweep. */
static inline int nand_boot_scan_spl_eligible(char rom_result)
{
    return rom_result=='P';
}

static inline char nand_boot_scan_joint_result(char rom_result,char spl_result)
{
    return rom_result=='P' && spl_result=='P' ? 'P' : 'F';
}

int nand_rom_scan_stage(void);
int nand_spl_scan_stage(void);

#endif
