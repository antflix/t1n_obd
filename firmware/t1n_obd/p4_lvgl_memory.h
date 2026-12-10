#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
// One bounded arena, reserved and checked before lv_init().
void *t1n_lvgl_pool_alloc(size_t size);
// 0 unavailable, 1 PSRAM, 2 internal RAM.
int t1n_lvgl_pool_location(void);
// Trend trace storage: PSRAM only; NULL when unavailable.
void *t1n_trace_alloc(size_t size);
#ifdef __cplusplus
}
#endif
