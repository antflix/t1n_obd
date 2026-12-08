#pragma once
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "FreeRTOS.h"
#include "driver/i2s_std.h"
#include "esp32-hal-i2c.h"
struct FakeChannel {bool configured=false,running=false;int id;std::vector<int16_t> queued;};
namespace fake {
inline bool bus=false,externalBus=false,partialInit=false,shortRead=false;
inline bool touch0=true; // Existing touch controller sentinel, never accessed by HAL.
inline int amp=0,allocations=0,channels=0,nextId=0,writes=0,delays=0;
inline int maxAmplitude=0,writeMode=0; // 1 Busy, 2 short, 3 partial timeout, 4 misaligned.
inline std::map<std::string,int> calls,failOn;
inline std::vector<std::string> trace;
inline uint8_t registers[256]{};
inline bool operation(const char *name){
 trace.emplace_back(name);int n=++calls[name];return failOn[name]==n||failOn[name]==-1;
}
inline void reset(){
 assert(!allocations&&!channels&&!bus);
 externalBus=partialInit=shortRead=false;touch0=true;amp=0;nextId=writes=delays=0;
 maxAmplitude=writeMode=0;calls.clear();failOn.clear();trace.clear();memset(registers,0,sizeof(registers));
}
inline void clean(){assert(amp==0&&!bus&&!channels&&!allocations&&touch0);}
}
extern "C" inline void* fake_calloc(size_t n,size_t s) noexcept {
 if(fake::operation("allocate"))return nullptr;
 void *p=std::calloc(n,s);if(p)fake::allocations++;return p;
}
extern "C" inline void fake_free(void *p) noexcept {if(p){fake::allocations--;std::free(p);}}
extern "C" inline void vTaskDelay(uint32_t ticks){assert(ticks>0&&ticks<=20);fake::delays++;}
extern "C" inline esp_err_t gpio_set_level(gpio_num_t pin,int level){
 assert(pin==53&&(level==0||level==1));
 if(fake::operation(level?"amp-high":"amp-low"))return ESP_FAIL;
 fake::amp=level;return ESP_OK;
}
extern "C" inline esp_err_t gpio_set_direction(gpio_num_t pin,int mode){
 assert(pin==53&&mode==GPIO_MODE_OUTPUT&&fake::amp==0);
 return fake::operation("gpio-direction")?ESP_FAIL:ESP_OK;
}
extern "C" inline bool i2cIsInit(uint8_t bus){assert(bus==1);return fake::bus||fake::externalBus;}
extern "C" inline esp_err_t i2cInit(uint8_t bus,int8_t sda,int8_t scl,uint32_t hz){
 assert(bus==1&&sda==7&&scl==8&&hz==100000&&!fake::bus&&!fake::externalBus);
 if(fake::operation("bus-init")){fake::bus=fake::partialInit;return ESP_FAIL;}
 fake::bus=true;return ESP_OK;
}
extern "C" inline esp_err_t i2cDeinit(uint8_t bus){
 assert(bus==1&&fake::bus&&!fake::externalBus);
 if(fake::operation("bus-deinit"))return ESP_FAIL;
 fake::bus=false;return ESP_OK;
}
extern "C" inline esp_err_t i2cWrite(uint8_t bus,uint16_t addr,const uint8_t *b,size_t n,uint32_t ms){
 assert(bus==1&&addr==0x18&&n==2&&ms==20&&fake::bus&&fake::amp==0);
 if(fake::operation("codec-write"))return ESP_FAIL;
 fake::registers[b[0]]=b[1];return ESP_OK;
}
extern "C" inline esp_err_t i2cWriteReadNonStop(uint8_t bus,uint16_t addr,const uint8_t *w,size_t wn,uint8_t *r,size_t rn,uint32_t ms,size_t *got){
 assert(bus==1&&addr==0x18&&wn==1&&rn==1&&ms==20&&fake::bus&&fake::amp==0);
 *got=0;if(fake::operation("codec-read"))return ESP_FAIL;
 *r=fake::registers[*w];*got=fake::shortRead?0:1;return ESP_OK;
}
extern "C" inline esp_err_t i2s_new_channel(const i2s_chan_config_t *c,i2s_chan_handle_t *tx,i2s_chan_handle_t *rx){
 assert(c->id==I2S_NUM_0&&c->role==I2S_ROLE_MASTER&&c->dma_desc_num==2&&c->dma_frame_num==80&&c->auto_clear&&rx==nullptr);
 assert(fake::amp==0);
 if(fake::operation("tx-new"))return ESP_ERR_NO_MEM;
 *tx=new FakeChannel;(*tx)->id=++fake::nextId;fake::channels++;return ESP_OK;
}
extern "C" inline esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t tx,const i2s_std_config_t *c){
 assert(tx&&!tx->configured&&c->clk_cfg.sample_rate_hz==16000&&c->clk_cfg.mclk_multiple==256);
 assert(c->slot_cfg.data_bit_width==16&&c->slot_cfg.slot_mode==I2S_SLOT_MODE_STEREO);
 const auto &p=c->gpio_cfg;assert(p.mclk==13&&p.bclk==12&&p.ws==10&&p.dout==9&&p.din==-1);
 if(fake::operation("tx-config"))return ESP_FAIL;
 tx->configured=true;return ESP_OK;
}
extern "C" inline esp_err_t i2s_channel_enable(i2s_chan_handle_t tx){
 assert(tx&&tx->configured&&!tx->running&&tx->queued.empty());
 if(fake::operation("tx-enable"))return ESP_FAIL;
 tx->running=true;return ESP_OK;
}
extern "C" inline esp_err_t i2s_channel_disable(i2s_chan_handle_t tx){
 assert(tx&&tx->running&&fake::amp==0);
 if(fake::operation("tx-disable"))return ESP_FAIL;
 tx->running=false;return ESP_OK;
}
extern "C" inline esp_err_t i2s_del_channel(i2s_chan_handle_t tx){
 assert(tx&&!tx->running&&fake::amp==0);
 if(fake::operation("tx-delete"))return ESP_FAIL;
 delete tx;fake::channels--;return ESP_OK;
}
extern "C" inline esp_err_t i2s_channel_write(i2s_chan_handle_t tx,const void *pcm,size_t n,size_t *got,uint32_t ms){
 assert(tx&&tx->running&&n<=320&&n%4==0&&ms==0);*got=0;
 if(fake::operation("pcm-write"))return ESP_FAIL;
 if(fake::writeMode==1)return ESP_ERR_TIMEOUT;
 *got=fake::writeMode==2||fake::writeMode==3?std::min(n,size_t(52)):n;
 if(fake::writeMode==4){*got=1;return ESP_OK;}
 auto *data=static_cast<const int16_t*>(pcm);
 for(size_t i=0;i<*got/2;i+=2){assert(data[i]==data[i+1]);fake::maxAmplitude=std::max(fake::maxAmplitude,std::abs(int(data[i])));}
 tx->queued.assign(data,data+*got/2);fake::writes++;
 return fake::writeMode==3?ESP_ERR_TIMEOUT:ESP_OK;
}
