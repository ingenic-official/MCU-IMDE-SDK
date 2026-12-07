#ifndef _MICROPYTHON_APP_H_
#define _MICROPYTHON_APP_H_

/* Return the task-start result; storage/camera setup runs asynchronously. */
int app_micropython(void);

/* Register hardware preparation and try optional application storage setup. */
int micropython_platform_init(void);

int micropython_shell_register(void);

#endif /* _MICROPYTHON_APP_H_ */
