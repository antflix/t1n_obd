#pragma once
#include "esp_err.h"
#include "driver/gpio.h"
#include <stddef.h>
#include <stdbool.h>
#define I2S_NUM_0 0
#define I2S_ROLE_MASTER 0
#define I2S_GPIO_UNUSED -1
#define I2S_MCLK_MULTIPLE_256 256
#define I2S_DATA_BIT_WIDTH_16BIT 16
#define I2S_SLOT_MODE_STEREO 2
struct FakeChannel;
typedef struct FakeChannel* i2s_chan_handle_t;
typedef struct {int id,role;unsigned dma_desc_num,dma_frame_num;bool auto_clear;int intr_priority;} i2s_chan_config_t;
typedef struct {unsigned sample_rate_hz,mclk_multiple;} i2s_std_clk_config_t;
typedef struct {int data_bit_width,slot_mode;} i2s_std_slot_config_t;
typedef struct {gpio_num_t mclk,bclk,ws,dout,din;} i2s_std_gpio_config_t;
typedef struct {i2s_std_clk_config_t clk_cfg;i2s_std_slot_config_t slot_cfg;i2s_std_gpio_config_t gpio_cfg;} i2s_std_config_t;
#define I2S_CHANNEL_DEFAULT_CONFIG(id,role) {id,role,6,240,false,0}
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) i2s_std_clk_config_t{rate,256}
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits,mode) i2s_std_slot_config_t{bits,mode}
#ifdef __cplusplus
extern "C" {
#endif
esp_err_t i2s_new_channel(const i2s_chan_config_t*,i2s_chan_handle_t*,i2s_chan_handle_t*);
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t,const i2s_std_config_t*);
esp_err_t i2s_channel_enable(i2s_chan_handle_t);
esp_err_t i2s_channel_disable(i2s_chan_handle_t);
esp_err_t i2s_del_channel(i2s_chan_handle_t);
esp_err_t i2s_channel_write(i2s_chan_handle_t,const void*,size_t,size_t*,uint32_t);
#ifdef __cplusplus
}
#endif
