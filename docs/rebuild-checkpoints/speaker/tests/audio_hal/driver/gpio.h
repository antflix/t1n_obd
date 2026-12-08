#pragma once
#include "esp_err.h"
typedef int gpio_num_t;
#define GPIO_NUM_53 53
#define GPIO_MODE_OUTPUT 1
#ifdef __cplusplus
extern "C" {
#endif
esp_err_t gpio_set_level(gpio_num_t,int);
esp_err_t gpio_set_direction(gpio_num_t,int);
#ifdef __cplusplus
}
#endif
