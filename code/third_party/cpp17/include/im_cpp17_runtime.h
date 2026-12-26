#ifndef IM_CPP17_RUNTIME_H
#define IM_CPP17_RUNTIME_H

#ifdef __cplusplus
extern "C" {
#endif

/* Startup hook: call once, after platform initialization and before the app. */
void imde_cpp17_init(void);

#ifdef __cplusplus
}
#endif

#endif
