#ifndef BTSTACK_MAIN_H
#define BTSTACK_MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*swtbt_stack_main_app_init_fn)(void);

/*
 * BTstack host-thread entry: init stack, optional app hook, then run loop.
 * Call from the host task only; swtbt_stack_run_loop_execute() does not return.
 */
void swtbt_stack_main(swtbt_stack_main_app_init_fn app_init);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_MAIN_H */
