#include <stdint.h>
#include "im_log.h"
#include "nand_boot_scan.h"

int main(void)
{
    uint32_t dropped_before = im_log_get_dropped_count();
    uint32_t rom_qualified = 0U;
    uint32_t spl_skipped = 0U;
    uint32_t i, smp;
    int result = -1;

    IM_LOGI("NAND_BOOT_SCAN_V1 stages=ROM_SINGLE_LINE,SPL_QUAD_DMA parent=APLL792MHz sclk=APLL/(2*divider) dividers=%lu",
            (unsigned long)g_nand_boot_frequency_count);
    IM_LOGI("Filter rule: SPL four-line DMA scans run only where ROM single-line result is P; all maps contain P/F only.");

    if (nand_rom_scan_stage() != 0) {
        IM_LOGE("NAND_BOOT_SCAN_ABORT stage=ROM; SPL stage skipped");
        goto out;
    }

    for (i = 0U; i < g_nand_boot_frequency_count; ++i) {
        for (smp = 0U; smp < 32U; ++smp) {
            if (g_nand_rom_qualified_map[i][smp] == 'P') {
                ++rom_qualified;
            } else {
                ++spl_skipped;
            }
        }
    }

    if (nand_spl_scan_stage() != 0) {
        IM_LOGE("NAND_BOOT_SCAN_ABORT stage=SPL; do not use partial results");
        goto out;
    }

    IM_LOGI("SCAN_END result=PASS rom_results=%lu rom_failed=%lu rom_fallbacks=%lu rom_recoveries=%lu rom_controls=%lu rom_qualified_smps=%lu spl_results=%lu spl_failed=%lu spl_controls=%lu spl_skipped_by_rom=%lu",
            (unsigned long)g_nand_rom_results,
            (unsigned long)g_nand_rom_failed,
            (unsigned long)g_nand_rom_fallbacks,
            (unsigned long)g_nand_rom_recoveries,
            (unsigned long)g_nand_rom_controls,
            (unsigned long)rom_qualified,
            (unsigned long)g_nand_spl_results,
            (unsigned long)g_nand_spl_failed,
            (unsigned long)g_nand_spl_controls,
            (unsigned long)spl_skipped);

    if (im_log_flush() != IM_OK ||
        im_log_get_dropped_count() != dropped_before) {
        IM_LOGE("NAND_BOOT_SCAN_ABORT reason=log_loss_or_flush_error");
        (void)im_log_flush();
        goto out;
    }

    IM_LOGI("LOG_HEALTH dropped=0");
    if (im_log_flush() != IM_OK ||
        im_log_get_dropped_count() != dropped_before) {
        IM_LOGE("NAND_BOOT_SCAN_ABORT reason=log_loss_or_flush_error");
        (void)im_log_flush();
        goto out;
    }

    IM_LOGI("NAND_BOOT_SCAN COMPLETE");
    if (im_log_flush() != IM_OK) {
        goto out;
    }
    result = 0;

out:
    return result;
}