#pragma once
#include <stdint.h>
#include <stdio.h>
#define BIT(n) (1U<<(n))
#define pdMS_TO_TICKS(ms) (ms)
#ifdef __cplusplus
extern "C" {
#endif
void vTaskDelay(uint32_t ticks);
#ifdef __cplusplus
}
#endif
