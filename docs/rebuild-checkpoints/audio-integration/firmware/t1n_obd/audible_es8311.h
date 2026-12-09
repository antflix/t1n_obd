#pragma once
#include "audible_board.h"
#include "src/es8311/es8311.h"
#include <esp32-hal-i2c.h>
#include <driver/gpio.h>
#include <driver/i2s_std.h>

namespace audible {
// Sole owner: audio worker. The HAL uses the same driver generation as Wire0,
// with an independent controller1. No Wire.begin(), bus scan or controller0 call.
class Es8311Adapter final:public AudioAdapter {
 static constexpr uint8_t Bus=1;
 i2s_chan_handle_t tx=nullptr;
 es8311_handle_t codec=nullptr;
 bool ownsBus=false,running=false,initialized=false,failed=false;
 esp_err_t lastError=ESP_OK,cleanupError=ESP_OK;
 bool amp(bool enabled){
  const auto error=gpio_set_level(static_cast<gpio_num_t>(Pa),enabled?1:0);
  if(error!=ESP_OK){lastError=error;return false;}return true;
 }
 void noteCleanup(esp_err_t error){if(error!=ESP_OK&&cleanupError==ESP_OK)cleanupError=error;}
 bool releaseTx(){
  // Lower the amplifier before stopping clocks or releasing DMA. Delete DMA
  // rather than relying on disable/enable to clear old samples on preemption.
  bool ok=amp(false);
  if(tx&&running){
   const auto error=i2s_channel_disable(tx);noteCleanup(error);
   if(error!=ESP_OK)return false;
   running=false;
  }
  if(tx){
   const auto error=i2s_del_channel(tx);noteCleanup(error);
   if(error!=ESP_OK)return false;
   tx=nullptr;
  }
  return ok;
 }
 void cleanup(){
  // Bounded second attempt handles transient cleanup errors. Persistent errors
  // retain owned handles and an error code; never mark the adapter ready again.
  if(!releaseTx())releaseTx();
  if(codec){es8311_delete(codec);codec=nullptr;}
  if(ownsBus){
   auto error=i2cDeinit(Bus);noteCleanup(error);
   if(error!=ESP_OK){error=i2cDeinit(Bus);noteCleanup(error);}
   if(error==ESP_OK)ownsBus=false;
  }
 }
 bool fail(esp_err_t error){
  lastError=error;failed=true;initialized=false;cleanup();return false;
 }
 bool createTx(){
  i2s_chan_config_t channel=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
  channel.dma_desc_num=2;channel.dma_frame_num=80;
  channel.auto_clear=true;channel.intr_priority=1;
  auto error=i2s_new_channel(&channel,&tx,nullptr);
  if(error!=ESP_OK)return fail(error);
  i2s_std_config_t config{};
  config.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000);
  config.clk_cfg.mclk_multiple=I2S_MCLK_MULTIPLE_256;
  config.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
  config.gpio_cfg.mclk=static_cast<gpio_num_t>(Mclk);
  config.gpio_cfg.bclk=static_cast<gpio_num_t>(Bclk);
  config.gpio_cfg.ws=static_cast<gpio_num_t>(Ws);
  config.gpio_cfg.dout=static_cast<gpio_num_t>(Dout);
  config.gpio_cfg.din=I2S_GPIO_UNUSED;
  error=i2s_channel_init_std_mode(tx,&config);
  if(error!=ESP_OK)return fail(error);
  error=i2s_channel_enable(tx);
  if(error!=ESP_OK)return fail(error);
  running=true;return true;
 }
public:
 ~Es8311Adapter()override{shutdown();}
 bool begin(){
  if(initialized||failed)return false; // No reinit or register writes at runtime.
  if(!amp(false))return fail(lastError);
  auto error=gpio_set_direction(static_cast<gpio_num_t>(Pa),GPIO_MODE_OUTPUT);
  if(error!=ESP_OK)return fail(error);
  // A preexisting controller1 belongs to someone else. Never reset or claim it.
  if(i2cIsInit(Bus))return fail(ESP_ERR_INVALID_STATE);
  error=i2cInit(Bus,CodecSda,CodecScl,100000);
  if(error!=ESP_OK){
   // Arduino HAL may fail after partially installing its bus/pin ownership.
   ownsBus=i2cIsInit(Bus);return fail(error);
  }
  ownsBus=true;
  if(!createTx())return false; // Clock available for the codec; amplifier is low.
  codec=es8311_create(Bus,CodecAddress);
  if(!codec)return fail(ESP_ERR_NO_MEM);
  const es8311_clock_config_t clock{false,false,true,16000*256,16000};
  error=es8311_init(codec,&clock,ES8311_RESOLUTION_16,ES8311_RESOLUTION_16);
  if(error!=ESP_OK)return fail(error);
  // Fixed digital gain. User volume and mute are applied to PCM and amplifier.
  // No microphone_config() or later codec controls can overwrite this setup.
  error=es8311_voice_volume_set(codec,100,nullptr);
  if(error!=ESP_OK)return fail(error);
  error=es8311_voice_mute(codec,false);
  if(error!=ESP_OK)return fail(error);
  if(!releaseTx())return fail(cleanupError==ESP_OK?lastError:cleanupError);
  initialized=true;return true; // Quiet boot: no PCM and amplifier remains low.
 }
 bool ready()const override{return initialized&&!failed;}
 esp_err_t error()const{return lastError;}
 esp_err_t cleanupFailure()const{return cleanupError;}
 Write write(const int16_t *mono,size_t count,size_t &accepted)override{
  accepted=0;
  if(!ready())return Write::Failed;
  if(!mono||!count||count>TonePlayer::Chunk){fail(ESP_ERR_INVALID_ARG);return Write::Failed;}
  if(!tx&&!createTx())return Write::Failed;
  // Duplicate mono into both Philips slots. No RX channel and no DIN GPIO11.
  int16_t stereo[TonePlayer::Chunk*2];
  for(size_t i=0;i<count;i++)stereo[2*i]=stereo[2*i+1]=mono[i];
  size_t bytes=0;
  const auto result=i2s_channel_write(tx,stereo,count*4,&bytes,0);
  if(bytes>count*4||bytes%4||(result!=ESP_OK&&result!=ESP_ERR_TIMEOUT)){
   fail(result==ESP_OK||result==ESP_ERR_TIMEOUT?ESP_FAIL:result);return Write::Failed;
  }
  accepted=bytes/4;
  if(accepted&&!amp(true)){fail(lastError);accepted=0;return Write::Failed;}
  return accepted?Write::Ok:Write::Busy;
 }
 void stop()override{
  if(!releaseTx())fail(cleanupError==ESP_OK?lastError:cleanupError);
 }
 void shutdown(){initialized=false;cleanup();}
};
}
