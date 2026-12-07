#include "im_error.h"
#include "im_log.h"
#include "stacktrace.h"

static uint32_t __attribute__((noinline))
example_stacktrace_leaf(uint32_t value)
{
    volatile uint32_t local_value = value ^ 0x13579BDFU;

    IM_LOGI("Stacktrace example: leaf local=0x%08x",
            (unsigned int)local_value);
    dump_stack();

    return local_value;
}

static uint32_t __attribute__((noinline))
example_stacktrace_middle(uint32_t value)
{
    volatile uint32_t local_value = value + 0x10203U;
    uint32_t leaf_value;

    leaf_value = example_stacktrace_leaf(local_value);
    return leaf_value ^ 0x55AA55AAU;
}

static uint32_t __attribute__((noinline))
example_stacktrace_entry(uint32_t seed)
{
    volatile uint32_t local_value = seed ^ 0xA5A55A5AU;
    uint32_t middle_value;

    middle_value = example_stacktrace_middle(local_value);
    return middle_value + 1U;
}

error_code_t example_stacktrace_run(void)
{
    uint32_t result;

    IM_LOGI("Stacktrace example: begin");
    result = example_stacktrace_entry(0x2468ACE0U);
    IM_LOGI("Stacktrace example: done result=0x%08x", (unsigned int)result);

    return IM_OK;
}
