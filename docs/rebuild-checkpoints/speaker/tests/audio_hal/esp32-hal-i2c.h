#pragma once
#include "esp_types.h"
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
esp_err_t i2cInit(uint8_t,int8_t,int8_t,uint32_t);
esp_err_t i2cDeinit(uint8_t);
bool i2cIsInit(uint8_t);
esp_err_t i2cWrite(uint8_t,uint16_t,const uint8_t*,size_t,uint32_t);
esp_err_t i2cWriteReadNonStop(uint8_t,uint16_t,const uint8_t*,size_t,uint8_t*,size_t,uint32_t,size_t*);
#ifdef __cplusplus
}
#endif
