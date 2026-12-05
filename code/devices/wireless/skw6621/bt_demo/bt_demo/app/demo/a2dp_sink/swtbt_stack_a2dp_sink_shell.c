/*
 * Shell commands for the A2DP Sink demo.
 */

#include "shell_macro.h"
#include "swtbt_stack_a2dp_sink.h"

static BT_CMD_SIG(cmd_swtbt_stack_a2dp_sink)
{
    (void)argc;
    (void)argv;
    swtbt_stack_a2dp_sink_status();
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_a2dp_sink, swtbt_stack_a2dp_sink, "status",
              "A2DP Sink state and PWMA playback counters");

void cmd_swtbt_stack_a2dp_sink_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_a2dp_sink, swtbt_stack_a2dp_sink, "status",
                "A2DP Sink state and PWMA playback counters");
}
