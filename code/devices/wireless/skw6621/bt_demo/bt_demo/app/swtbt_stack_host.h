#ifndef BTSTACK_HOST_H
#define BTSTACK_HOST_H

#ifdef __cplusplus
extern "C" {
#endif

void swtbt_stack_app_start(void);

/* Existing firmware entry point; delegates to the implementation above. */
void btstack_app_start(void);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_HOST_H */
