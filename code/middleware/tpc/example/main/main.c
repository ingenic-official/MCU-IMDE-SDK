#include "im_tpc_example.h"

#include "im_log.h"

#ifndef IM_TPC_EXAMPLE_SELECTION
#define IM_TPC_EXAMPLE_SELECTION IM_TPC_EXAMPLE_MULTI_PRINT
#endif

#ifndef IM_TPC_EXAMPLE_USE_CPM
#define IM_TPC_EXAMPLE_USE_CPM 0
#endif
#ifndef IM_TPC_EXAMPLE_TPC_CLK_HZ
#define IM_TPC_EXAMPLE_TPC_CLK_HZ 500000000U
#endif
#ifndef IM_TPC_EXAMPLE_TPC_CLK_PARENT_SEL
#define IM_TPC_EXAMPLE_TPC_CLK_PARENT_SEL 2
#endif
#ifndef IM_TPC_EXAMPLE_GPIO_INIT
#define IM_TPC_EXAMPLE_GPIO_INIT 0
#endif
#ifndef IM_TPC_EXAMPLE_FPGA_CTRL_HIGH
#define IM_TPC_EXAMPLE_FPGA_CTRL_HIGH 0
#endif

#if IM_TPC_EXAMPLE_USE_CPM
#include "im_tpc_example_cpm.h"
#endif
#if IM_TPC_EXAMPLE_GPIO_INIT || IM_TPC_EXAMPLE_FPGA_CTRL_HIGH
#include "im_tpc_example_gpio.h"
#endif

static const char *im_tpc_example_name(im_tpc_example_id_t selection)
{
    switch (selection) {
    case IM_TPC_EXAMPLE_SINGLE_PRINT:
        return "single_print";
    case IM_TPC_EXAMPLE_MULTI_PRINT:
        return "multi_print";
    case IM_TPC_EXAMPLE_SINGLE_PRINT_NON_ALIGN:
        return "auto_non_align";
    case IM_TPC_EXAMPLE_SINGLE_PRINT_ALIGN:
        return "auto_align";
    default:
        return "invalid";
    }
}

int main(void)
{
    error_code_t ret;
    im_tpc_example_id_t selection =
        (im_tpc_example_id_t)IM_TPC_EXAMPLE_SELECTION;

    if ((uint32_t)selection >= (uint32_t)IM_TPC_EXAMPLE_COUNT) {
        IM_LOGE("TPC MID example: invalid selection=%lu",
                (unsigned long)selection);
        return (int)IM_ERR_INVALID_PARAM;
    }

    IM_LOGI("TPC MID example: selection=%s platform=%s",
            im_tpc_example_name(selection),
            IM_TPC_EXAMPLE_USE_CPM ? "CPM" : "FPGA/external-clock");
#if IM_TPC_EXAMPLE_USE_CPM
    IM_TPC_EXAMPLE_CPM_CLOCK_CONFIG_OR_RETURN(
        "TPC MID example",
        IM_TPC_EXAMPLE_TPC_CLK_PARENT_SEL,
        IM_TPC_EXAMPLE_TPC_CLK_HZ);
#endif
#if IM_TPC_EXAMPLE_FPGA_CTRL_HIGH
    ret = im_tpc_example_fpga_ctrl_init();
    if (ret != IM_OK) {
        IM_LOGE("TPC MID example: FPGA control GPIO init failed ret=%d",
                (int)ret);
        return (int)ret;
    }
#endif
#if IM_TPC_EXAMPLE_GPIO_INIT
    ret = im_tpc_example_gpio_init();
    if (ret != IM_OK) {
        IM_LOGE("TPC MID example: TPC GPIO init failed ret=%d", (int)ret);
        return (int)ret;
    }
#endif

    switch (selection) {
    case IM_TPC_EXAMPLE_SINGLE_PRINT:
        ret = im_tpc_example_single_print_run();
        break;
    case IM_TPC_EXAMPLE_MULTI_PRINT:
        ret = im_tpc_example_multi_print_run();
        break;
    case IM_TPC_EXAMPLE_SINGLE_PRINT_NON_ALIGN:
        ret = im_tpc_example_single_print_non_align_run();
        break;
    case IM_TPC_EXAMPLE_SINGLE_PRINT_ALIGN:
        ret = im_tpc_example_single_print_align_run();
        break;
    default:
        ret = IM_ERR_INVALID_PARAM;
        break;
    }

    if (ret == IM_OK) {
        IM_LOGI("TPC MID example: %s completed successfully, passed",
                im_tpc_example_name(selection));
    } else {
        IM_LOGE("TPC MID example: %s failed ret=%d",
                im_tpc_example_name(selection), (int)ret);
    }
    return (int)ret;
}
