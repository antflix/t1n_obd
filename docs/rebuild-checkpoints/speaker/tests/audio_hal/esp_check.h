#pragma once
#include <assert.h>
#include "esp_err.h"
#define ESP_RETURN_ON_ERROR(call,...) do {esp_err_t err_=(call);if(err_!=ESP_OK)return err_;}while(0)
#define ESP_RETURN_ON_FALSE(test,err,...) do {if(!(test))return err;}while(0)
#define ESP_ERROR_CHECK(call) assert((call)==ESP_OK)
