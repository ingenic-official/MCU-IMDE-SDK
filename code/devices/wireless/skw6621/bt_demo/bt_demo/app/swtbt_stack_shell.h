#ifndef BTSTACK_SHELL_H
#define BTSTACK_SHELL_H

#ifdef __cplusplus
extern "C" {
#endif

void swtbt_stack_shell_register_all(void);

/* Existing firmware entry point; delegates to the implementation above. */
void btstack_shell_register_all(void);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_SHELL_H */
